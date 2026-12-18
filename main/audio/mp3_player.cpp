#include "mp3_player.hpp"
#include "audio_out.hpp"
#include "minimp3.h"

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include <cstring>

static const char* TAG = "mp3";

namespace {

SemaphoreHandle_t s_mx = nullptr;
TaskHandle_t s_task = nullptr;

std::string s_pendingUrl;
std::string s_pendingTitle;
bool s_hasPending = false;
volatile bool s_abort = false;
volatile bool s_running = false;
std::string s_currentTitle;

// Большие буферы/декодер — статически, чтобы не раздувать стек задачи.
uint8_t s_inBuf[16384];
int16_t s_pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
mp3dec_t s_dec;

void lock() { if (s_mx) xSemaphoreTake(s_mx, portMAX_DELAY); }
void unlock() { if (s_mx) xSemaphoreGive(s_mx); }

void playStream(const std::string& url)
{
    esp_http_client_config_t cfg = {};
    cfg.url = url.c_str();
    cfg.timeout_ms = 12000;
    cfg.buffer_size = 8192;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.max_redirection_count = 5;
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return;

    esp_http_client_set_header(client, "User-Agent",
        "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
        "(KHTML, like Gecko) Chrome/124.0 Safari/537.36");
    esp_http_client_set_header(client, "Accept", "audio/mpeg,*/*");

    if (esp_http_client_open(client, 0) != ESP_OK) {
        ESP_LOGE(TAG, "open failed: %s", url.c_str());
        esp_http_client_cleanup(client);
        return;
    }
    const int fetched = esp_http_client_fetch_headers(client);
    const int status = esp_http_client_get_status_code(client);
    ESP_LOGI(TAG, "Streaming MP3: HTTP %d (headers %d) %s", status, fetched, url.c_str());
    if (fetched < 0 || status < 200 || status >= 300) {
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        return;
    }

    size_t inLen = 0;

    // Пропускаем ID3v2-тег в начале файла.
    {
        uint8_t head[10];
        size_t got = 0;
        while (got < 10 && !s_abort) {
            const int r = esp_http_client_read(client, reinterpret_cast<char*>(head + got),
                                               static_cast<int>(10 - got));
            if (r <= 0) break;
            got += static_cast<size_t>(r);
        }
        bool skipTag = false;
        if (got == 10 && head[0] == 'I' && head[1] == 'D' && head[2] == '3') {
            const size_t tagSize = (static_cast<size_t>(head[6] & 0x7F) << 21) |
                                   (static_cast<size_t>(head[7] & 0x7F) << 14) |
                                   (static_cast<size_t>(head[8] & 0x7F) << 7) |
                                   static_cast<size_t>(head[9] & 0x7F);
            if (tagSize <= 512U * 1024U) {
                skipTag = true;
                size_t toSkip = tagSize;
                ESP_LOGI(TAG, "Skip ID3v2 tag %u bytes", static_cast<unsigned>(tagSize));
                uint8_t tmp[512];
                while (toSkip > 0 && !s_abort) {
                    const size_t want = toSkip < sizeof(tmp) ? toSkip : sizeof(tmp);
                    const int r = esp_http_client_read(client, reinterpret_cast<char*>(tmp),
                                                       static_cast<int>(want));
                    if (r <= 0) break;
                    toSkip -= static_cast<size_t>(r);
                }
            }
        }
        if (!skipTag && got > 0) {
            std::memcpy(s_inBuf, head, got);
            inLen = got;
        }
    }

    mp3dec_init(&s_dec);
    uint32_t frames = 0;
    bool eof = false;

    while (!s_abort && !eof) {
        const size_t space = sizeof(s_inBuf) - inLen;
        if (space == 0) {
            // Не нашли кадр в полном буфере — сбрасываем, чтобы не застрять.
            ESP_LOGW(TAG, "MP3 sync lost, dropping buffer");
            inLen = 0;
            continue;
        }
        const int r = esp_http_client_read(client, reinterpret_cast<char*>(s_inBuf + inLen),
                                           static_cast<int>(space));
        if (r < 0) break;
        if (r == 0) eof = true;
        else inLen += static_cast<size_t>(r);

        size_t off = 0;
        while (inLen - off > 0 && !s_abort) {
            mp3dec_frame_info_t info{};
            const int samples = mp3dec_decode_frame(&s_dec, s_inBuf + off,
                                                    static_cast<int>(inLen - off), s_pcm, &info);
            if (info.frame_bytes <= 0) break; // нужно больше данных
            if (samples > 0 && info.channels >= 1 && info.hz >= 8000) {
                if (frames == 0) {
                    ESP_LOGI(TAG, "MP3: %d Hz, %d ch, %d kbps", info.hz, info.channels,
                             info.bitrate_kbps);
                    AudioOut::resetResampler();
                }
                AudioOut::playPcm(s_pcm, static_cast<size_t>(samples), info.channels, info.hz, 1.0f);
                ++frames;
            }
            off += static_cast<size_t>(info.frame_bytes);
        }
        if (off > 0 && inLen > off) {
            std::memmove(s_inBuf, s_inBuf + off, inLen - off);
        }
        if (off > 0) inLen -= off;
        if (eof && inLen > 0 && off == 0) {
            // Хвост декодировать не удалось — конец.
            break;
        }
    }

    ESP_LOGI(TAG, "MP3 playback finished (%u frames)", static_cast<unsigned>(frames));
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
}

void playerTask(void*)
{
    ESP_LOGI(TAG, "MP3 player task ready");
    while (true) {
        std::string url, title;
        bool have = false;
        lock();
        if (s_hasPending) {
            url = s_pendingUrl;
            title = s_pendingTitle;
            s_pendingUrl.clear();
            s_pendingTitle.clear();
            s_hasPending = false;
            s_currentTitle = title;
            s_abort = false;
            s_running = true;
            have = true;
        }
        unlock();

        if (!have) {
            vTaskDelay(pdMS_TO_TICKS(40));
            continue;
        }

        ESP_LOGI(TAG, "Playing: '%s'", title.c_str());
        playStream(url);

        lock();
        s_running = false;
        s_currentTitle.clear();
        unlock();
    }
}

} // namespace

void Mp3Player::start()
{
    if (s_task) return;
    if (!s_mx) s_mx = xSemaphoreCreateMutex();
    if (xTaskCreate(playerTask, "mp3_player", 12288, nullptr, 5, &s_task) != pdPASS) {
        s_task = nullptr;
        ESP_LOGE(TAG, "player task create failed");
    }
}

bool Mp3Player::playUrl(const std::string& url, const std::string& title)
{
    if (!s_task || url.empty()) return false;
    lock();
    s_pendingUrl = url;
    s_pendingTitle = title;
    s_hasPending = true;
    s_abort = true; // прервать текущий трек, если играл
    unlock();
    return true;
}

void Mp3Player::stop()
{
    if (!s_mx) return;
    lock();
    s_pendingUrl.clear();
    s_pendingTitle.clear();
    s_hasPending = false;
    s_abort = true;
    unlock();
}

bool Mp3Player::running() { return s_running; }

std::string Mp3Player::title()
{
    if (!s_mx) return "";
    lock();
    const std::string t = s_currentTitle;
    unlock();
    return t;
}

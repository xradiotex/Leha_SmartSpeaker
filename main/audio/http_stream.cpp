#include "http_stream.hpp"
#include "audio_out.hpp"
#include "led/led_ring.hpp"

#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <cstring>
#include <cstdint>
#include <cmath>

static const char* TAG = "http_stream";

namespace {
TaskHandle_t s_task = nullptr;
volatile bool s_run = false;

// Прочитать ровно n байт (или меньше в конце потока).
size_t readExact(esp_http_client_handle_t client, uint8_t* dst, size_t n)
{
    size_t got = 0;
    while (got < n) {
        int r = esp_http_client_read(client, reinterpret_cast<char*>(dst + got), n - got);
        if (r <= 0) break;
        got += r;
    }
    return got;
}

// Пропустить заголовок WAV до чанка "data". Возвращает true, если это WAV.
bool skipWavHeader(esp_http_client_handle_t client)
{
    uint8_t h[12];
    if (readExact(client, h, 12) < 12) return false;
    if (std::memcmp(h, "RIFF", 4) != 0 || std::memcmp(h + 8, "WAVE", 4) != 0) {
        // Не WAV — «возвращаем» прочитанные байты нельзя, поэтому
        // поддерживаем только WAV/PCM. Для MP3/AAC см. README.
        return false;
    }

    for (;;) {
        uint8_t chunk[8];
        if (readExact(client, chunk, 8) < 8) return false;
        uint32_t size = static_cast<uint32_t>(chunk[4]) |
                        (static_cast<uint32_t>(chunk[5]) << 8) |
                        (static_cast<uint32_t>(chunk[6]) << 16) |
                        (static_cast<uint32_t>(chunk[7]) << 24);
        if (std::memcmp(chunk, "data", 4) == 0) {
            ESP_LOGI(TAG, "WAV data chunk, %u bytes", size);
            return true;
        }
        // Пропустить неизвестный чанк (выравнивание на 2 байта)
        size += size & 1;
        uint8_t tmp[256];
        while (size) {
            size_t want = size < sizeof(tmp) ? size : sizeof(tmp);
            if (readExact(client, tmp, want) < want) return false;
            size -= want;
        }
    }
}

void streamTask(void* arg)
{
    const char* url = static_cast<const char*>(arg);
    ESP_LOGI(TAG, "Connecting: %s", url);

    esp_http_client_config_t cfg = {};
    cfg.url = url;
    cfg.timeout_ms = 10000;
    cfg.buffer_size = 4096;
    cfg.event_handler = nullptr;
    esp_http_client_handle_t client = esp_http_client_init(&cfg);

    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "open failed: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        s_run = false;
        vTaskDelete(nullptr);
        return;
    }
    int status = esp_http_client_get_status_code(client);
    ESP_LOGI(TAG, "HTTP %d, content-length=%d", status,
             static_cast<int>(esp_http_client_get_content_length(client)));

    if (!skipWavHeader(client)) {
        ESP_LOGE(TAG, "Only WAV/PCM streams are supported in this skeleton. "
                      "Add MP3/AAC decoder via esp-adf (see README, phase 3).");
        AudioOut::mute(true);
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        s_run = false;
        vTaskDelete(nullptr);
        return;
    }

    AudioOut::mute(false);

    static uint8_t buf[4096];
    while (s_run) {
        int r = esp_http_client_read(client, reinterpret_cast<char*>(buf), sizeof(buf));
        if (r <= 0) {
            ESP_LOGI(TAG, "Stream ended");
            break;
        }
        size_t written = AudioOut::write(buf, static_cast<size_t>(r));
        if (written == 0) {
            ESP_LOGW(TAG, "I2S write stalled");
            break;
        }
        // Индикатор громкости для колец: RMS по стерео-сэмплам.
        const int samples = r / 2;
        uint64_t sum = 0;
        const auto* s16 = reinterpret_cast<const int16_t*>(buf);
        for (int i = 0; i < samples; ++i) {
            int32_t v = s16[i];
            sum += static_cast<uint64_t>(v * v);
        }
        float rms = samples ? static_cast<float>(std::sqrt(static_cast<double>(sum) / samples)) / 32768.0f : 0.0f;
        LedRing::setLevel(rms * 2.5f);
    }

    LedRing::setLevel(0.0f);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    s_run = false;
    vTaskDelete(nullptr);
}
} // namespace

bool HttpStream::start(const char* url)
{
    if (s_run) return false;
    s_run = true;
    if (xTaskCreate(streamTask, "http_stream", 4096, const_cast<char*>(url), 5, &s_task) != pdPASS) {
        s_run = false;
        return false;
    }
    return true;
}

void HttpStream::stop()
{
    s_run = false;
    // задача сама освободит клиент на следующей итерации цикла
    s_task = nullptr;
}

bool HttpStream::running() { return s_run; }

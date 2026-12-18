#include "sound_locator.hpp"
#include "mic_in.hpp"
#include "board.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <cmath>
#include <cstring>

static const char* TAG = "sound_loc";

#ifndef VOICE_THRESHOLD_DB
#define VOICE_THRESHOLD_DB -48.0f
#endif
#ifndef LOUD_THRESHOLD_DB
#define LOUD_THRESHOLD_DB -20.0f
#endif

namespace {

constexpr int kRate = 16000;
constexpr int kWindow = 160; // 10 мс

TaskHandle_t s_task = nullptr;
volatile bool s_running = false;

volatile float s_pan = 0.0f;
volatile float s_level = -100.0f;
volatile uint32_t s_lastVoiceMs = 0;
volatile float s_peakDb = -100.0f;
uint32_t s_peakMs = 0;

// Запись
enum RecState : int { REC_IDLE = 0, REC_STARTING = 1, REC_ACTIVE = 2, REC_DONE = 3 };
volatile int s_rec_state = REC_IDLE;
volatile bool s_rec_cancel = false;
volatile bool s_rec_had_speech = false;
volatile uint32_t s_rec_max_ms = 7000;
volatile uint32_t s_rec_silence_ms = 800;
uint8_t* s_rec_buf = nullptr;
volatile size_t s_rec_len = 0;
constexpr size_t kRecCap = 44 + 8 * 1000 * 32; // до 8 с моно 16 кГц 16 бит

void writeWavHeader(uint8_t* b, uint32_t dataBytes)
{
    const uint32_t riff = 36 + dataBytes;
    const uint32_t rate = kRate;
    const uint32_t byteRate = rate * 2;
    b[0] = 'R'; b[1] = 'I'; b[2] = 'F'; b[3] = 'F';
    b[4] = riff & 0xFF; b[5] = (riff >> 8) & 0xFF; b[6] = (riff >> 16) & 0xFF; b[7] = (riff >> 24) & 0xFF;
    b[8] = 'W'; b[9] = 'A'; b[10] = 'V'; b[11] = 'E';
    b[12] = 'f'; b[13] = 'm'; b[14] = 't'; b[15] = ' ';
    b[16] = 16; b[17] = 0; b[18] = 0; b[19] = 0;
    b[20] = 1; b[21] = 0; // PCM
    b[22] = 1; b[23] = 0; // mono
    b[24] = rate & 0xFF; b[25] = (rate >> 8) & 0xFF; b[26] = (rate >> 16) & 0xFF; b[27] = (rate >> 24) & 0xFF;
    b[28] = byteRate & 0xFF; b[29] = (byteRate >> 8) & 0xFF; b[30] = (byteRate >> 16) & 0xFF; b[31] = (byteRate >> 24) & 0xFF;
    b[32] = 2; b[33] = 0; // block align
    b[34] = 16; b[35] = 0; // bits
    b[36] = 'd'; b[37] = 'a'; b[38] = 't'; b[39] = 'a';
    b[40] = dataBytes & 0xFF; b[41] = (dataBytes >> 8) & 0xFF; b[42] = (dataBytes >> 16) & 0xFF; b[43] = (dataBytes >> 24) & 0xFF;
}

void finishRecord(bool hadSpeech)
{
    const int state = s_rec_state;
    if (state != REC_ACTIVE && state != REC_STARTING) return;
    if (s_rec_buf) {
        const size_t dataBytes = s_rec_len > 44 ? s_rec_len - 44 : 0;
        writeWavHeader(s_rec_buf, static_cast<uint32_t>(dataBytes));
    }
    s_rec_had_speech = hadSpeech;
    s_rec_state = REC_DONE;
}

void locateTask(void*)
{
    int32_t stereo[kWindow * 2];
    float panSmooth = 0.0f;
    float levelSmooth = -100.0f;
    int recStartMs = 0, recLastVoiceMs = 0;

    while (s_running) {
        const size_t n = MicIn::read(stereo, kWindow, 100);
        if (n == 0) {
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }
        const uint32_t now = static_cast<uint32_t>(esp_timer_get_time() / 1000);
        double sumL = 0.0, sumR = 0.0;
        for (size_t i = 0; i < n; ++i) {
            const double l = static_cast<double>(stereo[i * 2]) / 2147483648.0;
            const double r = static_cast<double>(stereo[i * 2 + 1]) / 2147483648.0;
            sumL += l * l;
            sumR += r * r;
        }
        const double rmsL = std::sqrt(sumL / static_cast<double>(n));
        const double rmsR = std::sqrt(sumR / static_cast<double>(n));
        const float db = static_cast<float>(20.0 * std::log10(std::sqrt((sumL + sumR) / (2.0 * n)) + 1e-9));
        const float rawPan = static_cast<float>((rmsR - rmsL) / (rmsR + rmsL + 1e-9));
        panSmooth += (rawPan - panSmooth) * 0.25f;
        levelSmooth += (db - levelSmooth) * 0.35f;

        float panOut = panSmooth;
        if (panOut > -0.12f && panOut < 0.12f) panOut = 0.0f;

        s_pan = panOut;
        s_level = levelSmooth;
        if (now - s_peakMs > 1000) { s_peakMs = now; s_peakDb = levelSmooth; }
        if (levelSmooth > s_peakDb) s_peakDb = levelSmooth;

        const bool voice = levelSmooth > VOICE_THRESHOLD_DB;
        if (voice) s_lastVoiceMs = now;

        // --- запись ---
        if (s_rec_state == REC_STARTING) {
            if (s_rec_cancel || !s_rec_buf) {
                s_rec_len = 44;
                s_rec_had_speech = false;
                s_rec_state = REC_DONE;
                s_rec_cancel = false;
            } else {
                s_rec_len = 44;
                s_rec_had_speech = false;
                recStartMs = static_cast<int>(now);
                recLastVoiceMs = recStartMs;
                s_rec_state = REC_ACTIVE;
            }
        }
        if (s_rec_state == REC_ACTIVE) {
            if (s_rec_cancel) {
                finishRecord(false);
                s_rec_cancel = false;
            } else {
                if (voice) {
                    s_rec_had_speech = true;
                    recLastVoiceMs = static_cast<int>(now);
                }
                // берём более громкий канал
                const bool useL = rmsL >= rmsR;
                const size_t maxBytes = kRecCap - 44;
                for (size_t i = 0; i < n && (s_rec_len - 44 + 2) <= maxBytes; ++i) {
                    int32_t v = stereo[i * 2 + (useL ? 0 : 1)];
                    int16_t out = static_cast<int16_t>(v >> 16);
                    s_rec_buf[s_rec_len++] = static_cast<uint8_t>(out & 0xFF);
                    s_rec_buf[s_rec_len++] = static_cast<uint8_t>((out >> 8) & 0xFF);
                }
                const int elapsed = static_cast<int>(now) - recStartMs;
                const bool silenceStop = s_rec_had_speech &&
                    (static_cast<int>(now) - recLastVoiceMs) >= static_cast<int>(s_rec_silence_ms);
                const bool noSpeechStop = !s_rec_had_speech && elapsed >= 4000;
                const bool maxStop = elapsed >= static_cast<int>(s_rec_max_ms);
                if (silenceStop || noSpeechStop || maxStop ||
                    (s_rec_len - 44) >= (kRecCap - 44)) {
                    finishRecord(s_rec_had_speech);
                }
            }
        }
    }
    s_running = false;
    vTaskDelete(nullptr);
}
} // namespace

bool SoundLocator::begin(int sample_rate)
{
    if (s_task) return true;
    (void)sample_rate;
    if (!MicIn::init(kRate)) return false;
    s_running = true;
    if (xTaskCreatePinnedToCore(locateTask, "sound_loc", 4096, nullptr, 4, &s_task, 0) != pdPASS) {
        s_running = false;
        return false;
    }
    ESP_LOGI(TAG, "Stereo sound locator started @ %d Hz", kRate);
    return true;
}

float SoundLocator::pan() { return s_pan; }
float SoundLocator::levelDb() { return s_level; }
uint32_t SoundLocator::lastVoiceMs() { return s_lastVoiceMs; }
bool SoundLocator::voiceActive()
{
    if (!s_lastVoiceMs) return false;
    const uint32_t now = static_cast<uint32_t>(esp_timer_get_time() / 1000);
    return (now - s_lastVoiceMs) < 500 && s_level > VOICE_THRESHOLD_DB * 0.9f;
}

bool SoundLocator::startRecord(uint32_t maxMs, uint32_t silenceMs)
{
    if (s_rec_state != REC_IDLE) return false;
    if (!s_rec_buf) {
        s_rec_buf = static_cast<uint8_t*>(
            heap_caps_malloc(kRecCap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!s_rec_buf) {
            ESP_LOGE(TAG, "record buffer alloc failed");
            return false;
        }
    }
    if (maxMs > 8000) maxMs = 8000;
    s_rec_max_ms = maxMs;
    s_rec_silence_ms = silenceMs;
    s_rec_len = 44;
    s_rec_had_speech = false;
    s_rec_cancel = false;
    s_rec_state = REC_STARTING;
    return true;
}

bool SoundLocator::recordDone() { return s_rec_state == REC_DONE; }
bool SoundLocator::recordHasSpeech() { return s_rec_had_speech; }
bool SoundLocator::recordBusy()
{
    const int state = s_rec_state;
    return state == REC_STARTING || state == REC_ACTIVE;
}

const uint8_t* SoundLocator::recordWav(size_t* outLen)
{
    if (outLen) *outLen = s_rec_buf ? s_rec_len : 0;
    return s_rec_buf;
}

void SoundLocator::releaseRecord()
{
    // Не освобождаем буфер между записями (он переиспользуется), но если
    // запись ещё идёт — просим её завершить, вызывающий должен подождать.
    if (s_rec_state == REC_STARTING || s_rec_state == REC_ACTIVE) {
        s_rec_cancel = true;
        return;
    }
    s_rec_state = REC_IDLE;
    s_rec_len = 44;
    s_rec_had_speech = false;
    s_rec_cancel = false;
}

void SoundLocator::cancelRecord()
{
    if (s_rec_state == REC_STARTING || s_rec_state == REC_ACTIVE) {
        s_rec_cancel = true;
    }
}

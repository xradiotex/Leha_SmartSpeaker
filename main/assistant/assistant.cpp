#include "assistant.hpp"
#include "display/eyes.hpp"
#include "led/led_ring.hpp"
#include "audio/http_stream.hpp"
#ifdef HAVE_ADF_STREAM
#include "audio/adf_stream.hpp"
#endif
#include "audio/audio_out.hpp"
#include "audio/mic_in.hpp"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "assistant";

namespace {
TaskHandle_t s_task = nullptr;
volatile bool s_run = false;

void assistantTask(void*)
{
    ESP_LOGI(TAG, "Assistant task started (skeleton mode)");
    while (s_run) {
        bool stream = HttpStream::running();
#ifdef HAVE_ADF_STREAM
        stream = stream || AdfStream::running();
#endif
        if (stream && Eyes::emotion() != Eyes::Emotion::Speaking) {
            Assistant::onSpeaking();
        } else if (!stream && Eyes::emotion() == Eyes::Emotion::Speaking) {
            Assistant::onIdle();
        }

        // TODO(фаза 3):
        //  1. esp-sr wake word ("小智小智" / своё)
        //  2. MicIn::read() -> resample 16k -> Opus encode
        //  3. WebSocket -> сервер XiaoZhi (protocol v1/v2), JSON + binary Opus
        //  4. TTS (Opus) -> декодер -> AudioOut::write()
        //  5. Разбор emotion/cmd из JSON -> Eyes::setEmotion(), LedRing::setEmotion()
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    vTaskDelete(nullptr);
}
} // namespace

bool Assistant::start()
{
    if (s_task) return false;
    s_run = true;
    if (xTaskCreate(assistantTask, "assistant", 4096, nullptr, 4, &s_task) != pdPASS) {
        s_run = false;
        return false;
    }
    return true;
}

void Assistant::stop()
{
    s_run = false;
    s_task = nullptr;
}

void Assistant::onWakeWord()
{
    ESP_LOGI(TAG, "wake word!");
    Eyes::setEmotion(Eyes::Emotion::Listening);
    LedRing::setEmotion(Eyes::Emotion::Listening);
    AudioOut::mute(false);
}

void Assistant::onListening()
{
    Eyes::setEmotion(Eyes::Emotion::Listening);
    LedRing::setEmotion(Eyes::Emotion::Listening);
}

void Assistant::onSpeaking()
{
    Eyes::setEmotion(Eyes::Emotion::Speaking);
    LedRing::setEmotion(Eyes::Emotion::Speaking);
}

void Assistant::onIdle()
{
    Eyes::setEmotion(Eyes::Emotion::Neutral);
    LedRing::setEmotion(Eyes::Emotion::Neutral);
    LedRing::setLevel(0.0f);
}

void Assistant::onEmotion(int id)
{
    auto e = static_cast<Eyes::Emotion>(id);
    Eyes::setEmotion(e);
    LedRing::setEmotion(e);
}

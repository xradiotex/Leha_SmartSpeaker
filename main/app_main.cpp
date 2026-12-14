#include "board.h"
#include "display/display.hpp"
#include "display/eyes.hpp"
#include "led/led_ring.hpp"
#include "audio/audio_out.hpp"
#include "audio/http_stream.hpp"
#ifdef HAVE_ADF_STREAM
#include "audio/adf_stream.hpp"
#endif
#include "audio/mic_in.hpp"
#include "net/wifi.hpp"
#include "assistant/assistant.hpp"

#include "nvs_flash.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "app";

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "Leha Smart Speaker v%s", APP_VERSION);

    // NVS (нужен WiFi и esp-sr)
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_LOGI(TAG, "PSRAM free: %u bytes",
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));

    // --- Периферия ---
    if (!Display::init()) { ESP_LOGE(TAG, "Display init failed"); return; }
    Eyes::init();
    if (!LedRing::init()) ESP_LOGW(TAG, "LED init failed");
    if (!AudioOut::init(board::AUDIO_SAMPLE_RATE)) ESP_LOGW(TAG, "Audio out init failed");
    // XH-A232 (TPA3110D2): стартуем с безопасного уровня, проверить GAIN=20 дБ.
    AudioOut::setVolume(board::AUDIO_DEFAULT_VOLUME);
    if (!MicIn::init(board::MIC_SAMPLE_RATE)) ESP_LOGW(TAG, "Mic init failed");

    // --- WiFi ---
    if (Wifi::connect(WIFI_SSID, WIFI_PASSWORD)) {
        ESP_LOGI(TAG, "Connected, IP=%s", Wifi::ip().c_str());
        // Раскомментируйте, чтобы сразу включить поток:
#ifdef HAVE_ADF_STREAM
        // MP3/AAC через esp-adf:
        // AdfStream::start(MP3_STREAM_URL);
#else
        // Только WAV/PCM:
        // HttpStream::start(STREAM_URL);
#endif
    } else {
        ESP_LOGW(TAG, "WiFi unavailable — работаем офлайн");
    }

    Assistant::start();

    // --- Главный цикл отрисовки (~30 fps) ---
    static const Eyes::Emotion demo[] = {
        Eyes::Emotion::Neutral, Eyes::Emotion::Happy, Eyes::Emotion::Love,
        Eyes::Emotion::Surprised, Eyes::Emotion::Angry, Eyes::Emotion::Sad,
        Eyes::Emotion::Sleepy, Eyes::Emotion::Listening
    };
    uint32_t tick = 0;
    uint32_t lastDemo = 0;

    while (true) {
        tick += 33;
        Eyes::tick(tick);

        // Демо-цикл эмоций, пока нет активного потока/ассистента.
        bool playing = HttpStream::running();
#ifdef HAVE_ADF_STREAM
        playing = playing || AdfStream::running();
#endif
        if (!playing && tick - lastDemo > 4000) {
            lastDemo = tick;
            static int i = 0;
            i = (i + 1) % (sizeof(demo) / sizeof(demo[0]));
            Eyes::setEmotion(demo[i]);
            LedRing::setEmotion(demo[i]);
        }

        Eyes::render();
        Display::flush();
        LedRing::tick(tick);
        vTaskDelay(pdMS_TO_TICKS(33));
    }
}

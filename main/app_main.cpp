#include "board.h"
#include "display/display.hpp"
#include "display/eyes.hpp"
#include "audio/audio_out.hpp"
#include "audio/http_stream.hpp"
#ifdef HAVE_ADF_STREAM
#include "audio/adf_stream.hpp"
#endif
#include "audio/mic_in.hpp"
#include "net/wifi.hpp"
#include "net/wifi_prov.hpp"
#include "input/button.hpp"
#include "assistant/assistant.hpp"
#include "test/eyes_test.hpp"

#include "nvs_flash.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "app";

// Режим работы: умный ассистент или внешний Bluetooth-приёмник.
enum class Mode { Assistant, Bluetooth };
static Mode s_mode = Mode::Assistant;

static void onButton(Button::Event event)
{
    if (event == Button::Event::LongPress) {
        ESP_LOGW(TAG, "Long press -> WiFi setup");
        WifiProv::resetAndReboot();   // перезагрузка в режим provisioning
        return;
    }

    // Короткое нажатие — переключение источника звука.
    if (s_mode == Mode::Assistant) {
        s_mode = Mode::Bluetooth;
        ESP_LOGI(TAG, "Mode: Bluetooth (external receiver)");
        HttpStream::stop();
#ifdef HAVE_ADF_STREAM
        AdfStream::stop();
#endif
        Assistant::stop();
        AudioOut::mute(true);
        gpio_set_level(static_cast<gpio_num_t>(board::DAC_XSMT_PIN), 0); // XSMT: mute ЦАП
        Eyes::setEmotion(Eyes::Emotion::Listening);
    } else {
        s_mode = Mode::Assistant;
        ESP_LOGI(TAG, "Mode: Smart assistant");
        gpio_set_level(static_cast<gpio_num_t>(board::DAC_XSMT_PIN), 1); // XSMT: звук включён
        AudioOut::mute(false);
        Assistant::start();
        Eyes::setEmotion(Eyes::Emotion::Neutral);
        if (!Wifi::connected()) Wifi::connectStored();
    }
}

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "Leha Smart Speaker v%s", APP_VERSION);

#ifdef EYES_TEST_MODE
    runEyesTest();
    return;
#endif

    // NVS (нужен WiFi и esp-sr)
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_LOGI(TAG, "PSRAM free: %u bytes",
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));

    // XSMT у PCM5102A: высокий уровень = ЦАП включён.
    gpio_config_t xsmt = {};
    xsmt.pin_bit_mask = 1ULL << board::DAC_XSMT_PIN;
    xsmt.mode = GPIO_MODE_OUTPUT;
    xsmt.pull_up_en = GPIO_PULLUP_DISABLE;
    xsmt.pull_down_en = GPIO_PULLDOWN_DISABLE;
    xsmt.intr_type = GPIO_INTR_DISABLE;
    gpio_config(&xsmt);
    gpio_set_level(static_cast<gpio_num_t>(board::DAC_XSMT_PIN), 1);

    // --- Периферия ---
    if (!Display::init()) { ESP_LOGE(TAG, "Display init failed"); return; }
    Eyes::init();
    if (!AudioOut::init(board::AUDIO_SAMPLE_RATE)) ESP_LOGW(TAG, "Audio out init failed");
    // XH-A232 (TPA3110D2): стартуем с безопасного уровня, проверить GAIN=20 дБ.
    AudioOut::setVolume(board::AUDIO_DEFAULT_VOLUME);
    if (!MicIn::init(board::MIC_SAMPLE_RATE)) ESP_LOGW(TAG, "Mic init failed");

    // --- WiFi: если сеть не настроена — долгое удержание кнопки или первый старт ---
    if (!WifiProv::isConfigured()) {
        ESP_LOGI(TAG, "WiFi not configured — starting provisioning");
        WifiProv::start();       // SoftAP "LEHA-SPEAKER", приложение ESP SoftAP Prov
    } else if (Wifi::connectStored()) {
        ESP_LOGI(TAG, "Connected, IP=%s", Wifi::ip().c_str());
        // Раскомментируйте, чтобы сразу включить поток:
#ifdef HAVE_ADF_STREAM
        // AdfStream::start(MP3_STREAM_URL);
#else
        // HttpStream::start(STREAM_URL);
#endif
    } else {
        ESP_LOGW(TAG, "WiFi unavailable — работаем офлайн");
    }

    Assistant::start();
    Button::init(board::BUTTON_PIN, onButton);

    // --- Главный цикл отрисовки (~30 fps) ---
    static const Eyes::Emotion demo[] = {
        Eyes::Emotion::Neutral, Eyes::Emotion::Happy, Eyes::Emotion::Rejoicing,
        Eyes::Emotion::SquintUp, Eyes::Emotion::SquintDown, Eyes::Emotion::SadDown,
        Eyes::Emotion::SadAtYou, Eyes::Emotion::Worried, Eyes::Emotion::Focused,
        Eyes::Emotion::Irritated, Eyes::Emotion::Surprised, Eyes::Emotion::Skeptical,
        Eyes::Emotion::Bored, Eyes::Emotion::Unimpressed, Eyes::Emotion::Sleepy,
        Eyes::Emotion::Suspicious, Eyes::Emotion::LookingSide, Eyes::Emotion::Angry,
        Eyes::Emotion::Furious, Eyes::Emotion::Scared, Eyes::Emotion::Fear,
        Eyes::Emotion::Listening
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
        if (s_mode == Mode::Assistant && !playing && !WifiProv::active() &&
            tick - lastDemo > 4000) {
            lastDemo = tick;
            static int i = 0;
            i = (i + 1) % (sizeof(demo) / sizeof(demo[0]));
            Eyes::setEmotion(demo[i]);
        }

        Eyes::render();
        Display::flush();
        vTaskDelay(pdMS_TO_TICKS(33));
    }
}

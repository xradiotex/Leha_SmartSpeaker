#include "board.h"
#include "display/display.hpp"
#include "display/eyes.hpp"
#include "audio/audio_out.hpp"
#include "audio/http_stream.hpp"
#ifdef HAVE_ADF_STREAM
#include "audio/adf_stream.hpp"
#endif
#include "audio/sound_locator.hpp"
#include "audio/mp3_player.hpp"
#include "net/wifi.hpp"
#include "input/button.hpp"
#include "assistant/assistant.hpp"
#include "test/eyes_test.hpp"
#ifndef EYES_TEST_MODE
#include "brain/brain.hpp"
#include "companion/companion.hpp"
#endif

#include "nvs_flash.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "nvs.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <cstring>

static const char* TAG = "app";

#ifndef EYES_TEST_MODE
// Режим работы: умный ассистент или внешний Bluetooth-приёмник.
enum class Mode { Assistant, Bluetooth };
static Mode s_mode = Mode::Assistant;

static bool connectWifi()
{
    if (Wifi::connected()) return true;
    if (Wifi::connectStored(8000)) return true;
    const char* ssid = WIFI_SSID;
    const char* pass = WIFI_PASSWORD;
    if (ssid && ssid[0] && std::strcmp(ssid, "YOUR_WIFI_SSID") != 0) {
        return Wifi::connect(ssid, pass ? pass : "", 15000);
    }
    ESP_LOGW(TAG, "WiFi not configured: fill WIFI_SSID/WIFI_PASSWORD in secrets.h");
    return false;
}

static void onButton(Button::Event event)
{
    if (event == Button::Event::LongPress) {
        ESP_LOGW(TAG, "Long press -> erase WiFi settings and reboot");
        Wifi::clearStored();
        // Дополнительно чистим NVS-неймспейсы (свой "wifi" и WiFi-драйвера).
        const char* namespaces[] = {"wifi", "nvs.net80211"};
        for (const char* ns : namespaces) {
            nvs_handle_t h;
            if (nvs_open(ns, NVS_READWRITE, &h) == ESP_OK) {
                nvs_erase_all(h);
                nvs_commit(h);
                nvs_close(h);
            }
        }
        esp_restart();
        return;
    }

    if (event == Button::Event::ShortPress) {
        // Короткое нажатие — начать разговор (или прервать музыку).
        if (s_mode == Mode::Assistant) Companion::triggerManual();
        return;
    }

    if (event == Button::Event::DoubleClick) {
        // Двойной клик — переключение источника звука.
        if (s_mode == Mode::Assistant) {
            s_mode = Mode::Bluetooth;
            ESP_LOGI(TAG, "Mode: Bluetooth (external receiver)");
            HttpStream::stop();
#ifdef HAVE_ADF_STREAM
            AdfStream::stop();
#endif
            Assistant::stop();
            Mp3Player::stop();
            AudioOut::mute(true);
            gpio_set_level(static_cast<gpio_num_t>(board::DAC_XSMT_PIN), 0); // XSMT: mute ЦАП
            Brain::setPhase(Brain::Phase::Idle);
        } else {
            s_mode = Mode::Assistant;
            ESP_LOGI(TAG, "Mode: Smart assistant");
            gpio_set_level(static_cast<gpio_num_t>(board::DAC_XSMT_PIN), 1); // XSMT: звук включён
            AudioOut::mute(false);
            Assistant::start();
            Brain::setPhase(Brain::Phase::Idle);
            if (!Wifi::connected()) connectWifi();
        }
    }
}
#endif // EYES_TEST_MODE

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "Leha Smart Speaker v%s", APP_VERSION);

#ifdef EYES_TEST_MODE
    runEyesTest();
    return;
#else
    // NVS (нужен WiFi и сохранение характера)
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
    if (!SoundLocator::begin(board::MIC_SAMPLE_RATE)) ESP_LOGW(TAG, "Mic init failed");

    // --- Характер (NVS) ---
    Brain::init();
    Brain::applyToEyes(static_cast<uint32_t>(esp_timer_get_time() / 1000));

    // --- WiFi: сначала сохранённые в NVS, затем WIFI_SSID/WIFI_PASSWORD из secrets.h ---
    if (connectWifi()) {
        ESP_LOGI(TAG, "Connected, IP=%s", Wifi::ip().c_str());
    } else {
        ESP_LOGW(TAG, "WiFi unavailable — работаем офлайн");
    }

    Mp3Player::start();
    Assistant::start();
    Button::init(board::BUTTON_PIN, onButton);

    // --- Главный цикл отрисовки (~30 fps) ---
    while (true) {
        const uint32_t now = static_cast<uint32_t>(esp_timer_get_time() / 1000);

        // Направление на источник звука (стерео-микрофоны) -> взгляд и эмоции.
        const bool voice = SoundLocator::voiceActive();
        Brain::onSound(SoundLocator::pan(), SoundLocator::levelDb(), voice, now);

        Brain::tick(now);
        Brain::applyToEyes(now);
        Eyes::tick(now);
        Eyes::render();
        Display::flush();
        vTaskDelay(pdMS_TO_TICKS(33));
    }
#endif // !EYES_TEST_MODE
}

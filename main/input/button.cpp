#include "button.hpp"
#include "board.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "button";

namespace {
Button::Handler s_handler = nullptr;

void buttonTask(void*)
{
    gpio_config_t cfg = {};
    cfg.pin_bit_mask = 1ULL << board::BUTTON_PIN;
    cfg.mode = GPIO_MODE_INPUT;
    cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    cfg.intr_type = GPIO_INTR_DISABLE;
    gpio_config(&cfg);

    bool stablePressed = false;
    bool rawPressed = false;
    uint32_t rawSince = 0;
    uint32_t pressStart = 0;
    bool longSent = false;

    // Двойной клик: после отпускания ждём 320 мс второе нажатие.
    bool pendingClick = false;
    uint32_t pendingClickAt = 0;
    bool secondPress = false;

    constexpr uint32_t DEBOUNCE_MS = 30;
    constexpr uint32_t TICK_MS = 10;
    constexpr uint32_t DOUBLE_CLICK_MS = 320;

    while (true) {
        const uint32_t now = xTaskGetTickCount() * portTICK_PERIOD_MS;
        const bool level = gpio_get_level(static_cast<gpio_num_t>(board::BUTTON_PIN)) == 0;

        if (level != rawPressed) {
            rawPressed = level;
            rawSince = now;
        }

        if (rawPressed != stablePressed && (now - rawSince) >= DEBOUNCE_MS) {
            stablePressed = rawPressed;
            if (stablePressed) {
                pressStart = now;
                longSent = false;
                // Второе нажатие в пределах окна — это двойной клик.
                if (pendingClick && (now - pendingClickAt) <= DOUBLE_CLICK_MS + TICK_MS) {
                    pendingClick = false;
                    secondPress = true;
                }
            } else {
                if (!longSent) {
                    if (secondPress) {
                        secondPress = false;
                        if (s_handler) s_handler(Button::Event::DoubleClick);
                    } else {
                        pendingClick = true;
                        pendingClickAt = now;
                    }
                } else {
                    secondPress = false;
                }
            }
        }

        if (pendingClick && !stablePressed && !rawPressed &&
            (now - pendingClickAt) >= DOUBLE_CLICK_MS) {
            pendingClick = false;
            if (s_handler) s_handler(Button::Event::ShortPress);
        }

        if (stablePressed && !longSent &&
            (now - pressStart) >= board::BUTTON_LONG_PRESS_MS) {
            longSent = true;
            pendingClick = false;
            if (s_handler) s_handler(Button::Event::LongPress);
        }

        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
    }
}
} // namespace

void Button::init(int gpio, Handler handler)
{
    (void)gpio; // пин задаётся в board.h
    s_handler = handler;
    xTaskCreate(buttonTask, "button", 4096, nullptr, 3, nullptr);
    ESP_LOGI(TAG, "Button ready (GPIO %d)", board::BUTTON_PIN);
}

#include "eyes_test.hpp"
#include "display/display.hpp"
#include "display/eyes.hpp"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "eyes_test";

static uint32_t msNow()
{
    return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

void runEyesTest()
{
    const uint8_t count = Eyes::animationCount();
    ESP_LOGI(TAG, "=== EYES TEST v2.0: %u Cozmo animations x %u ms ===",
             static_cast<unsigned>(count),
             static_cast<unsigned>(Eyes::ANIM_DURATION_MS));
    if (!Display::init()) {
        ESP_LOGE(TAG, "Display init FAILED — check SCL=12, SDA=11, CS=10, DC=9, RST=8, BL=7, VCC=3.3V");
        return;
    }
    Eyes::init();

    uint8_t idx = 0;
    while (true) {
        const uint32_t start = msNow();
        Eyes::setAnimation(idx);
        ESP_LOGI(TAG, "%u/%u  %s  (%u ms)",
                 static_cast<unsigned>(idx) + 1U, static_cast<unsigned>(count),
                 Eyes::animationName(idx),
                 static_cast<unsigned>(Eyes::ANIM_DURATION_MS));

        uint32_t nextFrame = start;
        while (true) {
            const uint32_t now = msNow();
            if (now - start >= Eyes::ANIM_DURATION_MS) break;

            Eyes::tick(now);
            Eyes::render();
            Display::flush();

            const uint32_t after = msNow();
            if (after - start >= Eyes::ANIM_DURATION_MS) break;

            // Держим ровно 30 fps: 33 мс на кадр; если отстали — не копим долг.
            nextFrame += 33;
            const uint32_t cur = msNow();
            if (static_cast<int32_t>(nextFrame - cur) < 0) nextFrame = cur;
            if (nextFrame > cur) {
                vTaskDelay(pdMS_TO_TICKS(nextFrame - cur));
            }
        }
        idx = static_cast<uint8_t>((idx + 1U) % count);
    }
}

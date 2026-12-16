#include "eyes_test.hpp"
#include "display/display.hpp"
#include "display/eyes.hpp"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "eyes_test";

namespace {
struct Step { Eyes::Emotion emotion; const char* name; };

const Step kSteps[] = {
    {Eyes::Emotion::Neutral,      "1  Neutral"},
    {Eyes::Emotion::SquintUp,     "2  Squint up"},
    {Eyes::Emotion::Happy,        "3  Happy"},
    {Eyes::Emotion::Rejoicing,    "4  Rejoicing"},
    {Eyes::Emotion::SquintDown,   "5  Squint down"},
    {Eyes::Emotion::SadDown,      "6  Sad (looking down)"},
    {Eyes::Emotion::SadAtYou,     "7  Sad (looking at you)"},
    {Eyes::Emotion::Worried,      "8  Worried"},
    {Eyes::Emotion::Focused,      "9  Focused"},
    {Eyes::Emotion::Irritated,    "10 Irritated"},
    {Eyes::Emotion::Surprised,    "11 Surprised"},
    {Eyes::Emotion::Skeptical,    "12 Skeptical"},
    {Eyes::Emotion::Bored,        "13 Bored"},
    {Eyes::Emotion::Unimpressed,  "14 Unimpressed"},
    {Eyes::Emotion::Sleepy,       "15 Sleepy"},
    {Eyes::Emotion::Suspicious,   "16 Suspicious"},
    {Eyes::Emotion::LookingSide,  "17 Looking sideways"},
    {Eyes::Emotion::Angry,        "18 Angry"},
    {Eyes::Emotion::Furious,      "19 Furious"},
    {Eyes::Emotion::Scared,       "20 Scared"},
    {Eyes::Emotion::Fear,         "21 Fear"},
    {Eyes::Emotion::Listening,    "22 Listening"},
    {Eyes::Emotion::Speaking,     "23 Speaking"},
};
} // namespace

void runEyesTest()
{
    ESP_LOGI(TAG, "=== EYES TEST: GC9A01 240x240 ===");
    if (!Display::init()) {
        ESP_LOGE(TAG, "Display init FAILED — check SCL=12, SDA=11, CS=10, DC=9, RST=8, BL=7, VCC=3.3V");
        return;
    }
    Eyes::init();

    uint32_t tick = 0;
    size_t i = 0;
    while (true) {
        const Step& step = kSteps[i];
        ESP_LOGI(TAG, "%s", step.name);
        Eyes::setEmotion(step.emotion);
        Eyes::setLook((i % 2) ? -0.5f : 0.5f, 0.0f); // проверка движения взгляда

        for (int f = 0; f < 45; ++f) {               // ~1.5 с на эмоцию, 30 fps
            tick += 33;
            Eyes::tick(tick);
            Eyes::render();
            Display::flush();
            vTaskDelay(pdMS_TO_TICKS(33));
        }
        i = (i + 1) % (sizeof(kSteps) / sizeof(kSteps[0]));
    }
}

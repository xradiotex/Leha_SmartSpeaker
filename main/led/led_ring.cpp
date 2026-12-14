#include "led_ring.hpp"
#include "board.h"

#include "led_strip.h"
#include "esp_log.h"

#include <cmath>

static const char* TAG = "led_ring";

namespace {
led_strip_handle_t s_ring1 = nullptr;
led_strip_handle_t s_ring2 = nullptr;
Eyes::Emotion s_emotion = Eyes::Emotion::Neutral;
float s_level = 0.0f;
uint32_t s_last = 0;

struct RGB { uint8_t r, g, b; };

RGB hsv(float h, float s, float v)
{
    h = std::fmod(h, 360.0f) / 60.0f;
    int i = static_cast<int>(h);
    float f = h - i;
    float p = v * (1.0f - s), q = v * (1.0f - s * f), t = v * (1.0f - s * (1.0f - f));
    switch (i) {
        case 0: return {static_cast<uint8_t>(v*255), static_cast<uint8_t>(t*255), static_cast<uint8_t>(p*255)};
        case 1: return {static_cast<uint8_t>(q*255), static_cast<uint8_t>(v*255), static_cast<uint8_t>(p*255)};
        case 2: return {static_cast<uint8_t>(p*255), static_cast<uint8_t>(v*255), static_cast<uint8_t>(t*255)};
        case 3: return {static_cast<uint8_t>(p*255), static_cast<uint8_t>(q*255), static_cast<uint8_t>(v*255)};
        case 4: return {static_cast<uint8_t>(t*255), static_cast<uint8_t>(p*255), static_cast<uint8_t>(v*255)};
        default:return {static_cast<uint8_t>(v*255), static_cast<uint8_t>(p*255), static_cast<uint8_t>(q*255)};
    }
}

bool makeStrip(int pin, int count, led_strip_handle_t* out)
{
    led_strip_config_t cfg = {};
    cfg.strip_gpio_num       = pin;
    cfg.max_leds             = count;
    cfg.led_pixel_format     = LED_PIXEL_FORMAT_GRB;
    cfg.led_model            = LED_MODEL_WS2812;
    cfg.flags.invert_out     = false;

    led_strip_rmt_config_t rmt = {};
    rmt.clk_src              = RMT_CLK_SRC_DEFAULT;
    rmt.resolution_hz        = 10 * 1000 * 1000;
    rmt.mem_block_symbols    = 64;
    rmt.flags.with_dma       = false;

    return led_strip_new_rmt_device(&cfg, &rmt, out) == ESP_OK;
}

void show(led_strip_handle_t strip, const RGB* colors, int n)
{
    if (!strip) return;
    for (int i = 0; i < n; ++i) led_strip_set_pixel(strip, i, colors[i].r, colors[i].g, colors[i].b);
    led_strip_refresh(strip);
}
} // namespace

bool LedRing::init()
{
    if (!makeStrip(board::LED_RING1_PIN, board::LED_RING1_COUNT, &s_ring1) ||
        !makeStrip(board::LED_RING2_PIN, board::LED_RING2_COUNT, &s_ring2)) {
        ESP_LOGE(TAG, "Failed to init WS2812 rings");
        return false;
    }
    off();
    ESP_LOGI(TAG, "WS2812 rings ready");
    return true;
}

void LedRing::setEmotion(Eyes::Emotion e) { s_emotion = e; }
void LedRing::setLevel(float level) { s_level = level < 0 ? 0 : (level > 1 ? 1 : level); }

void LedRing::off()
{
    if (s_ring1) led_strip_clear(s_ring1);
    if (s_ring2) led_strip_clear(s_ring2);
}

void LedRing::tick(uint32_t now_ms)
{
    if (s_last == 0) s_last = now_ms;
    const float t = now_ms / 1000.0f;
    s_last = now_ms;

    float hue = 200.0f;       // по умолчанию — холодный голубой
    float sat = 0.8f, val = 0.35f;

    switch (s_emotion) {
        case Eyes::Emotion::Happy:     hue = 45;  val = 0.5f; break;   // тёплый жёлтый
        case Eyes::Emotion::Love:      hue = 330; val = 0.6f; break;
        case Eyes::Emotion::Angry:     hue = 0;   sat = 1.0f; val = 0.55f; break;
        case Eyes::Emotion::Sad:       hue = 220; sat = 0.9f; val = 0.25f; break;
        case Eyes::Emotion::Surprised: hue = 280; val = 0.6f; break;
        case Eyes::Emotion::Sleepy:    hue = 260; val = 0.15f; break;
        case Eyes::Emotion::Listening: hue = 160; val = 0.4f; break;
        case Eyes::Emotion::Speaking:  hue = 30;  val = 0.45f; break;
        default: break;
    }
    val += s_level * 0.5f;
    if (val > 1.0f) val = 1.0f;

    RGB ring1[board::LED_RING1_COUNT];
    RGB ring2[board::LED_RING2_COUNT];
    for (int i = 0; i < board::LED_RING1_COUNT; ++i) {
        float ph = t * 90.0f + i * 45.0f;
        ring1[i] = hsv(hue + 12.0f * std::sin(ph / 400.0f), sat,
                       val * (0.55f + 0.45f * std::sin(ph / 250.0f)));
    }
    for (int i = 0; i < board::LED_RING2_COUNT; ++i) {
        float ph = t * 70.0f - i * 50.0f;
        ring2[i] = hsv(hue + 20.0f, sat * 0.7f,
                       val * (0.5f + 0.5f * std::sin(ph / 300.0f)));
    }
    show(s_ring1, ring1, board::LED_RING1_COUNT);
    show(s_ring2, ring2, board::LED_RING2_COUNT);
}

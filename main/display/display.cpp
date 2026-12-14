#include "display.hpp"
#include "board.h"

#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_types.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

static const char* TAG = "display";

uint16_t* Display::s_fb = nullptr;
bool Display::s_ready   = false;

namespace {
esp_lcd_panel_handle_t g_panel = nullptr;   // дескриптор панели, живёт до перезагрузки
}

bool Display::init()
{
    // Framebuffer в PSRAM (у S3 N16R8 её 8 МБ).
    s_fb = static_cast<uint16_t*>(
        heap_caps_malloc(WIDTH * HEIGHT * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!s_fb) {
        s_fb = static_cast<uint16_t*>(
            heap_caps_malloc(WIDTH * HEIGHT * sizeof(uint16_t), MALLOC_CAP_8BIT));
    }
    if (!s_fb) {
        ESP_LOGE(TAG, "No memory for framebuffer");
        return false;
    }
    clear(0x0000);

    esp_lcd_panel_io_handle_t io = nullptr;
    esp_lcd_panel_io_spi_config_t io_cfg = {};
    io_cfg.dc_gpio_num       = board::LCD_DC;
    io_cfg.cs_gpio_num       = board::LCD_CS;
    io_cfg.pclk_hz           = 40 * 1000 * 1000;
    io_cfg.lcd_cmd_bits      = 8;
    io_cfg.lcd_param_bits    = 8;
    io_cfg.spi_mode          = 0;
    io_cfg.trans_queue_depth = 8;
    if (esp_lcd_new_panel_io_spi(static_cast<spi_host_device_t>(board::LCD_SPI_HOST), &io_cfg, &io) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create LCD IO");
        return false;
    }

    esp_lcd_panel_dev_config_t panel_cfg = {};
    panel_cfg.reset_gpio_num   = board::LCD_RST;
    panel_cfg.rgb_ele_order    = LCD_RGB_ELEMENT_ORDER_RGB;
    panel_cfg.bits_per_pixel   = 16;
    panel_cfg.flags.reset_active_high = 0;
    if (esp_lcd_new_panel_gc9a01(io, &panel_cfg, &g_panel) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create GC9A01 panel");
        return false;
    }

    esp_lcd_panel_reset(g_panel);
    esp_lcd_panel_init(g_panel);
    esp_lcd_panel_invert_color(g_panel, board::LCD_INVERT);
    esp_lcd_panel_mirror(g_panel, board::LCD_MIRROR_X, board::LCD_MIRROR_Y);
    esp_lcd_panel_set_gap(g_panel, board::LCD_XOFF, board::LCD_YOFF);
    esp_lcd_panel_disp_on_off(g_panel, true);

    gpio_config_t bl = {};
    bl.pin_bit_mask   = 1ULL << board::LCD_BL;
    bl.mode           = GPIO_MODE_OUTPUT;
    bl.pull_up_en     = GPIO_PULLUP_DISABLE;
    bl.pull_down_en   = GPIO_PULLDOWN_DISABLE;
    bl.intr_type      = GPIO_INTR_DISABLE;
    gpio_config(&bl);
    setBacklight(true);

    s_ready = true;
    ESP_LOGI(TAG, "GC9A01 ready, fb=%p", s_fb);
    return true;
}

uint16_t* Display::framebuffer() { return s_fb; }

void Display::flush()
{
    if (!s_ready || !g_panel) return;
    esp_lcd_panel_draw_bitmap(g_panel, 0, 0, WIDTH, HEIGHT, s_fb);
}

void Display::setBacklight(bool on)
{
    gpio_set_level(static_cast<gpio_num_t>(board::LCD_BL), on ? 1 : 0);
}

void Display::clear(uint16_t color)
{
    if (!s_fb) return;
    const uint32_t word = (static_cast<uint32_t>(color) << 16) | color;
    auto* dst = reinterpret_cast<uint32_t*>(s_fb);
    for (int i = 0; i < (WIDTH * HEIGHT) / 2; ++i) dst[i] = word;
}

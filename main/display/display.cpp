#include "display.hpp"
#include "board.h"

#include "esp_lcd_panel_io.h"
#include "esp_lcd_io_spi.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <cstring>

static const char* TAG = "display";

uint16_t* Display::s_fb = nullptr;
bool Display::s_ready = false;

namespace {
esp_lcd_panel_io_handle_t g_io = nullptr;

void cmd(uint8_t c, const uint8_t* data = nullptr, size_t len = 0)
{
    esp_lcd_panel_io_tx_param(g_io, c, data, len);
}

void initGC9A01()
{
    // Аппаратный сброс
    gpio_set_level(static_cast<gpio_num_t>(board::LCD_RST), 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(static_cast<gpio_num_t>(board::LCD_RST), 1);
    vTaskDelay(pdMS_TO_TICKS(120));

    cmd(0xEF);
    cmd(0xEB, reinterpret_cast<const uint8_t*>("\x14"), 1);
    cmd(0xFE);
    cmd(0xEF);
    cmd(0xEB, reinterpret_cast<const uint8_t*>("\x14"), 1);
    cmd(0x84, reinterpret_cast<const uint8_t*>("\x40"), 1);
    cmd(0x85, reinterpret_cast<const uint8_t*>("\xFF"), 1);
    cmd(0x86, reinterpret_cast<const uint8_t*>("\xFF"), 1);
    cmd(0x87, reinterpret_cast<const uint8_t*>("\xFF"), 1);
    cmd(0x88, reinterpret_cast<const uint8_t*>("\x0A"), 1);
    cmd(0x89, reinterpret_cast<const uint8_t*>("\x21"), 1);
    cmd(0x8A, reinterpret_cast<const uint8_t*>("\x00"), 1);
    cmd(0x8B, reinterpret_cast<const uint8_t*>("\x80"), 1);
    cmd(0x8C, reinterpret_cast<const uint8_t*>("\x01"), 1);
    cmd(0x8D, reinterpret_cast<const uint8_t*>("\x01"), 1);
    cmd(0x8E, reinterpret_cast<const uint8_t*>("\xFF"), 1);
    cmd(0x8F, reinterpret_cast<const uint8_t*>("\xFF"), 1);
    cmd(0xB6, reinterpret_cast<const uint8_t*>("\x00\x20"), 2);
    cmd(0x3A, reinterpret_cast<const uint8_t*>("\x05"), 1); // RGB565
    cmd(0x90, reinterpret_cast<const uint8_t*>("\x08\x08\x08\x08"), 4);
    cmd(0xBD, reinterpret_cast<const uint8_t*>("\x06"), 1);
    cmd(0xBC, reinterpret_cast<const uint8_t*>("\x00"), 1);
    cmd(0xFF, reinterpret_cast<const uint8_t*>("\x60\x01\x04"), 3);
    cmd(0xC3, reinterpret_cast<const uint8_t*>("\x13"), 1);
    cmd(0xC4, reinterpret_cast<const uint8_t*>("\x13"), 1);
    cmd(0xC9, reinterpret_cast<const uint8_t*>("\x22"), 1);
    cmd(0xBE, reinterpret_cast<const uint8_t*>("\x11"), 1);
    cmd(0xE1, reinterpret_cast<const uint8_t*>("\x10\x0E"), 2);
    cmd(0xDF, reinterpret_cast<const uint8_t*>("\x21\x0C\x02"), 3);
    const uint8_t gamma1[] = {0x45,0x09,0x08,0x08,0x26,0x2A};
    const uint8_t gamma2[] = {0x43,0x70,0x72,0x36,0x37,0x6F};
    cmd(0xF0, gamma1, sizeof(gamma1));
    cmd(0xF1, gamma2, sizeof(gamma2));
    cmd(0xF2, gamma1, sizeof(gamma1));
    cmd(0xF3, gamma2, sizeof(gamma2));
    cmd(0xED, reinterpret_cast<const uint8_t*>("\x1B\x0B"), 2);
    cmd(0xAE, reinterpret_cast<const uint8_t*>("\x77"), 1);
    cmd(0xCD, reinterpret_cast<const uint8_t*>("\x63"), 1);
    const uint8_t g70[] = {0x07,0x07,0x04,0x0E,0x0F,0x09,0x07,0x08,0x03};
    cmd(0x70, g70, sizeof(g70));
    cmd(0xE8, reinterpret_cast<const uint8_t*>("\x34"), 1);
    const uint8_t g62[] = {0x18,0x0D,0x71,0xED,0x70,0x70,0x18,0x0F,0x71,0xEF,0x70,0x70};
    const uint8_t g63[] = {0x18,0x11,0x71,0xF1,0x70,0x70,0x18,0x13,0x71,0xF3,0x70,0x70};
    cmd(0x62, g62, sizeof(g62));
    cmd(0x63, g63, sizeof(g63));
    const uint8_t g64[] = {0x28,0x29,0xF1,0x01,0xF1,0x00,0x07};
    cmd(0x64, g64, sizeof(g64));
    const uint8_t g66[] = {0x3C,0x00,0xCD,0x67,0x45,0x45,0x10,0x00,0x00,0x00};
    const uint8_t g67[] = {0x00,0x3C,0x00,0x00,0x00,0x01,0x54,0x10,0x32,0x98};
    cmd(0x66, g66, sizeof(g66));
    cmd(0x67, g67, sizeof(g67));
    const uint8_t g74[] = {0x10,0x85,0x80,0x00,0x00,0x4E,0x00};
    cmd(0x74, g74, sizeof(g74));
    cmd(0x98, reinterpret_cast<const uint8_t*>("\x3E\x07"), 2);
    cmd(0x35);
    uint8_t madctl = board::LCD_BGR ? 0x08 : 0x00;
    if (board::LCD_MIRROR_X) madctl |= 0x40;
    if (board::LCD_MIRROR_Y) madctl |= 0x80;
    cmd(0x36, &madctl, 1);
    cmd(board::LCD_INVERT ? 0x21 : 0x20);
    cmd(0x11);
    vTaskDelay(pdMS_TO_TICKS(120));
    cmd(0x29);
    vTaskDelay(pdMS_TO_TICKS(20));
}
} // namespace

bool Display::init()
{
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

    spi_bus_config_t bus_cfg = {};
    bus_cfg.mosi_io_num = board::LCD_MOSI;
    bus_cfg.miso_io_num = board::LCD_MISO;
    bus_cfg.sclk_io_num = board::LCD_SCK;
    bus_cfg.quadwp_io_num = -1;
    bus_cfg.quadhd_io_num = -1;
    bus_cfg.max_transfer_sz = WIDTH * HEIGHT * sizeof(uint16_t);
    esp_err_t bus_err = spi_bus_initialize(static_cast<spi_host_device_t>(board::LCD_SPI_HOST),
                                           &bus_cfg, SPI_DMA_CH_AUTO);
    if (bus_err != ESP_OK && bus_err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "spi_bus_initialize: %s", esp_err_to_name(bus_err));
        return false;
    }

    esp_lcd_panel_io_spi_config_t io_cfg = {};
    io_cfg.dc_gpio_num    = static_cast<gpio_num_t>(board::LCD_DC);
    io_cfg.cs_gpio_num    = static_cast<gpio_num_t>(board::LCD_CS);
    io_cfg.pclk_hz        = 40 * 1000 * 1000;
    io_cfg.lcd_cmd_bits   = 8;
    io_cfg.lcd_param_bits = 8;
    io_cfg.spi_mode       = 0;
    io_cfg.trans_queue_depth = 8;
    if (esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(board::LCD_SPI_HOST),
                                 &io_cfg, &g_io) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create LCD IO");
        return false;
    }

    gpio_config_t rst = {};
    rst.pin_bit_mask = 1ULL << board::LCD_RST;
    rst.mode = GPIO_MODE_OUTPUT;
    gpio_config(&rst);

    initGC9A01();

    gpio_config_t bl = {};
    bl.pin_bit_mask = 1ULL << board::LCD_BL;
    bl.mode = GPIO_MODE_OUTPUT;
    gpio_config(&bl);
    setBacklight(true);

    s_ready = true;
    ESP_LOGI(TAG, "GC9A01 ready (custom init), fb=%p", s_fb);
    return true;
}

uint16_t* Display::framebuffer() { return s_fb; }

void Display::flush()
{
    if (!s_ready || !g_io) return;
    const uint8_t x0 = static_cast<uint8_t>(board::LCD_XOFF);
    const uint8_t y0 = static_cast<uint8_t>(board::LCD_YOFF);
    const uint8_t ca[] = {0, x0, 0, static_cast<uint8_t>(x0 + WIDTH - 1)};
    const uint8_t ra[] = {0, y0, 0, static_cast<uint8_t>(y0 + HEIGHT - 1)};
    esp_lcd_panel_io_tx_param(g_io, 0x2A, ca, 4);
    esp_lcd_panel_io_tx_param(g_io, 0x2B, ra, 4);
    esp_lcd_panel_io_tx_color(g_io, 0x2C, s_fb, WIDTH * HEIGHT * sizeof(uint16_t));
}

void Display::setBacklight(bool on)
{
    gpio_set_level(static_cast<gpio_num_t>(board::LCD_BL), on ? 1 : 0);
}

void Display::clear(uint16_t color)
{
    if (!s_fb) return;
    // framebuffer хранится в big-endian RGB565 (как ждёт GC9A01)
    color = static_cast<uint16_t>((color >> 8) | (color << 8));
    const uint32_t word = (static_cast<uint32_t>(color) << 16) | color;
    auto* dst = reinterpret_cast<uint32_t*>(s_fb);
    for (int i = 0; i < (WIDTH * HEIGHT) / 2; ++i) dst[i] = word;
}

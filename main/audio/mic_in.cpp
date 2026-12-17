#include "mic_in.hpp"
#include "board.h"

#include "driver/i2s_std.h"
#include "driver/i2s_common.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

static const char* TAG = "mic_in";

namespace {
i2s_chan_handle_t s_rx = nullptr;
}

bool MicIn::init(int sample_rate)
{
    if (s_rx) return true;

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 4;
    chan_cfg.dma_frame_num = 240;
    esp_err_t err = i2s_new_channel(&chan_cfg, nullptr, &s_rx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_new_channel: %s", esp_err_to_name(err));
        return false;
    }

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(static_cast<uint32_t>(sample_rate)),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,
                                                       I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = static_cast<gpio_num_t>(board::I2S_IN_SCK),
            .ws   = static_cast<gpio_num_t>(board::I2S_IN_WS),
            .dout = I2S_GPIO_UNUSED,
            .din  = static_cast<gpio_num_t>(board::I2S_IN_SD),
            .invert_flags = {},
        },
    };
    err = i2s_channel_init_std_mode(s_rx, &std_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_channel_init_std_mode: %s", esp_err_to_name(err));
        return false;
    }
    err = i2s_channel_enable(s_rx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_channel_enable: %s", esp_err_to_name(err));
        return false;
    }
    ESP_LOGI(TAG, "I2S1 stereo mic @ %d Hz", sample_rate);
    return true;
}

size_t MicIn::read(int32_t* stereo_frames, size_t frames, uint32_t timeout_ms)
{
    if (!s_rx) return 0;
    size_t got = 0;
    if (i2s_channel_read(s_rx, stereo_frames, frames * 2 * sizeof(int32_t), &got,
                         pdMS_TO_TICKS(timeout_ms)) != ESP_OK) return 0;
    return got / (2 * sizeof(int32_t));
}

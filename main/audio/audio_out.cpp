#include "audio_out.hpp"
#include "board.h"

#include "driver/i2s_std.h"
#include "driver/i2s_common.h"
#include "esp_log.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"

#include <algorithm>
#include <vector>

static const char* TAG = "audio_out";

namespace {
i2s_chan_handle_t s_tx = nullptr;
int s_rate = 48000;
float s_vol = 1.0f;
bool s_muted = false;
}

bool AudioOut::init(int sample_rate)
{
    if (s_tx) return true;
    s_rate = sample_rate;

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 6;
    chan_cfg.dma_frame_num = 256;
    chan_cfg.auto_clear_after_cb = true;

    esp_err_t err = i2s_new_channel(&chan_cfg, &s_tx, nullptr);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_new_channel: %s", esp_err_to_name(err));
        return false;
    }

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(static_cast<uint32_t>(sample_rate)),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                       I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,          // MAX98357A не требует MCLK
            .bclk = static_cast<gpio_num_t>(board::I2S_OUT_BCLK),
            .ws   = static_cast<gpio_num_t>(board::I2S_OUT_WS),
            .dout = static_cast<gpio_num_t>(board::I2S_OUT_DOUT),
            .din  = I2S_GPIO_UNUSED,
            .invert_flags = {},
        },
    };

    err = i2s_channel_init_std_mode(s_tx, &std_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_channel_init_std_mode: %s", esp_err_to_name(err));
        return false;
    }
    err = i2s_channel_enable(s_tx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2s_channel_enable: %s", esp_err_to_name(err));
        return false;
    }

    ESP_LOGI(TAG, "I2S0 stereo out @ %d Hz (BCLK=%d WS=%d DOUT=%d)",
             sample_rate, board::I2S_OUT_BCLK, board::I2S_OUT_WS, board::I2S_OUT_DOUT);
    return true;
}

size_t AudioOut::write(const uint8_t* pcm, size_t len, uint32_t timeout_ms)
{
    if (!s_tx || s_muted) return len; // при mute «поглощаем» данные
    if (s_vol >= 0.999f) {
        size_t written = 0;
        if (i2s_channel_write(s_tx, pcm, len, &written,
                              pdMS_TO_TICKS(timeout_ms)) != ESP_OK) return 0;
        return written;
    }

    // Мягкая программная громкость для 16-битного стерео.
    const size_t frames = len / 4;
    static std::vector<int16_t> buf;
    buf.resize(frames * 2);
    const auto* src = reinterpret_cast<const int16_t*>(pcm);
    for (size_t i = 0; i < frames * 2; ++i) {
        int32_t v = static_cast<int32_t>(src[i] * s_vol);
        buf[i] = static_cast<int16_t>(std::clamp<int32_t>(v, -32768, 32767));
    }
    size_t written = 0;
    if (i2s_channel_write(s_tx, buf.data(), buf.size() * sizeof(int16_t), &written,
                          pdMS_TO_TICKS(timeout_ms)) != ESP_OK) return 0;
    return written; // размер буфера совпадает с размером входных PCM-байт
}

void AudioOut::setVolume(float v) { s_vol = std::clamp(v, 0.0f, 1.0f); }
void AudioOut::mute(bool m) { s_muted = m; }
int AudioOut::sampleRate() { return s_rate; }

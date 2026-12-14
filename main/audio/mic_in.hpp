#pragma once

#include <cstddef>
#include <cstdint>

// Вход: 2x INMP441 в стерео на I2S1 (общие SCK/WS/SD, L/R разделяет каналы).
class MicIn {
public:
    static bool init(int sample_rate = 16000);
    static size_t read(int32_t* stereo_frames, size_t frames, uint32_t timeout_ms = 1000);
};

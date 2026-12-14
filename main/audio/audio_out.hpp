#pragma once

#include <cstddef>
#include <cstdint>

// Стерео I2S-выход. По умолчанию рассчитан на 2x MAX98357A
// (один сконфигурирован на левый канал, второй — на правый).
class AudioOut {
public:
    static bool init(int sample_rate = 48000);
    static size_t write(const uint8_t* pcm, size_t len, uint32_t timeout_ms = 1000);
    static void setVolume(float v);   // 0..1
    static void mute(bool m);
    static int sampleRate();
};

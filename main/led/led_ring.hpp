#pragma once

#include "display/eyes.hpp"
#include <cstdint>

// Два кольца WS2812-8: подсветка «глаз» и реакция на эмоции/звук.
class LedRing {
public:
    static bool init();
    static void setEmotion(Eyes::Emotion e);
    static void setLevel(float level);   // 0..1, громкость/активность
    static void tick(uint32_t now_ms);   // ~30 fps
    static void off();
};

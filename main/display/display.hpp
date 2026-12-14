#pragma once

#include <cstdint>

// GC9A01 240x240, RGB565 framebuffer в PSRAM.
class Display {
public:
    static constexpr int WIDTH  = 240;
    static constexpr int HEIGHT = 240;

    static bool init();
    static uint16_t* framebuffer();   // 240*240*2 байт, валидно после init()
    static void flush();              // отправить весь кадр на экран
    static void setBacklight(bool on);

    static void clear(uint16_t color = 0x0000);

private:
    static uint16_t* s_fb;
    static bool s_ready;
};

#pragma once

// ============================================================
//  Распиновка по умолчанию. Меняйте здесь под свою плату.
//  ВАЖНО (ESP32-S3 N16R8 / WROOM-1 с октальной PSRAM):
//    GPIO 26..32 заняты PSRAM, GPIO 33..37 — флеш/PSRAM.
//    Используйте только 0..25 и 38..42 (43/44 — USB).
// ============================================================

namespace board {

// --- GC9A01, круглый TFT 240x240, SPI ---
constexpr int LCD_SCK   = 12;
constexpr int LCD_MOSI  = 11;
constexpr int LCD_MISO  = -1;   // дисплей не отдаёт данные
constexpr int LCD_CS    = 10;
constexpr int LCD_DC    = 9;
constexpr int LCD_RST   = 8;
constexpr int LCD_BL    = 7;
constexpr int LCD_SPI_HOST = 1; // SPI1_HOST / SPI2_HOST = 1

// Некоторые круглые модули имеют сдвиг области вывода.
constexpr int LCD_XOFF  = 0;
constexpr int LCD_YOFF  = 0;
constexpr bool LCD_INVERT = false;
constexpr bool LCD_MIRROR_X = false;
constexpr bool LCD_MIRROR_Y = false;

// --- I2S0: стерео выход (2x MAX98357A) ---
constexpr int I2S_OUT_BCLK = 17;
constexpr int I2S_OUT_WS   = 18;
constexpr int I2S_OUT_DOUT = 19;
constexpr int I2S_OUT_MCLK = -1; // MAX98357A MCLK не нужен

// --- I2S1: стерео вход (2x INMP441) ---
// Общие SCK/WS/SD; у одного микрофона L/R -> VCC (левый),
// у второго L/R -> GND (правый).
constexpr int I2S_IN_SCK = 14;
constexpr int I2S_IN_WS  = 15;
constexpr int I2S_IN_SD  = 16;

// --- I2C: только если поставите ES8311 вместо MAX98357A ---
constexpr int I2C_SDA = 4;
constexpr int I2C_SCL = 5;

// --- WS2812-8 кольца ---
constexpr int LED_RING1_PIN = 20;
constexpr int LED_RING2_PIN = 21;
constexpr int LED_RING1_COUNT = 8;
constexpr int LED_RING2_COUNT = 8;

// --- Аудио ---
constexpr int AUDIO_SAMPLE_RATE = 48000; // выход
constexpr int MIC_SAMPLE_RATE   = 16000; // вход (для голоса)

// --- WiFi: заполните своими данными или переопределите в sdkconfig ---
#ifndef WIFI_SSID
#define WIFI_SSID "YOUR_WIFI_SSID"
#endif
#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"
#endif

// Пример интернет-потока (замените на свой радио-URL / WAV).
// Парсер в http_stream.cpp умеет WAV/PCM и сообщает про MP3/AAC.
#ifndef STREAM_URL
#define STREAM_URL "http://example.com/stream.wav"
#endif

// Для MP3/AAC-потока (esp-adf, фаза 3).
#ifndef MP3_STREAM_URL
#define MP3_STREAM_URL "http://example.com/stream.mp3"
#endif

} // namespace board

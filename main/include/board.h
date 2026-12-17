#pragma once

#include <cstdint>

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
constexpr bool LCD_INVERT = true;  // модули GC9A01 требуют инверсию (чёрный = чёрный)
constexpr bool LCD_BGR    = true;  // типовой модуль GC9A01: порядок BGR при подаче RGB565
constexpr bool LCD_MIRROR_X = false;
constexpr bool LCD_MIRROR_Y = false;

// --- I2S0: стерео выход (PCM5102A -> XH-A232 на TPA3110D2, одна стереоплата) ---
// PCM5102A работает от внутреннего PLL: пин SCK модуля GY-PCM5102
// нужно прижать к GND (перемычкой на плате), иначе звука не будет.
constexpr int I2S_OUT_BCLK = 17;
constexpr int I2S_OUT_WS   = 18;
constexpr int I2S_OUT_DOUT = 19;
constexpr int I2S_OUT_MCLK = -1; // MCLK ESP32 не используется; SCK модуля -> GND

// --- I2S1: стерео вход (2x INMP441) ---
// Общие SCK/WS/SD; у одного микрофона L/R -> VCC (левый),
// у второго L/R -> GND (правый).
constexpr int I2S_IN_SCK = 14;
constexpr int I2S_IN_WS  = 15;
constexpr int I2S_IN_SD  = 16;

// --- I2C: зарезервировано (ES8311 / будущий TAS5760) ---
constexpr int I2C_SDA = 4;
constexpr int I2C_SCL = 5;

// --- Кнопка (активный уровень — низкий, внутренний подтяжку к VCC) ---
constexpr int BUTTON_PIN = 23;              // свободный GPIO, не BOOT
constexpr uint32_t BUTTON_LONG_PRESS_MS = 1500;

// --- Переключение источника звука ---
// GY-PCM5102 XSMT: LOW = мягкий mute ЦАП. Внешний BT-приёмник подключён
// к входу XH-A232 постоянно; в BT-режиме ЦАП глушим через XSMT.
constexpr int DAC_XSMT_PIN = 22;

// --- WiFi provisioning (SoftAP, приложение ESP SoftAP Prov) ---
#define PROV_AP_NAME "LEHA-SPEAKER"
#define PROV_AP_PASS "leha1234"   // минимум 8 символов
#define PROV_POP     "leha2026"

// --- Аудио ---
constexpr int AUDIO_SAMPLE_RATE = 48000; // выход
constexpr int MIC_SAMPLE_RATE   = 16000; // вход (для голоса)

// XH-A232 — стереоплата на TPA3110D2, питание 8–26 В: 3S (9–12.6 В) в норме.
// PCM5102A выдаёт до 2.1 Вrms на 0 dBFS, поэтому стартовый цифровой уровень
// снижен до 0.20. ВАЖНО: у части плат GAIN прошит на 36 дБ — проверьте
// джамперы GAIN0/GAIN1 (нужно 20 дБ) или добавьте входной делитель/пот.
constexpr float AUDIO_DEFAULT_VOLUME = 0.20f;
constexpr int   AMP_BOARD_COUNT      = 1;    // одна стереоплата
constexpr int   AMP_TARGET_W         = 5;    // целевая мощность на канал
constexpr int   AMP_GAIN_DB          = 20;   // GAIN0=0, GAIN1=0 у TPA3110D2

// --- Питание: 3×18650 (3S) + Mini360 (MP2307) -> 3.3 В для логики ---
constexpr int   BATT_CELLS   = 3;
constexpr float BATT_MAX_V   = 12.6f;  // полностью заряженная 3S
constexpr float BATT_NOM_V   = 11.1f;
constexpr float BATT_MIN_V   = 9.0f;   // ниже — пора на зарядку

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

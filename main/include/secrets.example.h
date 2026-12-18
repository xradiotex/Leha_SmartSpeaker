#pragma once

// ============================================================
//  Секреты и настройки (скопируйте в main/include/secrets.h).
//  Файл secrets.h в git не попадает (см. .gitignore).
// ============================================================

// --- Wi-Fi 2.4 GHz ---
#define WIFI_SSID     "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

// --- Облачный ИИ (Google Gemini, бесплатный тариф AI Studio) ---
// Ключ: https://aistudio.google.com/apikey
// Пустой ключ = оффлайн-режим: глаза, характер, эмоции, погода (без голоса и музыки).
#define GEMINI_API_KEY       ""
#define GEMINI_MODEL         "gemini-3.5-flash-lite"
#define GEMINI_TTS_MODEL     "gemini-3.8-flash-lite-tts"
#define GEMINI_TTS_VOICE     "Kore"
#define GEMINI_USE_SEARCH    1
#define ENABLE_AI            1
#define TTS_ENABLED          1

// --- Время: POSIX TZ. MSK-3 = Москва UTC+3; для Калининграда EET-2 ---
#define TIMEZONE_STR         "MSK-3"

// --- Геолокация для погоды: 0 = авто (ip-api.com), 1 = вручную ---
#define GEO_MANUAL           0
#define GEO_LAT              55.7558f
#define GEO_LON              37.6173f
#define GEO_CITY             ""

// --- Звук: порог голоса и «крика» в dBFS ---
// INMP441: -26 dBFS при 94 дБ SPL, обычная речь ~ -60..-50 dBFS.
#define VOICE_THRESHOLD_DB   -60.0f
#define LOUD_THRESHOLD_DB    -35.0f

# Leha Smart Speaker — ESP32-S3 N16R8

Умная колонка в стиле **XiaoZhi**, но со **стереовыходом** и **глазами Cozmo** на круглом GC9A01 240×240.

## Что есть в железе

| Компонент | Кол-во | Роль |
|---|---|---|
| ESP32-S3 N16R8 | 1 | 16 MB flash, 8 MB PSRAM, два I2S |
| INMP441 | 2 | стерео вход (микрофоны) |
| GC9A01 1.28" 240×240 | 1 | глаза / эмоции |
| WS2812-8 (ICQMCU) | 2 | подсветка-реакции |

## Ключевые решения

1. **Фреймворк: ESP-IDF (через PlatformIO).** Для полноценного ассистента нужны wake word (esp-sr), Opus, WebSocket, аудиопаплайн — всё это родное для IDF. Arduino-прототип проще, но быстро упрётся в потолок.
2. **Стерео-ЦАП: 2× MAX98357A.** По одному модулю на канал; у одного вывод выбора слота L/R в состояние «left», у второго — «right». Общие BCLK/WS/DIN. **Не требуют I2C и MCLK** — поэтому базовый каркас работает без внешних компонентов.
   - Альтернатива: **ES8311** (один стерео DAC+ADC, управляется по I2C) — понадобится `esp-adf` и I2C `SDA=4, SCL=5`.
3. **Два INMP441** висят на **одном I2S1** в стерео: общие `SCK/WS/SD`, у одного пин `L/R` → VCC (левый), у второго → GND (правый).
4. **Ассистент:** не писать сервер и протокол с нуля — взять opensource-прошивку **`78/xiaozhi-esp32`** и портировать на неё свои дисплей/LED/стерео. Это экономит месяцы работы.

## ВАЖНО: распиновка ESP32-S3 N16R8

На модулях с **октальной PSRAM** GPIO **26–32** заняты PSRAM, а **33–37** — флеш/PSRAM. Их **нельзя** использовать. Безопасные: **0–25** и **38–42** (43/44 — USB D±).

### Подключение (по умолчанию, правится в `main/include/board.h`)

| Сигнал | GPIO |
|---|---|
| GC9A01 SCK / MOSI / CS / DC / RST / BLK | 12 / 11 / 10 / 9 / 8 / 7 |
| I2S0 BCLK / WS / DOUT (MAX98357A ×2) | 17 / 18 / 19 |
| I2S1 SCK / WS / SD (INMP441 ×2) | 14 / 15 / 16 |
| WS2812 кольцо 1 / кольцо 2 | 20 / 21 |
| I2C SDA / SCL (только для ES8311) | 4 / 5 |

> Проверьте свой конкретный модуль: у части круглых GC9A01 нужен сдвиг `LCD_XOFF/LCD_YOFF` или инверсия — константы в `board.h`.

## Структура

```
Leha_SmartSpeaker/
├─ platformio.ini
├─ sdkconfig.defaults          # PSRAM, 240 MHz, FreeRTOS 1000 Hz
├─ CMakeLists.txt
└─ main/
   ├─ CMakeLists.txt
   ├─ app_main.cpp             # инициализация + цикл отрисовки 30 fps
   ├─ include/board.h          # все пины и константы
   ├─ display/
   │  ├─ display.hpp/.cpp      # SPI + GC9A01 + RGB565 framebuffer в PSRAM
   │  └─ eyes.hpp/.cpp         # глаза Cozmo, эмоции, морфинг, моргание, взгляд
   ├─ led/led_ring.hpp/.cpp    # два WS2812-8, реакции на эмоции и громкость
   ├─ audio/
   │  ├─ audio_out.hpp/.cpp    # I2S0 стерео 16-bit, громкость, mute
   │  ├─ mic_in.hpp/.cpp       # I2S1 стерео вход 2× INMP441 (32-bit)
   │  └─ http_stream.hpp/.cpp  # HTTP-поток → I2S, парсер WAV/PCM
   ├─ net/wifi.hpp/.cpp        # WiFi STA
   └─ assistant/assistant.hpp/.cpp  # каркас протокола XiaoZhi + события
```

## Сборка

```bash
cd Leha_SmartSpeaker
pio run -e esp32s3-n16r8
pio run -e esp32s3-n16r8 -t upload
pio device monitor
```

Перед сборкой заполните `WIFI_SSID`/`WIFI_PASSWORD` и (при желании) `STREAM_URL` в `main/include/board.h`.

## План разработки

### Фаза 1 — «оживший экран» ✅ (реализовано в каркасе)
- GC9A01 + framebuffer в PSRAM, 30 fps.
- Глаза Cozmo: нейтральные, счастливые, грустные, злые, удивлённые, сонные, любовь, слушаю, говорю + моргание и движение зрачков.
- Два WS2812-кольца с цветами под эмоции и громкость.
- Демо-цикл эмоций в `app_main.cpp`.

### Фаза 2 — аудио и интернет ✅ (базовый каркас)
- Стерео I2S-выход на 2× MAX98357A.
- WiFi + HTTP-клиент, поток WAV/PCM → I2S, индикатор RMS на кольцах.
- **Ограничение:** сейчас поддерживается только WAV/PCM. Большинство интернет-радио — MP3/AAC.

### Фаза 3 — MP3/AAC и ассистент (TODO)
1. Подключить **esp-adf**: положите `esp-adf` и в root `CMakeLists.txt` добавьте
   ```cmake
   if(DEFINED ENV{ADF_PATH})
     include($ENV{ADF_PATH}/CMakeLists.txt)
   endif()
   ```
   в `REQUIRES` main-компонента: `audio_pipeline audio_stream audio_decoder`.
2. Заменить `http_stream.cpp` на пайплайн `http → mp3_decoder/aac_decoder → i2s_stream`.
3. Подключить **esp-sr** для wake word.
4. Реализовать протокол XiaoZhi: WebSocket + JSON control + binary Opus.
   - Исходники протокола и сервер: `https://github.com/78/xiaozhi-esp32`
   - Протокол: `https://github.com/78/xiaozhi-esp32/blob/main/docs/websocket.md`
5. Из JSON-событий сервера вызывать `Eyes::setEmotion()` и `LedRing::setEmotion()`.

## Что проверить при первой сборке

- Версия IDF: esp_lcd GC9A01 драйвер доступен в IDF ≥ 5.1. Если `esp_lcd_new_panel_gc9a01` отсутствует — замените на кастомную инициализацию командами GC9A01.
- API `led_strip` довольно свежий (RMT). При ошибке сборки сверьте поля `led_strip_rmt_config_t` с вашей версией IDF.
- Точки `APP_VERSION`, `WIFI_SSID`, `STREAM_URL` передаются через `build_flags`/`board.h`.
- Для воспроизведения MP3 без esp-adf можно временно использовать готовый WAV-файл, доступный по HTTP.

---

Если хотите, следующим шагом могу:
1) завернуть всё в Arduino-вариант для быстрого прототипа,
2) сразу подключить esp-adf и MP3-поток,
3) склонировать `xiaozhi-esp32` и портировать туда глаза/LED/стерео.

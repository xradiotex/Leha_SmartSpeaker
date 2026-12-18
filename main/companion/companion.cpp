#include "companion.hpp"
#include "board.h"
#include "ai/gemini.hpp"
#include "audio/audio_out.hpp"
#include "audio/mp3_player.hpp"
#include "audio/sound_locator.hpp"
#include "brain/brain.hpp"
#include "music/hitmo.hpp"
#include "net/weather.hpp"
#include "net/wifi.hpp"

#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <cstring>
#include <ctime>
#include <string>

static const char* TAG = "companion";

namespace {

TaskHandle_t s_task = nullptr;
volatile bool s_run = false;
volatile bool s_manual = false;
volatile bool s_busy = false;
volatile uint32_t s_session = 0;

Weather::Info s_weather;
bool s_weatherFetched = false;
uint32_t s_lastWeatherMs = 0;
bool s_sntpStarted = false;

uint32_t nowMs()
{
    return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

void ensureSntp()
{
    if (s_sntpStarted || !Wifi::connected()) return;
    s_sntpStarted = true;
    esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    const esp_err_t err = esp_netif_sntp_init(&sntp);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "SNTP started");
    } else {
        ESP_LOGW(TAG, "SNTP init: %s", esp_err_to_name(err));
    }
}

void refreshWeather()
{
    Weather::Info w;
    if (Weather::refresh(w)) {
        s_weather = w;
        s_weatherFetched = true;
        s_lastWeatherMs = nowMs();
        Brain::onWeather(w);
    } else {
        // Повторим попытку через ~2 минуты.
        s_weatherFetched = true;
        s_lastWeatherMs = nowMs() - 18U * 60U * 1000U;
    }
}

void companionTask(void*)
{
    ESP_LOGI(TAG, "Companion task ready (AI %s)", Gemini::enabled() ? "ON" : "OFFLINE");

    // Часовой пояс один раз на задачу.
    setenv("TZ", TIMEZONE_STR, 1);
    tzset();
    Mp3Player::start();

    while (true) {
        if (!s_run) {
            vTaskDelay(pdMS_TO_TICKS(40));
            continue;
        }

        const uint32_t session = s_session;
        auto active = [session]() {
            return s_run && s_session == session;
        };

        ESP_LOGI(TAG, "Companion session started");
        ensureSntp();

        enum class St { Idle, Recording, PlayingMusic };
        St st = St::Idle;
        uint32_t lastMs = nowMs();
        uint32_t speechRunMs = 0;
        uint32_t ignoreVoiceUntil = nowMs() + 1500;
        uint32_t musicStartMs = 0;
        bool musicSeenRunning = false;

        s_busy = false;

        while (active()) {
            const uint32_t now = nowMs();
            uint32_t dt = now - lastMs;
            lastMs = now;
            if (dt > 200) dt = 200;

            // Погода раз в 20 минут (и при старте).
            if (st == St::Idle && !s_sntpStarted) ensureSntp();
            if (st == St::Idle && Wifi::connected() &&
                (!s_weatherFetched || now - s_lastWeatherMs > 20U * 60U * 1000U)) {
                refreshWeather();
                if (!active()) break;
            }

            if (st == St::Idle) {
                // Ручной запуск прослушивания (кнопка).
                if (s_manual) {
                    s_manual = false;
                    if (!Gemini::enabled()) {
                        ESP_LOGW(TAG, "AI disabled: fill GEMINI_API_KEY in secrets.h");
                    } else if (!Wifi::connected()) {
                        ESP_LOGW(TAG, "No WiFi: cannot call Gemini");
                        Brain::setPhase(Brain::Phase::Idle);
                    } else {
                        Brain::setPhase(Brain::Phase::Listening);
                        if (SoundLocator::startRecord(8000, 900)) {
                            st = St::Recording;
                            speechRunMs = 0;
                            ESP_LOGI(TAG, "Manual listen: recording...");
                        } else {
                            Brain::setPhase(Brain::Phase::Idle);
                        }
                    }
                    vTaskDelay(pdMS_TO_TICKS(15));
                    continue;
                }

                if (!Gemini::enabled()) {
                    // Офлайн-режим: только характер/глаза/погода.
                    vTaskDelay(pdMS_TO_TICKS(50));
                    continue;
                }

                if (!Wifi::connected()) {
                    speechRunMs = 0;
                    vTaskDelay(pdMS_TO_TICKS(50));
                    continue;
                }

                // Голосовая активация (VAD): 2 окна подряд выше порога.
                if (ignoreVoiceUntil != 0 && static_cast<int32_t>(ignoreVoiceUntil - now) > 0) {
                    speechRunMs = 0;
                    vTaskDelay(pdMS_TO_TICKS(15));
                    continue;
                }
                const float level = SoundLocator::levelDb();
                if (level > VOICE_THRESHOLD_DB) {
                    speechRunMs += dt;
                } else {
                    speechRunMs = 0;
                }
                if (speechRunMs >= 70U) {
                    speechRunMs = 0;
                    if (SoundLocator::startRecord(8000, 900)) {
                        Brain::setPhase(Brain::Phase::Listening);
                        st = St::Recording;
                        ESP_LOGI(TAG, "Voice detected (%.1f dB): recording...", (double)level);
                    }
                }
            } else if (st == St::Recording) {
                if (!SoundLocator::recordDone()) {
                    vTaskDelay(pdMS_TO_TICKS(15));
                    continue;
                }

                const bool hadSpeech = SoundLocator::recordHasSpeech();
                if (!hadSpeech || !active()) {
                    SoundLocator::releaseRecord();
                    Brain::setPhase(Brain::Phase::Idle);
                    ignoreVoiceUntil = nowMs() + 250;
                    st = St::Idle;
                    ESP_LOGI(TAG, "No speech recorded");
                    continue;
                }

                size_t wavLen = 0;
                const uint8_t* wav = SoundLocator::recordWav(&wavLen);
                s_busy = true;
                Brain::setPhase(Brain::Phase::Thinking);
                ESP_LOGI(TAG, "Recorded WAV %u bytes -> Gemini...", static_cast<unsigned>(wavLen));

                Gemini::ChatResult res;
                const bool chatOk = Gemini::chat(wav, wavLen, Brain::moodPrompt(), res);
                SoundLocator::releaseRecord();

                if (!active()) {
                    s_busy = false;
                    break;
                }

                if (!chatOk || !res.ok) {
                    ESP_LOGW(TAG, "No AI answer");
                    Brain::setPhase(Brain::Phase::Idle);
                    ignoreVoiceUntil = nowMs() + 1000;
                    st = St::Idle;
                    s_busy = false;
                    continue;
                }

                // Тон пользователя -> эмоциональное состояние.
                Brain::onUserTone(res.tone.c_str(), res.emotion.c_str());

                // Музыкальная команда -> поиск на hitmoz.
                std::string mp3Url, mp3Title;
                if (res.action == "music" && !res.query.empty() && active()) {
                    ESP_LOGI(TAG, "Music request: '%s'", res.query.c_str());
                    if (Hitmo::search(res.query, mp3Url, mp3Title)) {
                        if (res.reply.empty()) {
                            res.reply = "Сейчас включу " + (mp3Title.empty() ? res.query : mp3Title);
                        }
                    } else if (res.reply.empty()) {
                        res.reply = "Не нашла такую песню, извини.";
                    }
                    if (!active()) {
                        s_busy = false;
                        break;
                    }
                }

                // Озвучка ответа.
                if (!res.reply.empty() && active()) {
                    Brain::setPhase(Brain::Phase::Speaking);
                    std::string hint;
                    if (Brain::isOffended() && res.tone != "praise") {
                        hint = "cold, restrained and hurt";
                    }
                    const bool spoken = Gemini::speak(res.reply, res.emotion, hint);
                    if (!spoken) {
                        ESP_LOGW(TAG, "TTS не сработал (проверьте GEMINI_TTS_MODEL / квоту)");
                    }
                }

                if (!active()) {
                    s_busy = false;
                    break;
                }

                // Эмоциональная реакция после реплики.
                Brain::onReaction(res.emotion.c_str(), 3200);

                if (!mp3Url.empty() && active()) {
                    Mp3Player::playUrl(mp3Url, mp3Title);
                    Brain::onMusicPlaying(true);
                    st = St::PlayingMusic;
                    musicStartMs = nowMs();
                    musicSeenRunning = false;
                    ESP_LOGI(TAG, "Music queued: %s", mp3Title.c_str());
                } else {
                    Brain::setPhase(Brain::Phase::Idle);
                    ignoreVoiceUntil = nowMs() + 1300;
                    st = St::Idle;
                }
                s_busy = false;
            } else if (st == St::PlayingMusic) {
                // Ручное прерывание музыки кнопкой -> сразу слушаем.
                if (s_manual) {
                    Mp3Player::stop();
                    uint32_t waitStart = nowMs();
                    while (Mp3Player::running() && nowMs() - waitStart < 1200U && active()) {
                        vTaskDelay(pdMS_TO_TICKS(20));
                    }
                    Brain::onMusicPlaying(false);
                    st = St::Idle;
                    // Сразу начинаем слушать вручную (Idle обработает s_manual).
                    s_manual = true;
                    ignoreVoiceUntil = nowMs() + 300;
                    vTaskDelay(pdMS_TO_TICKS(15));
                    continue;
                }

                if (Mp3Player::running()) musicSeenRunning = true;
                const bool ended = !Mp3Player::running() &&
                    (musicSeenRunning || (nowMs() - musicStartMs) > 8000U);
                if (ended) {
                    ESP_LOGI(TAG, "Music ended");
                    Brain::onMusicPlaying(false);
                    Brain::setPhase(Brain::Phase::Idle);
                    ignoreVoiceUntil = nowMs() + 900;
                    st = St::Idle;
                }
            }

            vTaskDelay(pdMS_TO_TICKS(15));
        }

        ESP_LOGI(TAG, "Companion session stopping");
        Mp3Player::stop();
        SoundLocator::cancelRecord();
        for (int i = 0; i < 100 && SoundLocator::recordBusy(); ++i) {
            vTaskDelay(pdMS_TO_TICKS(5));
        }
        SoundLocator::releaseRecord();
        Brain::setPhase(Brain::Phase::Idle);
        s_busy = false;
        s_manual = false;
    }
}

} // namespace

void Companion::start()
{
    if (s_task && s_run) return;
    s_manual = false;
    s_busy = false;
    if (!s_task) {
        s_session = s_session + 1;
        s_run = true;
        if (xTaskCreate(companionTask, "companion", 16384, nullptr, 4, &s_task) != pdPASS) {
            s_run = false;
            s_task = nullptr;
            ESP_LOGE(TAG, "companion task create failed");
        }
        return;
    }
    s_session = s_session + 1;
    s_run = true;
}

void Companion::stop()
{
    // Не блокируем вызывающего (главный цикл/кнопка): задача сама завершит
    // текущую сессию и освободит ресурсы, как только вернётся из сети/TTS.
    s_run = false;
    s_session = s_session + 1;
    s_manual = false;
    Mp3Player::stop();
    SoundLocator::cancelRecord();
}

void Companion::triggerManual()
{
    if (!s_task || !s_run) return;
    s_manual = true;
    ESP_LOGI(TAG, "Manual trigger");
}

bool Companion::busy()
{
    return s_busy || Mp3Player::running();
}

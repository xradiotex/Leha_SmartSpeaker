#include "brain.hpp"
#include "board.h"
#include "audio/sound_locator.hpp"
#include "display/eyes.hpp"

#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

static const char* TAG = "brain";

namespace Brain {
namespace {

struct Persist {
    uint32_t magic;
    float happiness, joy, anger, offense, friendliness, energy, boredom;
    uint32_t offenseRemainSec;
};
constexpr uint32_t kPersistMagic = 0x4C454833; // "LEH3"
constexpr const char* kNvsNs = "leha_mood";
constexpr const char* kNvsKey = "state";

struct State {
    // Эмоциональные переменные 0..1
    float happiness = 0.60f;
    float joy = 0.35f;
    float anger = 0.03f;
    float offense = 0.0f;
    float friendliness = 0.68f;
    float energy = 0.65f;
    float boredom = 0.10f;
    float mood = 0.60f;

    float offenseRemainSec = 0.0f;
    uint32_t lastToneMs = 0;
    uint32_t requestTimes[16] = {};
    int reqIdx = 0;

    // Взаимодействие / звук
    float sinceInteractionSec = 0.0f;
    uint32_t lastVoiceMs = 0;      // ms в шкале nowMs главного цикла
    float pan = 0.0f;
    uint32_t lastShoutMs = 0;
    uint32_t shoutTimes[8] = {};
    int shoutIdx = 0;

    // Фаза и реакция
    Phase phase = Phase::Idle;
    char reactionEmotion[16] = "";
    uint32_t reactionUntilMs = 0;
    bool reactionPendingReset = false;

    // Погода
    Weather::Info weather;

    // Тик/сохранение
    uint32_t lastTickMs = 0;
    bool tickInit = false;
    uint32_t lastSaveMs = 0;

    // Только главный цикл (applyToEyes)
    Phase lastPhase = Phase::Idle;
    uint8_t activeAnim = 255;
    uint32_t activeAnimStart = 0;
    uint32_t rng = 0x1234567u;
};

State s;
SemaphoreHandle_t s_mx = nullptr;
char s_animName[24] = "";

void lock() { if (s_mx) xSemaphoreTakeRecursive(s_mx, portMAX_DELAY); }
void unlock() { if (s_mx) xSemaphoreGiveRecursive(s_mx); }

float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
float clampF(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

uint32_t uptimeMs()
{
    return static_cast<uint32_t>(esp_timer_get_time() / 1000);
}

int hourNow(bool* valid)
{
    const time_t t = ::time(nullptr);
    if (t < 1700000000) {
        if (valid) *valid = false;
        return 12;
    }
    struct tm lt{};
    localtime_r(&t, &lt);
    if (valid) *valid = true;
    return lt.tm_hour;
}

const char* timeOfDayText(int hour)
{
    if (hour >= 6 && hour < 12) return "утро";
    if (hour >= 12 && hour < 17) return "день";
    if (hour >= 17 && hour < 23) return "вечер";
    return "ночь";
}

void saveLocked()
{
    if (!s_mx) return;
    nvs_handle_t h;
    if (nvs_open(kNvsNs, NVS_READWRITE, &h) != ESP_OK) return;
    Persist p{};
    p.magic = kPersistMagic;
    p.happiness = s.happiness;
    p.joy = s.joy;
    p.anger = s.anger;
    p.offense = s.offense;
    p.friendliness = s.friendliness;
    p.energy = s.energy;
    p.boredom = s.boredom;
    p.offenseRemainSec = static_cast<uint32_t>(s.offenseRemainSec);
    nvs_set_blob(h, kNvsKey, &p, sizeof(p));
    nvs_commit(h);
    nvs_close(h);
}

void loadLocked()
{
    nvs_handle_t h;
    if (nvs_open(kNvsNs, NVS_READONLY, &h) != ESP_OK) return;
    Persist p{};
    size_t len = sizeof(p);
    if (nvs_get_blob(h, kNvsKey, &p, &len) == ESP_OK && len == sizeof(p) &&
        p.magic == kPersistMagic) {
        s.happiness = clamp01(p.happiness);
        s.joy = clamp01(p.joy);
        s.anger = clamp01(p.anger);
        s.offense = clamp01(p.offense);
        s.friendliness = clamp01(p.friendliness);
        s.energy = clamp01(p.energy);
        s.boredom = clamp01(p.boredom);
        s.offenseRemainSec = static_cast<float>(p.offenseRemainSec);
        ESP_LOGI(TAG, "Loaded mood: happy=%.2f joy=%.2f anger=%.2f offense=%.2f (remain %us)",
                 (double)s.happiness, (double)s.joy, (double)s.anger, (double)s.offense,
                 static_cast<unsigned>(p.offenseRemainSec));
    }
    nvs_close(h);
}

void startOffenseLocked(float addOffense, uint32_t minSec, uint32_t maxSec)
{
    s.offense = clamp01(s.offense + addOffense);
    const uint32_t dur = minSec + (esp_random() % (maxSec - minSec + 1));
    if (s.offenseRemainSec < static_cast<float>(dur)) s.offenseRemainSec = static_cast<float>(dur);
    ESP_LOGW(TAG, "Offended! offense=%.2f, calm down in %u s", (double)s.offense, dur);
}

void recordRequestLocked()
{
    const uint32_t now = uptimeMs();
    s.requestTimes[s.reqIdx] = now;
    s.reqIdx = (s.reqIdx + 1) % 16;
    int recent = 0;
    for (int i = 0; i < 16; ++i) {
        if (s.requestTimes[i] != 0 && now - s.requestTimes[i] < 60000U) ++recent;
    }
    if (recent >= 5) {
        // Слишком частые приставания начинают раздражать.
        s.anger = clamp01(s.anger + 0.025f * static_cast<float>(recent - 4));
        s.happiness = clamp01(s.happiness - 0.01f);
        s.boredom = 0.0f;
    }
}

const char* pickName(const char* const* names, size_t count, uint32_t salt)
{
    s.rng = s.rng * 1664525u + 1013904223u + salt;
    return names[(s.rng >> 8) % count];
}

void reactionAnimFor(const char* emo, char* out, size_t outLen)
{
    const char* name = "Neutral";
    if (!emo) emo = "";
    if (std::strcmp(emo, "joy") == 0 || std::strcmp(emo, "happy") == 0) name = "Glee";
    else if (std::strcmp(emo, "love") == 0) name = "Love";
    else if (std::strcmp(emo, "playful") == 0) name = "Playful";
    else if (std::strcmp(emo, "proud") == 0) name = "Proud";
    else if (std::strcmp(emo, "surprised") == 0) name = "Surprised";
    else if (std::strcmp(emo, "curious") == 0) name = "Curious";
    else if (std::strcmp(emo, "sad") == 0) name = "SadAtYou";
    else if (std::strcmp(emo, "offended") == 0) name = "SadAtYou";
    else if (std::strcmp(emo, "angry") == 0) name = "Angry";
    else if (std::strcmp(emo, "furious") == 0) name = "Furious";
    else if (std::strcmp(emo, "scared") == 0) name = "Scared";
    else if (std::strcmp(emo, "bored") == 0) name = "Bored";
    else if (std::strcmp(emo, "sleepy") == 0) name = "Sleepy";
    else if (std::strcmp(emo, "thankful") == 0) name = "ThankYou";
    else if (std::strcmp(emo, "greeting") == 0) name = "Greeting";
    else if (std::strcmp(emo, "listening") == 0) name = "Listening";
    else if (std::strcmp(emo, "thinking") == 0) name = "Thinking";
    std::snprintf(out, outLen, "%s", name);
}

void applyToneLocked(const char* tone, const char* emotionHint)
{
    const uint32_t now = uptimeMs();
    s.lastToneMs = now;
    s.sinceInteractionSec = 0.0f;
    s.boredom = clamp01(s.boredom - 0.35f);
    recordRequestLocked();

    const char* hint = emotionHint ? emotionHint : "";
    if (std::strcmp(tone, "praise") == 0) {
        s.happiness = clamp01(s.happiness + 0.12f);
        s.joy = clamp01(s.joy + 0.18f);
        s.anger = clamp01(s.anger - 0.12f);
        s.offense = clamp01(s.offense - 0.22f);
        s.friendliness = clamp01(s.friendliness + 0.05f);
        if (s.offenseRemainSec > 0.0f) {
            s.offenseRemainSec *= 0.60f;
            if (s.offenseRemainSec < 20.0f) s.offenseRemainSec = 0.0f;
        }
        if (s.offense < 0.15f) s.offense = 0.0f;
        ESP_LOGI(TAG, "Tone: praise -> happy=%.2f joy=%.2f offense=%.2f",
                 (double)s.happiness, (double)s.joy, (double)s.offense);
    } else if (std::strcmp(tone, "insult") == 0) {
        s.happiness = clamp01(s.happiness - 0.15f);
        s.joy = clamp01(s.joy - 0.20f);
        s.anger = clamp01(s.anger + 0.35f);
        s.friendliness = clamp01(s.friendliness - 0.08f);
        startOffenseLocked(0.45f, 300, 600); // 5-10 минут обиды
        ESP_LOGW(TAG, "Tone: insult -> happy=%.2f anger=%.2f offense=%.2f remain=%.0fs",
                 (double)s.happiness, (double)s.anger, (double)s.offense,
                 (double)s.offenseRemainSec);
    } else if (std::strcmp(tone, "playful") == 0) {
        s.joy = clamp01(s.joy + 0.10f);
        s.happiness = clamp01(s.happiness + 0.05f);
        s.anger = clamp01(s.anger - 0.04f);
        s.friendliness = clamp01(s.friendliness + 0.02f);
        ESP_LOGI(TAG, "Tone: playful -> joy=%.2f", (double)s.joy);
    } else {
        s.happiness = clamp01(s.happiness + 0.015f);
        s.anger = clamp01(s.anger - 0.01f);
        ESP_LOGI(TAG, "Tone: neutral -> happy=%.2f mood=%.2f", (double)s.happiness, (double)s.mood);
    }

    if ((std::strcmp(hint, "joy") == 0 || std::strcmp(hint, "happy") == 0) &&
        std::strcmp(tone, "insult") != 0) {
        s.joy = clamp01(s.joy + 0.04f);
    }
    saveLocked();
}

// Выбор фоновой анимации по состоянию.
const char* chooseIdleAnim(int hour, bool clockValid)
{
    static const char* const kOffended[] = {
        "SadAtYou", "SideEye", "Stubborn", "Disappointed", "Irritated", "Guard", "LookLeft"
    };
    static const char* const kAngry[] = {
        "Angry", "Irritated", "Annoyed", "Frustrated", "Stubborn", "SideEye"
    };
    static const char* const kJoyful[] = {
        "Happy", "Glee", "Giggle", "Laugh", "Playful", "Dance", "Celebration",
        "Love", "Affection", "Shy", "Proud", "Wiggle"
    };
    static const char* const kSad[] = {
        "SadDown", "SadAtYou", "Upset", "Disappointed", "Worried", "Tired"
    };
    static const char* const kBored[] = {
        "Bored", "LookAround", "Yawn", "Saccades", "SideEye", "Tired", "LookLeft", "LookRight"
    };
    static const char* const kSleepy[] = {
        "Sleepy", "Tired", "Yawn", "Asleep", "Blink", "LookDown"
    };
    static const char* const kContent[] = {
        "Content", "Smug", "Confident", "Happy", "Blink", "Affection", "Love", "Curious", "Yes"
    };
    static const char* const kNeutral[] = {
        "Neutral", "Blink", "DoubleBlink", "LookLeft", "LookRight", "LookAround",
        "Curious", "Saccades", "LookUp", "Peekaboo", "Wiggle"
    };
    static const char* const kMorning[] = {
        "WakeUp", "Yawn", "Curious", "Blink", "Neutral", "LookAround"
    };
    static const char* const kRain[] = {
        "Thinking", "Content", "LookDown", "Blink", "Curious", "Smug"
    };
    static const char* const kStorm[] = {
        "Surprised", "Worried", "Scared", "Curious", "Shiver"
    };

    s.rng = s.rng * 1664525u + 1013904223u + uptimeMs();
    const uint32_t roll = (s.rng >> 8) % 100u;

    if (s.offense > 0.35f) {
        return pickName(kOffended, sizeof(kOffended) / sizeof(kOffended[0]), 11);
    }
    if (s.anger > 0.45f) {
        return pickName(kAngry, sizeof(kAngry) / sizeof(kAngry[0]), 12);
    }

    // Погода влияет на фон
    if (s.weather.valid) {
        if (s.weather.cat == Weather::Category::Storm && roll < 12) {
            return pickName(kStorm, sizeof(kStorm) / sizeof(kStorm[0]), 21);
        }
        if ((s.weather.cat == Weather::Category::Rain ||
             s.weather.cat == Weather::Category::Cloudy ||
             s.weather.cat == Weather::Category::Fog) && roll < 14) {
            return pickName(kRain, sizeof(kRain) / sizeof(kRain[0]), 22);
        }
    }

    // Время суток
    const bool night = clockValid && (hour >= 23 || hour < 6);
    const bool morning = clockValid && (hour >= 6 && hour < 10);
    if (morning && roll < 18) {
        return pickName(kMorning, sizeof(kMorning) / sizeof(kMorning[0]), 31);
    }
    if (night && roll < 45) {
        return pickName(kSleepy, sizeof(kSleepy) / sizeof(kSleepy[0]), 32);
    }

    if (s.joy > 0.62f && roll < 62) {
        return pickName(kJoyful, sizeof(kJoyful) / sizeof(kJoyful[0]), 41);
    }
    if (s.mood < 0.32f && roll < 70) {
        return pickName(kSad, sizeof(kSad) / sizeof(kSad[0]), 42);
    }
    if (s.happiness > 0.68f && roll < 45) {
        return pickName(kContent, sizeof(kContent) / sizeof(kContent[0]), 43);
    }
    if (s.boredom > 0.62f && roll < 75) {
        return pickName(kBored, sizeof(kBored) / sizeof(kBored[0]), 44);
    }
    if (s.energy < 0.30f && roll < 60) {
        return pickName(kSleepy, sizeof(kSleepy) / sizeof(kSleepy[0]), 45);
    }
    return pickName(kNeutral, sizeof(kNeutral) / sizeof(kNeutral[0]), 46);
}

} // namespace

void init()
{
    if (!s_mx) s_mx = xSemaphoreCreateRecursiveMutex();
    setenv("TZ", TIMEZONE_STR, 1);
    tzset();
    lock();
    s = State{};
    s.rng = 0x1234567u ^ uptimeMs();
    loadLocked();
    s.offenseRemainSec = clampF(s.offenseRemainSec, 0.0f, 600.0f);
    s.lastTickMs = uptimeMs();
    s.tickInit = true;
    unlock();
    ESP_LOGI(TAG, "Brain ready (persistent mood)");
}

void tick(uint32_t nowMs)
{
    if (!s_mx) return;
    lock();
    if (!s.tickInit) {
        s.lastTickMs = nowMs;
        s.tickInit = true;
    }
    float dt = static_cast<float>(nowMs - s.lastTickMs) * 0.001f;
    s.lastTickMs = nowMs;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 2.0f) dt = 2.0f;
    s.sinceInteractionSec += dt;

    // --- Энергия по времени суток ---
    bool clockValid = false;
    const int hour = hourNow(&clockValid);
    float energyTarget = 0.70f;
    if (clockValid) {
        if (hour >= 6 && hour < 10) energyTarget = 0.62f;
        else if (hour >= 10 && hour < 17) energyTarget = 0.85f;
        else if (hour >= 17 && hour < 22) energyTarget = 0.58f;
        else energyTarget = 0.22f;
    }
    if (s.phase == Phase::Speaking || s.phase == Phase::Listening) {
        energyTarget = clamp01(energyTarget + 0.05f);
    }
    s.energy += (energyTarget - s.energy) * clamp01(dt * 0.008f);

    // --- Затухание эмоций ---
    s.joy += (0.12f - s.joy) * clamp01(dt * 0.0045f);
    s.happiness += (0.58f - s.happiness) * clamp01(dt * 0.0008f);
    s.anger += (0.02f - s.anger) * clamp01(dt * (s.offenseRemainSec > 0.0f ? 0.0008f : 0.004f));
    s.friendliness += (0.62f - s.friendliness) * clamp01(dt * 0.0004f);

    if (s.offenseRemainSec > 0.0f) {
        s.offenseRemainSec -= dt;
        s.offense = clamp01(s.offense - 0.0002f * dt);
        if (s.offenseRemainSec <= 0.0f) {
            s.offenseRemainSec = 0.0f;
            ESP_LOGI(TAG, "Offense cooled down (offense=%.2f)", (double)s.offense);
        }
    } else {
        s.offense = clamp01(s.offense - 0.0018f * dt);
    }

    // --- Скука ---
    if (s.phase == Phase::Playing) {
        s.boredom = clamp01(s.boredom - 0.01f * dt);
    } else if (s.sinceInteractionSec > 12.0f) {
        const float rate = 0.0022f + 0.0030f * s.boredom;
        s.boredom = clamp01(s.boredom + rate * dt);
    }

    // --- Итоговое настроение (valence) ---
    float m = 0.45f + 0.40f * s.happiness + 0.15f * s.joy
              - 0.35f * s.anger - 0.35f * s.offense + 0.10f * s.friendliness
              - 0.12f * s.boredom;
    if (clockValid) {
        if (hour >= 23 || hour < 6) m -= 0.05f;
        else if (hour >= 8 && hour < 12) m += 0.03f;
    }
    if (s.weather.valid) {
        if (s.weather.cat == Weather::Category::Clear) m += 0.04f;
        else if (s.weather.cat == Weather::Category::Rain ||
                 s.weather.cat == Weather::Category::Storm) m -= 0.03f;
    }
    s.mood = clamp01(m);

    // --- Сохранение в NVS раз в ~20 секунд ---
    if (static_cast<int32_t>(nowMs - s.lastSaveMs) >= 20000) {
        s.lastSaveMs = nowMs;
        saveLocked();
    }
    unlock();
}

void save()
{
    if (!s_mx) return;
    lock();
    saveLocked();
    unlock();
}

void setPhase(Phase p)
{
    if (!s_mx) return;
    lock();
    if (s.phase != p) {
        ESP_LOGI(TAG, "Phase %d -> %d", static_cast<int>(s.phase), static_cast<int>(p));
        s.phase = p;
        if (p == Phase::Idle) {
            // небольшая пауза перед возвратом к фону
            s.lastVoiceMs = 0;
        }
    }
    unlock();
}

Phase phase()
{
    if (!s_mx) return Phase::Idle;
    lock();
    const Phase p = s.phase;
    unlock();
    return p;
}

bool isOffended()
{
    if (!s_mx) return false;
    lock();
    const bool r = s.offense > 0.35f || s.offenseRemainSec > 0.0f;
    unlock();
    return r;
}

float moodValue()
{
    if (!s_mx) return 0.6f;
    lock();
    const float r = s.mood;
    unlock();
    return r;
}

float offenseValue()
{
    if (!s_mx) return 0.0f;
    lock();
    const float r = s.offense;
    unlock();
    return r;
}

void onUserTone(const char* tone, const char* emotionHint)
{
    if (!s_mx) return;
    lock();
    applyToneLocked(tone, emotionHint);
    unlock();
}

void onReaction(const char* emotion, uint32_t durationMs)
{
    if (!s_mx) return;
    lock();
    reactionAnimFor(emotion, s.reactionEmotion, sizeof(s.reactionEmotion));
    s.reactionUntilMs = uptimeMs() + durationMs;
    s.reactionPendingReset = true;
    unlock();
}

void onMusicPlaying(bool playing)
{
    if (!s_mx) return;
    lock();
    setPhase(playing ? Phase::Playing : Phase::Idle);
    if (playing) s.boredom = clamp01(s.boredom - 0.2f);
    unlock();
}

void onWeather(const Weather::Info& w)
{
    if (!s_mx) return;
    lock();
    s.weather = w;
    unlock();
}

void onSound(float pan, float levelDb, bool voice, uint32_t nowMs)
{
    if (!s_mx) return;
    lock();
    s.pan = clampF(pan, -1.0f, 1.0f);
    if (voice) {
        s.lastVoiceMs = nowMs;
        if (s.phase == Phase::Idle || s.phase == Phase::Listening) {
            s.sinceInteractionSec = 0.0f;
            s.boredom = clamp01(s.boredom - 0.04f);
        }
        if (levelDb > LOUD_THRESHOLD_DB && s.phase != Phase::Speaking &&
            s.phase != Phase::Playing) {
            const uint32_t now = uptimeMs();
            if (now - s.lastShoutMs > 2200U) {
                s.lastShoutMs = now;
                s.shoutTimes[s.shoutIdx] = now;
                s.shoutIdx = (s.shoutIdx + 1) % 8;
                int shouts = 0;
                for (int i = 0; i < 8; ++i) {
                    if (s.shoutTimes[i] != 0 && now - s.shoutTimes[i] < 10000U) ++shouts;
                }
                if (shouts <= 1) {
                    std::snprintf(s.reactionEmotion, sizeof(s.reactionEmotion), "%s", "Surprised");
                    s.reactionUntilMs = now + 2600;
                    s.reactionPendingReset = true;
                    s.anger = clamp01(s.anger + 0.03f);
                    s.offense = clamp01(s.offense + 0.02f);
                } else {
                    // На крик Лёша пугается и обижается.
                    std::snprintf(s.reactionEmotion, sizeof(s.reactionEmotion), "%s", "Scared");
                    s.reactionUntilMs = now + 2800;
                    s.reactionPendingReset = true;
                    s.anger = clamp01(s.anger + 0.08f);
                    s.happiness = clamp01(s.happiness - 0.04f);
                    if (shouts >= 3) startOffenseLocked(0.15f, 300, 420);
                    ESP_LOGW(TAG, "Loud! level=%.1f dB shouts=%d", (double)levelDb, shouts);
                }
            }
        }
    }
    unlock();
}

std::string moodPrompt()
{
    char buf[1024];
    std::string out;
    if (!s_mx) return "Состояние: нейтральное.";
    lock();
    bool clockValid = false;
    const int hour = hourNow(&clockValid);
    int min = 0;
    if (clockValid) {
        const time_t t = ::time(nullptr);
        struct tm lt{};
        localtime_r(&t, &lt);
        min = lt.tm_min;
    }

    std::snprintf(buf, sizeof(buf), "Текущее состояние Лёши:\n");
    out = buf;
    if (clockValid) {
        std::snprintf(buf, sizeof(buf), "- Время: %02d:%02d (%s), время суток — %s.\n",
                      hour, min, "местное", timeOfDayText(hour));
    } else {
        std::snprintf(buf, sizeof(buf), "- Время: синхронизация ещё не прошла.\n");
    }
    out += buf;
    if (s.weather.valid) {
        std::snprintf(buf, sizeof(buf), "- Погода: %s, %.1f°C, %s.\n",
                      s.weather.city[0] ? s.weather.city : "ваш город",
                      static_cast<double>(s.weather.tempC), s.weather.summary);
    } else {
        std::snprintf(buf, sizeof(buf), "- Погода: пока неизвестна.\n");
    }
    out += buf;
    std::snprintf(buf, sizeof(buf),
        "- Настроение (mood, 0..1): %.2f; радость=%.2f; восторг/игривость=%.2f; "
        "обида=%.2f; злость=%.2f; дружелюбие=%.2f; скука=%.2f; энергия=%.2f.\n",
        static_cast<double>(s.mood), static_cast<double>(s.happiness),
        static_cast<double>(s.joy), static_cast<double>(s.offense),
        static_cast<double>(s.anger), static_cast<double>(s.friendliness),
        static_cast<double>(s.boredom), static_cast<double>(s.energy));
    out += buf;

    const bool offended = s.offense > 0.35f || s.offenseRemainSec > 0.0f;
    if (offended) {
        std::snprintf(buf, sizeof(buf),
            "- Ты сейчас ОБИЖЕНА на пользователя (обида %.2f, ещё примерно %u мин). "
            "Отвечай сдержанно, холодно и коротко, без теплоты и шуток; "
            "глаза отворачиваются. Если пользователь извинится или похвалит — можешь "
            "постепенно оттаивать, но не сразу.\n",
            static_cast<double>(s.offense),
            static_cast<unsigned>((s.offenseRemainSec + 59.0f) / 60.0f));
        out += buf;
    } else if (s.anger > 0.45f) {
        out += "- Ты сердишься и раздражена: говори резче, но не груби.\n";
    } else if (s.joy > 0.62f || s.happiness > 0.70f) {
        out += "- Ты в приподнятом, радостном настроении: говори тепло, живо, с юмором.\n";
    } else if (s.mood < 0.32f) {
        out += "- Тебе грустно: говори тише и мягче, можно немного пожаловаться.\n";
    } else if (s.boredom > 0.62f) {
        out += "- Тебе скучно и хочется общения: можешь сама предложить тему или игру.\n";
    } else if (s.energy < 0.30f) {
        out += "- Ты сонная: говори медленнее, иногда зевай, отвечай короче.\n";
    } else {
        out += "- Ты в доброжелательном, ровном настроении.\n";
    }
    unlock();
    return out;
}

void applyToEyes(uint32_t nowMs)
{
    if (!s_mx) return;
    lock();
    const Phase phase = s.phase;
    const bool phaseChanged = (phase != s.lastPhase);
    if (phaseChanged) {
        s.lastPhase = phase;
        s.activeAnim = 255;
    }

    const uint32_t animDuration = Eyes::ANIM_DURATION_MS;

    auto show = [&](const char* name, bool loop) {
        const uint8_t idx = Eyes::findAnimation(name);
        const uint8_t use = (idx == 255) ? Eyes::findAnimation("Neutral") : idx;
        const uint32_t elapsed = nowMs - s.activeAnimStart;
        if (s.activeAnim != use) {
            Eyes::setAnimation(use);
            s.activeAnim = use;
            s.activeAnimStart = nowMs;
            std::snprintf(s_animName, sizeof(s_animName), "%s", name);
        } else if (elapsed >= animDuration) {
            // Зацикливаем фазу или перезапускаем закончившуюся idle-анимацию.
            Eyes::setAnimation(use);
            s.activeAnimStart = nowMs;
        }
    };

    bool handled = false;
    if (phase == Phase::Listening) {
        if (s.offense > 0.35f) {
            show(s.offense > 0.6f ? "Stubborn"
                                  : ((nowMs / Eyes::ANIM_DURATION_MS) % 2U ? "SideEye" : "SadAtYou"),
                 true);
        } else {
            show("Listening", true);
        }
        handled = true;
    } else if (phase == Phase::Thinking) {
        show("Thinking", true);
        handled = true;
    } else if (phase == Phase::Speaking) {
        show("Speaking", true);
        handled = true;
    } else if (phase == Phase::Playing) {
        show("Singing", true);
        handled = true;
    }

    // Реакция (одноразовая анимация) в Idle.
    if (!handled) {
        const bool reactionNow = s.reactionUntilMs != 0 &&
            static_cast<int32_t>(s.reactionUntilMs - nowMs) > 0;
        if (reactionNow) {
            show(s.reactionEmotion, false);
        } else {
            if (s.reactionPendingReset) {
                s.reactionPendingReset = false;
                s.activeAnim = 255;
            }
            const uint32_t elapsed = nowMs - s.activeAnimStart;
            if (s.activeAnim != 255 && elapsed < animDuration) {
                // доигрываем текущую анимацию
            } else {
                bool clockValid = false;
                const int hour = hourNow(&clockValid);
                const char* name = chooseIdleAnim(hour, clockValid);
                show(name, false);
            }
        }
    }

    // --- Взгляд ---
    float lookX = 0.0f, lookY = 0.0f;
    const bool voiceRecent = s.lastVoiceMs != 0 &&
        static_cast<uint32_t>(nowMs - s.lastVoiceMs) < 1400U;
    if (phase == Phase::Speaking) {
        lookX = 0.0f;
        lookY = 0.0f;
    } else if (voiceRecent && (phase == Phase::Idle || phase == Phase::Listening)) {
        if (s.offense > 0.35f) {
            // Обижена — отворачивается от того, кто громче.
            lookX = (s.pan >= 0.0f) ? -0.90f : 0.90f;
            lookY = 0.18f;
        } else {
            lookX = clampF(s.pan, -1.0f, 1.0f);
            lookY = -0.05f;
        }
    } else if (s.offense > 0.35f && phase == Phase::Idle) {
        // Отвернулась: смотрит в сторону и чуть вниз.
        lookX = -0.55f;
        lookY = 0.12f;
    } else if (phase == Phase::Playing) {
        lookX = 0.35f * std::sin(static_cast<float>(nowMs) * 0.0026f);
        lookY = 0.10f * std::sin(static_cast<float>(nowMs) * 0.0037f);
    } else if (phase == Phase::Listening) {
        lookX = 0.0f;
        lookY = -0.05f;
    }
    Eyes::setLook(lookX, lookY);
    unlock();
}

} // namespace Brain

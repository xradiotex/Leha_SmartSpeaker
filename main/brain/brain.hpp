#pragma once

#include <cstdint>
#include <string>

#include "net/weather.hpp"

// Характер и настроение Лёши: эмоциональные переменные (радость, обида,
// злость, скука, энергия, дружелюбие), их затухание во времени, реакция
// на тон пользователя, громкость, время суток и погоду. Состояние хранится
// в NVS между перезагрузками. Выбор анимации глаз (v2, 80 эмоций) и
// направления взгляда — тоже здесь; Eyes дёргается только из главного цикла.
namespace Brain {

enum class Phase : uint8_t { Idle, Listening, Thinking, Speaking, Playing };

void init();
void tick(uint32_t nowMs);
void save();

void setPhase(Phase p);
Phase phase();

void onUserTone(const char* tone, const char* emotionHint);
void onReaction(const char* emotion, uint32_t durationMs = 3000);
void onMusicPlaying(bool playing);
void onWeather(const Weather::Info& w);
void onSound(float pan, float levelDb, bool voice, uint32_t nowMs);

bool isOffended();
float moodValue();
float offenseValue();

// Текстовое состояние для системного промпта ИИ (время, погода, настроение).
std::string moodPrompt();

// Вызывается из главного цикла (~30 Гц) перед Eyes::tick()/render().
void applyToEyes(uint32_t nowMs);

} // namespace Brain

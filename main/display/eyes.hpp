#pragma once

#include <cstdint>

// Глаза-эмоции на круглом экране (чёрный фон, циановые фигуры).
namespace Eyes {

enum class Emotion {
    Neutral,          // нейтральный
    SquintUp,         // щуриться вверху
    Happy,            // счастливый
    Rejoicing,        // ликование
    SquintDown,       // щуриться внизу
    SadDown,          // грустный, смотрит вниз
    SadAtYou,         // грустный, смотрит на вас
    Worried,          // обеспокоен
    Focused,          // сфокусирован / решителен
    Irritated,        // раздражённый
    Surprised,        // удивлён
    Skeptical,        // скептичный
    Bored,            // скучающий
    Unimpressed,      // не впечатлён
    Sleepy,           // сонные глаза
    Suspicious,       // подозрительный
    LookingSide,      // смотрит искоса
    Angry,            // злой
    Furious,          // взбешённый
    Scared,           // испуган
    Fear,             // страх
    Listening,        // слушаю (для ассистента)
    Speaking,         // говорю (для ассистента)
    Blink             // внутреннее состояние моргания
};

// Длительность одной анимации Cozmo (v2).
static constexpr uint16_t ANIM_DURATION_MS = 3000;

void init();

// Статичная эмоция (v1 API, используется ассистентом).
void setEmotion(Emotion e);
Emotion emotion();

// Анимированные эмоции/реакции Cozmo (v2): 80 состояний по 3 секунды.
void setAnimation(uint8_t index);
uint8_t animation();
uint8_t animationCount();
const char* animationName(uint8_t index);
uint8_t findAnimation(const char* name); // 255, если не найдено

// Направление взгляда: -1..1 по каждой оси (статичный режим).
void setLook(float x, float y);

void blink();

// Анимация (вызывать перед render, ~30 fps).
void tick(uint32_t now_ms);

// Отрисовка в framebuffer (без отправки на экран).
void render();

} // namespace Eyes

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

void init();
void setEmotion(Emotion e);
Emotion emotion();

// Направление взгляда: -1..1 по каждой оси.
void setLook(float x, float y);

void blink();

// Анимация (вызывать перед render, ~30 fps).
void tick(uint32_t now_ms);

// Отрисовка в framebuffer (без отправки на экран).
void render();

} // namespace Eyes

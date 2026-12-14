#pragma once

#include <cstdint>

// Глаза в стиле Cozmo на круглом экране.
namespace Eyes {

enum class Emotion {
    Neutral, Happy, Sad, Angry, Surprised, Sleepy, Love,
    Listening, Speaking, Blink
};

void init();
void setEmotion(Emotion e);
Emotion emotion();

// Направление взгляда: -1..1 по каждой оси.
void setLook(float x, float y);

// Вызвать мигание сейчас.
void blink();

// Анимация: обновить состояние (вызывать перед render, ~30 fps).
void tick(uint32_t now_ms);

// Отрисовать в framebuffer (не отправлять на экран).
void render();

} // namespace Eyes

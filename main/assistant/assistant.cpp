#include "assistant.hpp"
#include "companion/companion.hpp"
#include "display/eyes.hpp"

// Тонкая обёртка для совместимости: вся логика — в модуле Companion.
bool Assistant::start()
{
    Companion::start();
    return true;
}

void Assistant::stop()
{
    Companion::stop();
}

void Assistant::onWakeWord() { Companion::triggerManual(); }

void Assistant::onListening()
{
    Eyes::setEmotion(Eyes::Emotion::Listening);
}

void Assistant::onSpeaking()
{
    Eyes::setEmotion(Eyes::Emotion::Speaking);
}

void Assistant::onIdle()
{
    Eyes::setEmotion(Eyes::Emotion::Neutral);
}

void Assistant::onEmotion(int id)
{
    Eyes::setEmotion(static_cast<Eyes::Emotion>(id));
}

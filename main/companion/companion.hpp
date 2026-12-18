#pragma once

// Оркестратор голосового компаньона: VAD/запись с микрофонов -> Gemini
// (речь + ответ + эмоция/тон/команда) -> TTS -> музыка с hitmoz.com.
namespace Companion {

void start();
void stop();

// Короткое нажатие кнопки: прервать музыку/ответ и начать слушать вручную.
void triggerManual();

bool busy();

} // namespace Companion

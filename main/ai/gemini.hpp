#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// Облачный ИИ: Google Gemini (AI Studio, бесплатный тариф).
//  - chat(): отправляет аудио (WAV 16 кГц моно) в модель Gemini одним
//    запросом (распознавание речи + ответ + эмоция/тон/команда) и возвращает
//    структурированный результат.
//  - speak(): озвучка ответа через Gemini TTS (PCM 24 кГц -> AudioOut).
namespace Gemini {

struct ChatResult {
    bool ok = false;
    std::string reply;    // текст ответа для голоса (на русском)
    std::string emotion;  // neutral|joy|happy|love|playful|proud|surprised|...
    std::string tone;     // praise|insult|playful|neutral
    std::string action;   // none|music
    std::string query;    // поисковый запрос для музыки
};

bool enabled();

bool chat(const uint8_t* wav, size_t wavLen, const std::string& moodPrompt,
          ChatResult& out);

// Возвращает true, если удалось синтезировать и проиграть хотя бы один фрагмент.
bool speak(const std::string& text, const std::string& emotion, const std::string& styleHint);

} // namespace Gemini

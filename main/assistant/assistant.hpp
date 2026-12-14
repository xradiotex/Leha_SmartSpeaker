#pragma once

// Заготовка «голосового ассистента в стиле XiaoZhi».
// Реальная реализация (wake word -> Opus -> WebSocket -> ASR/LLM -> TTS)
// описана в README, фаза 3. Здесь определены точки входа/событий.
class Assistant {
public:
    static bool start();
    static void stop();

    // События, которые вызывает слой протокола/распознавания:
    static void onWakeWord();
    static void onListening();
    static void onSpeaking();
    static void onIdle();
    static void onEmotion(int emotion_id); // см. Eyes::Emotion
};

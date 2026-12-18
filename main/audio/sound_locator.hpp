#pragma once

#include <cstddef>
#include <cstdint>

// Стерео-анализ микрофонов (2x INMP441) и запись голоса в WAV (PSRAM).
// pan() = -1 (левый микрофон громче) .. +1 (правый громче).
class SoundLocator {
public:
    static bool begin(int sample_rate = 16000);

    static float pan();            // -1..1, сглаженный
    static float levelDb();        // текущий уровень, dBFS
    static bool voiceActive();     // есть голос/звук выше порога (с задержкой)
    static uint32_t lastVoiceMs(); // время последней активности

    // Запись моно WAV 16 кГц/16 бит в PSRAM. Останавливается по тишине или maxMs.
    static bool startRecord(uint32_t maxMs = 7000, uint32_t silenceMs = 800);
    static bool recordDone();
    static bool recordHasSpeech();
    static bool recordBusy();
    static const uint8_t* recordWav(size_t* outLen);
    static void releaseRecord();
    static void cancelRecord();
};

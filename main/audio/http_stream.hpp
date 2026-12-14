#pragma once

// Потоковое воспроизведение из интернета.
// Сейчас поддерживает WAV/PCM (16-bit stereo). Для MP3/AAC
// есть точка подключения декодера — см. README, фаза 3 (esp-adf).
class HttpStream {
public:
    static bool start(const char* url);
    static void stop();
    static bool running();
};

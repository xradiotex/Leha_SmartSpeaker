#pragma once

// MP3/AAC-поток через esp-adf (audio_pipeline: http → decoder → i2s).
// Доступен только когда настроен ADF_PATH (см. README, фаза 3).
class AdfStream {
public:
    static bool start(const char* url);
    static void stop();
    static bool running();
};

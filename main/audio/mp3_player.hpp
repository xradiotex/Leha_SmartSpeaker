#pragma once

#include <string>

// Потоковый MP3-плеер: HTTP -> minimp3 -> AudioOut (PCM16 48 кГц стерео).
// Работает в отдельной задаче, умеет останавливаться по stop()/playUrl().
class Mp3Player {
public:
    static void start();
    static bool playUrl(const std::string& url, const std::string& title = "");
    static void stop();
    static bool running();
    static std::string title();
};

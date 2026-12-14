#pragma once

#include <string>

class Wifi {
public:
    static bool connect(const char* ssid, const char* pass, uint32_t timeout_ms = 15000);
    static bool connected();
    static std::string ip();
};

#pragma once

#include <string>

class Wifi {
public:
    static bool connect(const char* ssid, const char* pass, uint32_t timeout_ms = 15000);
    static bool connectStored(uint32_t timeout_ms = 15000); // из NVS (после provisioning)
    static bool connected();
    static std::string ip();
    static void clearStored(); // стереть WiFi-конфиг из NVS (esp_wifi_restore)
};

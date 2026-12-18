#pragma once

#include <cstdint>

// Погода без API-ключа: ip-api.com (геолокация) + open-meteo.com.
namespace Weather {

enum class Category : int {
    Clear = 0, Partly, Cloudy, Fog, Rain, Snow, Storm, Unknown
};

struct Info {
    bool valid = false;
    float tempC = 0.0f;
    int code = -1;
    bool isDay = true;
    Category cat = Category::Unknown;
    char city[48] = "";
    char summary[128] = "";
};

bool refresh(Info& out);

const char* describe(int wmoCode);

} // namespace Weather

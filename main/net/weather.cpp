#include "weather.hpp"
#include "http_util.hpp"
#include "board.h"

#include "cJSON.h"
#include "esp_log.h"

#include <cstdio>
#include <cstring>

static const char* TAG = "weather";

namespace {

Weather::Category categoryFor(int code)
{
    if (code == 0) return Weather::Category::Clear;
    if (code == 1 || code == 2) return Weather::Category::Partly;
    if (code == 3) return Weather::Category::Cloudy;
    if (code == 45 || code == 48) return Weather::Category::Fog;
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) return Weather::Category::Rain;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return Weather::Category::Snow;
    if (code >= 95) return Weather::Category::Storm;
    return Weather::Category::Unknown;
}

bool fetchGeo(float& lat, float& lon, char* city, size_t cityLen)
{
#if GEO_MANUAL
    lat = GEO_LAT;
    lon = GEO_LON;
    std::snprintf(city, cityLen, "%s", GEO_CITY);
    return true;
#else
    HttpUtil::Response r;
    if (!HttpUtil::get("http://ip-api.com/json/?fields=status,lat,lon,city&lang=ru", r,
                       8U * 1024U, 8000) || !r.ok()) {
        lat = GEO_LAT;
        lon = GEO_LON;
        std::snprintf(city, cityLen, "%s", GEO_CITY);
        return GEO_CITY[0] != 0;
    }
    cJSON* root = cJSON_Parse(r.body.c_str());
    if (!root) {
        lat = GEO_LAT;
        lon = GEO_LON;
        std::snprintf(city, cityLen, "%s", GEO_CITY);
        return GEO_CITY[0] != 0;
    }
    bool ok = false;
    cJSON* st = cJSON_GetObjectItem(root, "status");
    cJSON* la = cJSON_GetObjectItem(root, "lat");
    cJSON* lo = cJSON_GetObjectItem(root, "lon");
    cJSON* ci = cJSON_GetObjectItem(root, "city");
    if (st && cJSON_IsString(st) && std::strcmp(st->valuestring, "success") == 0 &&
        la && cJSON_IsNumber(la) && lo && cJSON_IsNumber(lo)) {
        lat = static_cast<float>(la->valuedouble);
        lon = static_cast<float>(lo->valuedouble);
        ok = true;
    } else {
        lat = GEO_LAT;
        lon = GEO_LON;
    }
    if (ci && cJSON_IsString(ci)) {
        std::snprintf(city, cityLen, "%s", ci->valuestring);
    } else {
        std::snprintf(city, cityLen, "%s", GEO_CITY);
    }
    cJSON_Delete(root);
    return ok;
#endif
}

} // namespace

const char* Weather::describe(int code)
{
    if (code == 0) return "ясно";
    if (code == 1) return "почти ясно";
    if (code == 2) return "переменная облачность";
    if (code == 3) return "пасмурно";
    if (code == 45 || code == 48) return "туман";
    if (code >= 51 && code <= 57) return "морось";
    if (code >= 61 && code <= 65) return "дождь";
    if (code == 66 || code == 67) return "ледяной дождь";
    if (code >= 71 && code <= 77) return "снег";
    if (code >= 80 && code <= 82) return "ливень";
    if (code == 85 || code == 86) return "снегопад";
    if (code >= 95) return "гроза";
    return "неизвестно";
}

bool Weather::refresh(Info& out)
{
    float lat = GEO_LAT, lon = GEO_LON;
    char city[48] = "";
    std::snprintf(city, sizeof(city), "%s", GEO_CITY);
    fetchGeo(lat, lon, city, sizeof(city));

    char url[256];
    std::snprintf(url, sizeof(url),
        "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
        "&current=temperature_2m,weather_code,is_day&timezone=auto",
        static_cast<double>(lat), static_cast<double>(lon));

    HttpUtil::Response r;
    if (!HttpUtil::get(url, r, 32U * 1024U, 12000) || !r.ok()) {
        ESP_LOGW(TAG, "open-meteo failed");
        return false;
    }
    cJSON* root = cJSON_Parse(r.body.c_str());
    if (!root) {
        ESP_LOGW(TAG, "weather JSON parse failed");
        return false;
    }
    cJSON* cur = cJSON_GetObjectItem(root, "current");
    cJSON* t = cur ? cJSON_GetObjectItem(cur, "temperature_2m") : nullptr;
    cJSON* c = cur ? cJSON_GetObjectItem(cur, "weather_code") : nullptr;
    cJSON* d = cur ? cJSON_GetObjectItem(cur, "is_day") : nullptr;
    if (!cur || !cJSON_IsNumber(t) || !cJSON_IsNumber(c)) {
        cJSON_Delete(root);
        return false;
    }
    out.tempC = static_cast<float>(t->valuedouble);
    out.code = c->valueint;
    out.isDay = d ? (d->valueint != 0) : true;
    out.cat = categoryFor(out.code);
    std::snprintf(out.city, sizeof(out.city), "%s", city);
    std::snprintf(out.summary, sizeof(out.summary), "%s", describe(out.code));
    out.valid = true;
    cJSON_Delete(root);
    ESP_LOGI(TAG, "Weather: %s, %.1f C, %s (code %d)", out.city,
             static_cast<double>(out.tempC), out.summary, out.code);
    return true;
}

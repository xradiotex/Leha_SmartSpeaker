#include "wifi.hpp"

#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_log.h"
#include "nvs.h"
#include <cstdio>
#include <cstring>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

static const char* TAG = "wifi";

namespace {
EventGroupHandle_t s_events = nullptr;
constexpr EventBits_t BIT_CONNECTED = BIT0;
volatile bool s_connected = false;
bool s_initialized = false;
bool s_started = false;

void eventHandler(void*, esp_event_base_t base, int32_t id, void* data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_connected = false;
        if (s_events) xEventGroupClearBits(s_events, BIT_CONNECTED);
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        auto* ev = static_cast<ip_event_got_ip_t*>(data);
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&ev->ip_info.ip));
        s_connected = true;
        if (s_events) xEventGroupSetBits(s_events, BIT_CONNECTED);
    }
}

bool ensureInit()
{
    if (s_initialized) return true;
    if (!s_events) s_events = xEventGroupCreate();
    if (!s_events) {
        ESP_LOGE(TAG, "event group alloc failed");
        return false;
    }

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "netif init: %s", esp_err_to_name(err));
        return false;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "event loop: %s", esp_err_to_name(err));
        return false;
    }
    if (!esp_netif_create_default_wifi_sta()) {
        ESP_LOGE(TAG, "default STA netif failed");
        return false;
    }

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "wifi init: %s", esp_err_to_name(err));
        return false;
    }
    err = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                              &eventHandler, nullptr, nullptr);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "wifi event handler: %s", esp_err_to_name(err));
        return false;
    }
    err = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                              &eventHandler, nullptr, nullptr);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "ip event handler: %s", esp_err_to_name(err));
        return false;
    }
    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set mode: %s", esp_err_to_name(err));
        return false;
    }
    s_initialized = true;
    return true;
}

bool waitConnected(uint32_t timeout_ms)
{
    if (!s_events) return false;
    EventBits_t bits = xEventGroupWaitBits(s_events, BIT_CONNECTED, pdFALSE, pdFALSE,
                                           pdMS_TO_TICKS(timeout_ms));
    if (bits & BIT_CONNECTED) return true;
    ESP_LOGE(TAG, "WiFi connect timeout");
    return false;
}

bool startConnect(uint32_t timeout_ms)
{
    if (s_events) xEventGroupClearBits(s_events, BIT_CONNECTED);
    s_connected = false;
    if (!s_started) {
        const esp_err_t err = esp_wifi_start();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_wifi_start: %s", esp_err_to_name(err));
            return false;
        }
        s_started = true;
        // STA_START event calls esp_wifi_connect() asynchronously.
    } else {
        esp_wifi_disconnect();
        const esp_err_t err = esp_wifi_connect();
        if (err != ESP_OK && err != ESP_ERR_WIFI_CONN) {
            ESP_LOGW(TAG, "esp_wifi_connect: %s", esp_err_to_name(err));
        }
    }
    return waitConnected(timeout_ms);
}

bool applyAndConnect(wifi_config_t& wifi_cfg, uint32_t timeout_ms)
{
    // esp_wifi_set_config нельзя вызывать во время активного подключения.
    if (s_started) esp_wifi_disconnect();
    const esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set config: %s", esp_err_to_name(err));
        return false;
    }
    return startConnect(timeout_ms);
}
} // namespace

bool Wifi::connect(const char* ssid, const char* pass, uint32_t timeout_ms)
{
    if (!ssid || !ssid[0] || !ensureInit()) return false;
    wifi_config_t wifi_cfg = {};
    std::snprintf(reinterpret_cast<char*>(wifi_cfg.sta.ssid), sizeof(wifi_cfg.sta.ssid), "%s", ssid);
    std::snprintf(reinterpret_cast<char*>(wifi_cfg.sta.password), sizeof(wifi_cfg.sta.password),
                  "%s", pass ? pass : "");
    wifi_cfg.sta.threshold.authmode = (pass && pass[0]) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    wifi_cfg.sta.pmf_cfg.capable = true;
    wifi_cfg.sta.pmf_cfg.required = false;
    ESP_LOGI(TAG, "Connecting to SSID: %s", ssid);
    return applyAndConnect(wifi_cfg, timeout_ms);
}

bool Wifi::connectStored(uint32_t timeout_ms)
{
    if (!ensureInit()) return false;
    // Драйвер подхватывает сохранённый в NVS конфиг при старте WiFi.
    if (!s_started) {
        if (s_events) xEventGroupClearBits(s_events, BIT_CONNECTED);
        s_connected = false;
        const esp_err_t err = esp_wifi_start();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_wifi_start: %s", esp_err_to_name(err));
            return false;
        }
        s_started = true;
        // STA_START event calls esp_wifi_connect() asynchronously.
    }
    wifi_config_t wifi_cfg = {};
    bool haveStored = esp_wifi_get_config(WIFI_IF_STA, &wifi_cfg) == ESP_OK &&
                      wifi_cfg.sta.ssid[0] != 0;
    if (!haveStored) {
        // Если драйвер ещё не отдал конфиг из NVS — читаем стандартный
        // неймспейс WiFi-драйвера (sta.ssid/sta.pswd) напрямую.
        nvs_handle_t h;
        if (nvs_open("nvs.net80211", NVS_READONLY, &h) == ESP_OK) {
            std::memset(&wifi_cfg, 0, sizeof(wifi_cfg));
            size_t ssidLen = sizeof(wifi_cfg.sta.ssid);
            size_t passLen = sizeof(wifi_cfg.sta.password);
            const esp_err_t eSsid = nvs_get_blob(h, "sta.ssid", wifi_cfg.sta.ssid, &ssidLen);
            const esp_err_t ePass = nvs_get_blob(h, "sta.pswd", wifi_cfg.sta.password, &passLen);
            nvs_close(h);
            if (eSsid == ESP_OK && wifi_cfg.sta.ssid[0] != 0) {
                if (ePass != ESP_OK) wifi_cfg.sta.password[0] = 0;
                wifi_cfg.sta.threshold.authmode = wifi_cfg.sta.password[0]
                    ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
                wifi_cfg.sta.pmf_cfg.capable = true;
                wifi_cfg.sta.pmf_cfg.required = false;
                haveStored = true;
                ESP_LOGI(TAG, "Connecting to stored SSID: %.32s",
                         reinterpret_cast<const char*>(wifi_cfg.sta.ssid));
                return applyAndConnect(wifi_cfg, timeout_ms);
            }
        }
    }
    if (!haveStored) {
        ESP_LOGW(TAG, "No stored WiFi credentials");
        return false;
    }
    ESP_LOGI(TAG, "Connecting to stored SSID: %.32s",
             reinterpret_cast<const char*>(wifi_cfg.sta.ssid));
    return waitConnected(timeout_ms);
}

bool Wifi::connected() { return s_connected; }

void Wifi::clearStored()
{
    if (!ensureInit()) return;
    if (s_started) {
        esp_wifi_stop();
        s_started = false;
    }
    s_connected = false;
    if (s_events) xEventGroupClearBits(s_events, BIT_CONNECTED);
    const esp_err_t err = esp_wifi_restore();
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Stored WiFi settings erased");
    } else {
        ESP_LOGW(TAG, "esp_wifi_restore: %s", esp_err_to_name(err));
    }
}

std::string Wifi::ip()
{
    if (!s_connected) return "0.0.0.0";
    esp_netif_ip_info_t info;
    esp_netif_t* netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!netif || esp_netif_get_ip_info(netif, &info) != ESP_OK) return "0.0.0.0";
    char buf[16];
    std::snprintf(buf, sizeof(buf), IPSTR, IP2STR(&info.ip));
    return buf;
}

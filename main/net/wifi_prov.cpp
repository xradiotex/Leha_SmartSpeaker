#include "wifi_prov.hpp"
#include "board.h"

#include "esp_log.h"
#include "esp_err.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_system.h"

#include "wifi_provisioning/manager.h"
#include "wifi_provisioning/scheme_softap.h"

static const char* TAG = "wifi_prov";

namespace {
constexpr const char* NVS_NS = "leha";
constexpr const char* NVS_KEY = "prov_done";
volatile bool s_active = false;

void eventHandler(void*, wifi_prov_cb_event_t event, void*)
{
    switch (event) {
        case WIFI_PROV_INIT:
            ESP_LOGI(TAG, "Provisioning initialized");
            break;
        case WIFI_PROV_START:
            s_active = true;
            ESP_LOGI(TAG, "SoftAP: %s  PoP: %s", PROV_AP_NAME, PROV_POP);
            break;
        case WIFI_PROV_CRED_RECV:
            ESP_LOGI(TAG, "Credentials received");
            break;
        case WIFI_PROV_CRED_FAIL:
            ESP_LOGE(TAG, "Credentials failed — restart provisioning");
            break;
        case WIFI_PROV_CRED_SUCCESS: {
            nvs_handle_t h;
            if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
                nvs_set_u8(h, NVS_KEY, 1);
                nvs_commit(h);
                nvs_close(h);
            }
            ESP_LOGI(TAG, "Credentials saved");
            break;
        }
        case WIFI_PROV_END:
            s_active = false;
            ESP_LOGI(TAG, "Provisioning finished — rebooting");
            esp_restart();
            break;
        default:
            break;
    }
}
} // namespace

bool WifiProv::isConfigured()
{
    nvs_handle_t h;
    uint8_t done = 0;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return false;
    nvs_get_u8(h, NVS_KEY, &done);
    nvs_close(h);
    return done != 0;
}

void WifiProv::start()
{
    if (s_active) return;

    // Менеджер provisioning ожидает готовый netif и event loop.
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_sta();

    wifi_prov_mgr_config_t config = {};
    config.scheme = wifi_prov_scheme_softap;
    config.scheme_event_handler = WIFI_PROV_EVENT_HANDLER_NONE;
    config.app_event_handler = eventHandler;

    esp_err_t err = wifi_prov_mgr_init(config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "wifi_prov_mgr_init: %s", esp_err_to_name(err));
        return;
    }

    err = wifi_prov_mgr_start_provisioning(WIFI_PROV_SECURITY_1,
                                          PROV_POP,
                                          PROV_AP_NAME,
                                          PROV_AP_PASS);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "start provisioning: %s", esp_err_to_name(err));
        wifi_prov_mgr_deinit();
    }
}

bool WifiProv::active() { return s_active; }

void WifiProv::resetAndReboot()
{
    ESP_LOGW(TAG, "Resetting WiFi settings");
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_key(h, NVS_KEY);
        nvs_commit(h);
        nvs_close(h);
    }
    // Удаляем сохранённые учётные данные WiFi (namespace esp_wifi).
    if (nvs_open("wifi", NVS_READWRITE, &h) == ESP_OK) {
        nvs_erase_all(h);
        nvs_commit(h);
        nvs_close(h);
    }
    esp_restart();
}

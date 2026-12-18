#include "http_util.hpp"

#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <cstring>

static const char* TAG = "http";

namespace {

bool doRequest(esp_http_client_method_t method, const std::string& url,
               const char* body, size_t bodyLen, HttpUtil::Response& out,
               size_t maxBytes, uint32_t timeoutMs, const char* googApiKey = nullptr)
{
    out.status = 0;
    out.body.clear();

    esp_http_client_config_t cfg = {};
    cfg.url = url.c_str();
    cfg.method = method;
    cfg.timeout_ms = static_cast<int>(timeoutMs);
    cfg.buffer_size = 8192;
    cfg.buffer_size_tx = 4096;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.max_redirection_count = 5;

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        ESP_LOGE(TAG, "client init failed");
        return false;
    }
    esp_http_client_set_header(client, "User-Agent",
        "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
        "(KHTML, like Gecko) Chrome/124.0 Safari/537.36");
    esp_http_client_set_header(client, "Accept-Language", "ru-RU,ru;q=0.9,en;q=0.5");
    if (googApiKey && googApiKey[0]) {
        // Ключ в заголовке, а не в URL: не попадает в логи и историю.
        esp_http_client_set_header(client, "x-goog-api-key", googApiKey);
    }
    if (method == HTTP_METHOD_POST) {
        esp_http_client_set_header(client, "Content-Type", "application/json");
        esp_http_client_set_header(client, "Accept", "application/json");
    }

    esp_err_t err = esp_http_client_open(client, body ? static_cast<int>(bodyLen) : 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "open failed: %s (%s)", esp_err_to_name(err), url.c_str());
        esp_http_client_cleanup(client);
        return false;
    }

    if (body && bodyLen) {
        size_t sent = 0;
        while (sent < bodyLen) {
            const size_t chunk = (bodyLen - sent) > 4096 ? 4096 : (bodyLen - sent);
            const int w = esp_http_client_write(client, body + sent, chunk);
            if (w <= 0) {
                ESP_LOGE(TAG, "write failed at %u/%u", static_cast<unsigned>(sent),
                         static_cast<unsigned>(bodyLen));
                esp_http_client_close(client);
                esp_http_client_cleanup(client);
                return false;
            }
            sent += static_cast<size_t>(w);
        }
    }

    const int contentLen = esp_http_client_fetch_headers(client);
    out.status = esp_http_client_get_status_code(client);
    (void)contentLen;

    if (out.status >= 200 && out.status < 300) {
        out.body.reserve(16384);
    }
    char buf[4096];
    while (true) {
        const int r = esp_http_client_read(client, buf, sizeof(buf));
        if (r < 0) break;
        if (r == 0) break;
        if (out.body.size() + static_cast<size_t>(r) > maxBytes) {
            ESP_LOGW(TAG, "response exceeds %u bytes, truncated", static_cast<unsigned>(maxBytes));
            break;
        }
        out.body.append(buf, static_cast<size_t>(r));
    }

    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    if (out.status < 200 || out.status >= 300) {
        ESP_LOGW(TAG, "HTTP %d for %s", out.status, url.c_str());
        return false;
    }
    return true;
}

} // namespace

bool HttpUtil::get(const std::string& url, Response& out, size_t maxBytes, uint32_t timeoutMs)
{
    return doRequest(HTTP_METHOD_GET, url, nullptr, 0, out, maxBytes, timeoutMs);
}

bool HttpUtil::postJson(const std::string& url, const char* body, size_t bodyLen,
                        Response& out, size_t maxBytes, uint32_t timeoutMs,
                        const char* googApiKey)
{
    return doRequest(HTTP_METHOD_POST, url, body, bodyLen, out, maxBytes, timeoutMs,
                     googApiKey);
}

std::string HttpUtil::urlEncode(const char* s)
{
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    if (!s) return out;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(s); *p; ++p) {
        const unsigned char c = *p;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0x0F]);
        }
    }
    return out;
}

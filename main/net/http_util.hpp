#pragma once

#include <cstddef>
#include <string>

// Небольшая обёртка над esp_http_client: HTTPS с системным бандлом
// сертификатов, GET/POST, ответ целиком в std::string (буфер в PSRAM).
namespace HttpUtil {

struct Response {
    int status = 0;
    std::string body;
    bool ok() const { return status >= 200 && status < 300; }
};

bool get(const std::string& url, Response& out,
         size_t maxBytes = 512U * 1024U, uint32_t timeoutMs = 15000);

bool postJson(const std::string& url, const char* body, size_t bodyLen,
              Response& out, size_t maxBytes = 1600U * 1024U,
              uint32_t timeoutMs = 45000, const char* googApiKey = nullptr);

std::string urlEncode(const char* s);

} // namespace HttpUtil

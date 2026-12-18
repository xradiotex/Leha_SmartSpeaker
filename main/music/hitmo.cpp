#include "hitmo.hpp"
#include "net/http_util.hpp"

#include "esp_log.h"

#include <cstring>

static const char* TAG = "hitmo";

namespace {

std::string trimCollapse(const std::string& in)
{
    std::string out;
    bool space = false;
    for (unsigned char c : in) {
        if (c == '\r' || c == '\n' || c == '\t' || c == ' ') {
            space = true;
            continue;
        }
        if (space && !out.empty()) out.push_back(' ');
        space = false;
        out.push_back(static_cast<char>(c));
    }
    return out;
}

// Достаём заголовок трека: ищем назад от позиции ссылки блок class="track__title".
std::string extractTitle(const std::string& html, size_t linkPos)
{
    const size_t start = linkPos > 1200 ? linkPos - 1200 : 0;
    const std::string region = html.substr(start, linkPos - start);
    const size_t tpos = region.rfind("track__title");
    if (tpos == std::string::npos) return "";
    const size_t gt = region.find('>', tpos);
    if (gt == std::string::npos) return "";
    const size_t close = region.find("</div>", gt);
    if (close == std::string::npos || close <= gt + 1) return "";
    std::string title = trimCollapse(region.substr(gt + 1, close - gt - 1));
    if (title.size() > 96) title.resize(96);
    return title;
}

} // namespace

bool Hitmo::search(const std::string& query, std::string& mp3Url, std::string& title)
{
    mp3Url.clear();
    title.clear();
    if (query.empty()) return false;

    const std::string url = "https://eu.hitmoz.com/search?q=" + HttpUtil::urlEncode(query.c_str());
    HttpUtil::Response r;
    if (!HttpUtil::get(url, r, 1200U * 1024U, 15000) || !r.ok()) {
        ESP_LOGW(TAG, "search request failed for '%s'", query.c_str());
        return false;
    }

    const std::string& html = r.body;
    const std::string needle = "/get/music/";
    size_t pos = 0;
    while (true) {
        pos = html.find(needle, pos);
        if (pos == std::string::npos) break;
        // Проверяем, что это именно ссылка на mp3 (в кавычках до .mp3).
        const size_t q = html.find_first_of("\"'", pos);
        if (q != std::string::npos) {
            const size_t endq = html.find(html[q], q + 1);
            if (endq != std::string::npos) {
                std::string path = html.substr(pos, endq - pos);
                const size_t mp3 = path.find(".mp3");
                if (mp3 != std::string::npos && mp3 + 4 <= path.size()) {
                    path = path.substr(0, mp3 + 4);
                    if (path.find(' ') == std::string::npos) {
                        mp3Url = "https://eu.hitmoz.com" + path;
                        title = extractTitle(html, pos);
                        ESP_LOGI(TAG, "Found: '%s' -> %s", title.c_str(), mp3Url.c_str());
                        return true;
                    }
                }
            }
        }
        pos += needle.size();
    }
    ESP_LOGW(TAG, "No mp3 link for '%s'", query.c_str());
    return false;
}

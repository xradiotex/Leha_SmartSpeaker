#pragma once

#include <string>

// Поиск трека на eu.hitmoz.com: разбираем HTML выдачи и достаём прямую
// ссылку на MP3 (/get/music/...mp3).
namespace Hitmo {

bool search(const std::string& query, std::string& mp3Url, std::string& title);

} // namespace Hitmo

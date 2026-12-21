#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace WordHelper {

std::string trim(const std::string& value);
std::string toLowerAscii(const std::string& value);
std::string normalizeWord(const std::string& word);

// 时间统一按 UTC 处理；ISO 8601 形式 YYYY-MM-DDTHH:MM:SSZ。
std::string formatUtc(std::chrono::system_clock::time_point tp);
std::string nowUtcIso();
std::string todayUtc();
bool parseUtc(const std::string& text, std::chrono::system_clock::time_point* out);
bool isDue(const std::string& dueAt, const std::string& nowUtc);
std::string addSeconds(const std::string& iso, double seconds);

std::string sha256Hex(const std::string& input);
std::string urlEncode(const std::string& value);

bool fileExists(const std::string& path);
bool ensureParentDir(const std::string& path);
bool writeFile(const std::string& path, const std::string& content, std::string* error);
bool readFile(const std::string& path, std::string* content, std::string* error);

std::string joinPath(const std::string& dir, const std::string& name);

}  // namespace WordHelper

#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/database/cache_db.h"
#include "core/database/user_db.h"
#include "core/model.h"
#include "core/platform.h"

namespace WordHelper {

// 业务入口：桌面适配层与 Android JNI 层都只调用这里，不在端侧写 SQL 或解析 HTML。
class WordService {
public:
    explicit WordService(const PlatformContext& context);
    ~WordService();

    WordService(const WordService&) = delete;
    WordService& operator=(const WordService&) = delete;

    bool isReady() const { return initError_.empty(); }
    const std::string& initializationError() const { return initError_; }

    // 查询/手动刷新共用同一判断：同一 UTC 日同一单词最多发送一次请求。
    void lookup(const std::string& word, bool manualRefresh,
                std::function<void(std::optional<WordEntry>, std::string error)> callback);

    std::string getNote(const std::string& word, std::string* error) const;
    void saveNote(const std::string& word, const std::string& note, std::string* error);
    // 只读本地缓存与音标文件，不触发网络、不写缓存。
    std::vector<WordSummary> reviewList(std::string* error) const;
    void submitReview(const std::string& word, ReviewGrade grade, std::string* error);

    std::string renderHtml(const WordEntry& entry) const;

private:
    std::optional<WordEntry> loadEntry(const std::string& word, std::string* error) const;
    void cacheAudioAsync(const std::string& word, const std::vector<Phonetic>& phonetics) const;

    const PlatformContext& context_;
    CacheDb cacheDb_;
    UserDb userDb_;
    std::string initError_;
};

}  // namespace WordHelper

#pragma once

#include <string>
#include <vector>

#include "core/database/db.h"

namespace WordHelper {

struct WordRecord {
    std::string phonetic;     // 音标 JSON
    std::string definitions;  // 释义 JSON（仅复习出题）
    std::string wordContent;  // 页面内容块 HTML
    std::string tick;
};

struct CachedWordRow {
    std::string word;
    std::string definitions;
    std::string phonetic;
    std::string tick;
};

// cache.db：可重建的词条缓存与请求日期记录。
class CacheDb {
public:
    bool open(const std::string& path, std::string* error);
    bool isOpen() const { return db_.isOpen(); }

    // 返回是否存在请求记录；day 输出已记录的 UTC 日期。
    bool requestDay(const std::string& word, std::string* day, std::string* error);
    bool recordRequest(const std::string& word, const std::string& day,
                       const std::string& requestedAt, std::string* error);

    // 返回是否存在词条；不存在不是错误。
    bool getWord(const std::string& word, WordRecord* record, std::string* error) const;
    bool upsertWord(const std::string& word, const std::string& phonetic,
                    const std::string& definitions, const std::string& wordContent,
                    const std::string& tick, std::string* error);
    bool listWords(std::vector<CachedWordRow>* rows, std::string* error) const;

private:
    Db db_;
};

}  // namespace WordHelper

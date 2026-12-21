#pragma once

#include <string>

#include "core/database/db.h"

namespace WordHelper {

struct WordRecord {
    std::string form;         // 单词形态 JSON 数组
    std::string synonym;      // 同义词 HTML 片段
    std::string antonym;      // 反义词 HTML 片段
    std::string collocation;  // 搭配 HTML 片段
    std::string definitions;  // JSON 数组
    std::string examples;     // HTML 片段
    std::string tick;
};

// cache.db：可重建的释义/例句缓存与请求日期记录，schema 版本 4。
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
    bool upsertWord(const std::string& word, const std::string& form,
                    const std::string& synonym, const std::string& antonym,
                    const std::string& collocation, const std::string& definitions,
                    const std::string& examples, const std::string& tick,
                    std::string* error);

private:
    Db db_;
};

}  // namespace WordHelper

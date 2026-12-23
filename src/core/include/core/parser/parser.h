#pragma once

#include <string>
#include <vector>

#include "core/model.h"

namespace WordHelper {

struct ParsedPage {
    bool valid = false;
    std::string error;
    std::string word;
    std::vector<Phonetic> phonetics;
    std::string phoneticJson;    // 存入 cache.db.words.phonetic
    std::string definitionsJson; // 存入 cache.db.words.definitions（仅复习出题）
    std::string wordContent;     // 存入 cache.db.words.word_content（重写后的内容块）
};

// 从必应词典 HTML 中提取单词、音标、复习释义 JSON 与页面内容块。
ParsedPage parseBingDictHtml(const std::string& html);

}  // namespace WordHelper

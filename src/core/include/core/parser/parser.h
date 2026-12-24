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

// 从已重写的内容块中提取样例区分页所需的 offset 列表（升序去重，不含 0）。
std::vector<int> extractSentenceOffsets(const std::string& content);

// 重写必应 /dict/service 返回的例句分页片段，与内容块使用同一套清洗与链接重写规则。
std::string rewriteSentenceFragment(const std::string& fragment);

// 把已重写的例句分页片段追加进内容块的 #sentenceSeg 内（默认隐藏，由交互脚本按页切换）。
std::string mergeSentencePages(const std::string& content,
                               const std::vector<std::pair<int, std::string>>& pages);

}  // namespace WordHelper

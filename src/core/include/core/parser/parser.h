#pragma once

#include <string>
#include <vector>

#include "core/model.h"

namespace WordHelper {

struct ParsedPage {
    bool valid = false;
    std::string word;
    std::vector<Phonetic> phonetics;
    std::vector<WordForm> forms;
    std::vector<Definition> definitions;
    std::string synonym;
    std::string antonym;
    std::string collocation;
    std::string examples;
    std::string error;
};

// 必应词典 dict/search 初始 HTML → 结构化数据。解析规则集中在此文件实现，
// 不访问网络、不写数据库。隐藏标签页（E-C / E-E / Web Definition）同样解析。
ParsedPage parseBingDictHtml(const std::string& html);

}  // namespace WordHelper

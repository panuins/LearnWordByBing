#pragma once

#include <string>
#include <vector>

namespace WordHelper {

// 字符串统一使用 UTF-8；时间统一使用 ISO 8601 UTC。
enum class LogLevel { Debug, Info, Warning, Error };

struct Phonetic {
    std::string name;      // "US" / "UK"
    std::string phonetic;  // 音标文本，不含方括号
    std::string file;      // 必应 data-mp3link 参数，音频缓存与在线回退均据此生成
};

struct Definition {
    std::string name;        // 释义分类，如 "Advanced E-C"
    std::string definition;  // 经过白名单过滤的 HTML 片段
};

struct WordForm {
    std::string name;  // 形态名，如 "Plural Form:"
    std::string word;  // 对应形态，如 "jades"
};

struct WordEntry {
    std::string word;
    std::vector<Phonetic> phoneticSymbols;
    std::vector<WordForm> forms;
    std::vector<Definition> definitions;
    std::string synonym;      // 同义词，经过白名单过滤的 HTML 片段
    std::string antonym;      // 反义词，经过白名单过滤的 HTML 片段
    std::string collocation;  // 搭配（Coll.），经过白名单过滤的 HTML 片段
    std::string examples;     // 经过白名单过滤的 HTML 片段
    std::string tick;      // 最后更新日期（ISO 8601 UTC）
};

struct WordSummary {
    std::string word;
    std::string note;
    std::string dueAt;
    int stage = 0;
    // 复习只读本地缓存，不触发网络；html 由 core/render 生成后交给 Web 视图直接显示。
    std::string html;
    bool cached = false;
};

enum class ReviewGrade { Again = 0, Hard = 1, Good = 2, Easy = 3 };

struct ReviewState {
    std::string dueAt;
    double intervalDays = 0.0;
    int stage = 0;
    int repetition = 0;
    double stability = 1.0;  // 保持率公式中的记忆强度 S（天）
};

}  // namespace WordHelper

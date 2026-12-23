#pragma once

#include <string>
#include <vector>

namespace WordHelper {

// 字符串统一使用 UTF-8；时间统一使用 ISO 8601 UTC。
enum class LogLevel { Debug, Info, Warning, Error };

struct Phonetic {
    std::string name;      // "US" / "UK"
    std::string text;      // 页面显示文本，如 "US [dʒeɪd]"
    std::string file;      // 本地缓存文件名，如 "jade_US.mp3"
    std::string url;       // 原始发音地址（相对/绝对），本地缺失时回退
};

struct WordEntry {
    std::string word;
    std::string phoneticJson;   // cache.db.words.phonetic
    std::string definitionsJson; // cache.db.words.definitions（仅复习出题）
    std::string wordContent;    // cache.db.words.word_content（页面内容块 HTML）
    std::string tick;           // 最后更新日期（ISO 8601 UTC）
    std::vector<Phonetic> phonetics;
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

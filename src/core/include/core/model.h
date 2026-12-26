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

// 仅由测试判定：错误/未通过=Again，全部正确=Good（不提供手动评级）
enum class ReviewGrade { Again = 0, Good = 2 };

struct ReviewState {
    std::string dueAt;
    double intervalDays = 0.0;
    int stage = 0;
    int repetition = 0;
    double stability = 1.0;  // 保持率公式中的记忆强度 S（天）
};

struct WordListItem {          // 复习页"全部已查单词"列表
    std::string word;
    std::string note;
    bool inRecitePlan = false; // review_plan 中是否存在该单词
    bool hasCache = false;     // cache.db 中是否仍有可展示缓存
};

enum class QuizType {
    WordToMeaning = 1,         // (1) 给出单词，选择释义
    AudioToWordAndMeaning = 2, // (2) 给出发音，默写单词 + 选择释义（全对才正确）
    MeaningToWordTyping = 3,   // (3) 给出第一组释义，默写单词
    MeaningToWordChoice = 4    // (4) 给出第一组释义，选择单词
};

enum class QuizLanguage { Chinese = 0, English = 1 };

struct QuizSettings {          // 存于 userdata.db.settings
    std::vector<QuizType> enabledTypes = {QuizType::WordToMeaning, QuizType::AudioToWordAndMeaning,
                                          QuizType::MeaningToWordTyping, QuizType::MeaningToWordChoice};
    QuizLanguage language = QuizLanguage::Chinese;
    int optionCount = 4;       // 选择题选项总数（含正确项），范围 2~6
};

enum class ReviewStrategy { Steps = 0, Retention = 1 };  // 用户可在设置页手动切换

struct AppSettings {           // 存于 userdata.db.settings
    QuizSettings quiz;
    ReviewStrategy reviewStrategy = ReviewStrategy::Steps;
};

struct QuizOption {
    std::string text;          // 释义文本或单词
    bool correct = false;
};

struct QuizQuestion {
    QuizType type = QuizType::WordToMeaning;
    QuizLanguage language = QuizLanguage::Chinese;
    std::string word;          // 考试单词（AudioToWordAndMeaning 不直接展示）
    std::string prompt;        // 题干：单词 / 第一组释义
    std::string audioFile;     // 本地缓存音标音频绝对路径（仅题型 2）
    bool requireSpelling = false;
    bool requireMeaningChoice = false;
    std::vector<QuizOption> options;  // 题型 1/2 的释义选项，或题型 4 的单词选项
};

struct QuizAnswer {
    std::string spelling;      // 默写输入（题型 2/3）
    int optionIndex = -1;      // 选择项下标（题型 1/2/4），-1 表示未选
};

struct QuizResult {
    bool correct = false;      // 题型 2 要求拼写与释义选择全部正确
    bool spellingCorrect = false;
    bool meaningCorrect = false;
    std::string correctSpelling;
    std::string correctMeaning;
    ReviewGrade grade = ReviewGrade::Again;  // 全部正确→Good，存在错误→Again
};

}  // namespace WordHelper


#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "core/database/cache_db.h"
#include "core/database/user_db.h"
#include "core/model.h"
#include "core/platform.h"

namespace WordHelper {

struct LookupResult {
    std::optional<WordEntry> entry;
    bool inRecitePlan = false;
    std::string error;
};

struct CachedWordDetail {
    std::optional<WordEntry> entry;
    std::string note;
    bool inRecitePlan = false;
};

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
    void lookupWithPlan(const std::string& word, bool manualRefresh,
                        std::function<void(LookupResult)> callback);

    std::string getNote(const std::string& word, std::string* error) const;
    void saveNote(const std::string& word, const std::string& note, std::string* error);
    // 只读本地缓存与音标文件，不触发网络。
    std::vector<WordListItem> cachedWordList(std::string* error) const;
    CachedWordDetail cachedWord(const std::string& word, std::string* error) const;
    void setRecitePlan(const std::string& word, bool inPlan, std::string* error);
    std::vector<WordSummary> reviewList(std::string* error) const;
    void submitReview(const std::string& word, ReviewGrade grade, std::string* error);

    QuizSettings getQuizSettings(std::string* error) const;
    void saveQuizSettings(const QuizSettings& settings, std::string* error);
    ReviewStrategy getReviewStrategy(std::string* error) const;
    void switchReviewStrategy(ReviewStrategy target, std::string* error);
    // 背单词测试：开启新一轮测试；先答首轮题目，全部结束后再对答错单词重测一次。
    void startQuizSession(std::string* error);
    bool quizSessionFinished() const;
    // 从背诵计划中选题；缺少题干/释义/音频时自动跳过。返回 nullopt 且 quizSessionFinished() 为真表示测试完成。
    std::optional<QuizQuestion> nextQuizQuestion(std::string* error);
    QuizResult submitQuizAnswer(const QuizQuestion& question, const QuizAnswer& answer,
                                std::string* error);
    std::string renderHtml(const WordEntry& entry) const;

private:
    struct QuizSessionState {
        bool active = false;
        bool finished = false;
        std::vector<QuizQuestion> initialQuestions;
        size_t initialIndex = 0;
        std::vector<std::string> retestQueue;
        size_t retestIndex = 0;
        std::unordered_set<std::string> failedWords;
        std::unordered_set<std::string> retestQueued;
        std::unordered_set<std::string> gradedWords;
        bool currentIsRetest = false;
        std::optional<QuizQuestion> currentQuestion;
    };

    std::optional<WordEntry> loadEntry(const std::string& word, std::string* error) const;
    void cacheAudioAsync(const std::string& word, const std::vector<Phonetic>& phonetics) const;
    std::optional<QuizQuestion> generateQuizQuestion(const std::string& word,
                                                     const QuizSettings& settings,
                                                     const std::vector<CachedWordRow>& allWords,
                                                     unsigned seed) const;
    void finishQuizSession(std::string* error);

    const PlatformContext& context_;
    CacheDb cacheDb_;
    UserDb userDb_;
    std::string initError_;
    QuizSessionState quizSession_;
};

}  // namespace WordHelper

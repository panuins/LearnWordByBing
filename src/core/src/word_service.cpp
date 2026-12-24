#include "core/word_service.h"

#include <nlohmann/json.hpp>

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

#include "core/parser/parser.h"
#include "core/render/render.h"
#include "core/scheduler/review_scheduler.h"
#include "core/util.h"

namespace WordHelper {
namespace {
using json = nlohmann::json;

std::string bingSearchUrl(const std::string& word) {
    return "https://www.bing.com/dict/search?q=" + urlEncode(word);
}

// 必应样例区分页接口（返回 10 条 .se_li 片段，序号每次从 1 重新编号）。
std::string bingSentenceUrl(const std::string& word, int offset) {
    return "https://cn.bing.com/dict/service?q=" + urlEncode(word) +
           "&offset=" + std::to_string(offset) + "&dtype=sen";
}

std::vector<std::pair<std::string, std::string>> requestHeaders() {
    return {{"User-Agent",
             "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
             "(KHTML, like Gecko) Chrome/126.0 Safari/537.36"},
            {"Accept-Language", "en-US,en;q=0.9"}};
}

std::vector<Phonetic> phoneticsFromJson(const std::string& text) {
    std::vector<Phonetic> out;
    try {
        const json j = json::parse(text.empty() ? "{}" : text);
        for (const char* name : {"US", "UK"}) {
            if (!j.contains(name) || !j[name].is_object()) continue;
            const auto& item = j[name];
            Phonetic p;
            p.name = name;
            p.text = item.value("text", "");
            p.file = item.value("file", std::string(name) + ".mp3");
            p.url = item.value("url", "");
            if (!p.text.empty() || !p.url.empty()) out.push_back(std::move(p));
        }
    } catch (const json::exception&) {
        // 损坏缓存不阻塞其它字段展示
    }
    return out;
}

}  // namespace

WordService::WordService(const PlatformContext& context) : context_(context) {
    ensureParentDir(context.cacheDbPath());
    ensureParentDir(context.userDataDbPath());
    ensureParentDir(context.phoneticsDir());
    ensureParentDir(context.audioCacheDir());

    std::string error;
    if (!cacheDb_.open(context.cacheDbPath(), &error)) {
        initError_ = "打开 cache.db 失败：" + error;
        return;
    }
    if (!userDb_.open(context.userDataDbPath(), &error)) {
        initError_ = "打开 userdata.db 失败：" + error;
    }
}

WordService::~WordService() = default;

void WordService::lookup(
    const std::string& rawWord, bool manualRefresh,
    std::function<void(std::optional<WordEntry>, std::string error)> callback) {
    if (!callback) return;
    if (!isReady()) {
        callback(std::nullopt, initializationError());
        return;
    }
    const std::string word = normalizeWord(rawWord);
    if (word.empty()) {
        callback(std::nullopt, "请输入单词");
        return;
    }
    (void)manualRefresh;

    std::string error;
    std::string recordedDay;
    const bool hasRecord = cacheDb_.requestDay(word, &recordedDay, &error);
    if (!error.empty()) {
        callback(std::nullopt, "读取请求记录失败：" + error);
        return;
    }
    const std::string today = todayUtc();
    if (hasRecord && recordedDay == today) {
        std::string loadError;
        auto entry = loadEntry(word, &loadError);
        if (entry.has_value()) callback(std::move(entry), "");
        else callback(std::nullopt, "今日已查询过该词，本地无缓存");
        return;
    }

    const std::string requestedAt = nowUtcIso();
    if (!cacheDb_.recordRequest(word, today, requestedAt, &error)) {
        callback(std::nullopt, "记录请求日期失败：" + error);
        return;
    }

    auto useLocalCache = [this, word, callback](const std::string& message) {
        std::string loadError;
        auto entry = loadEntry(word, &loadError);
        if (entry.has_value()) callback(std::move(entry), message + "，使用本地缓存");
        else callback(std::nullopt, message + (loadError.empty() ? "" : "；" + loadError));
    };

    context_.httpClient().get(
        bingSearchUrl(word), requestHeaders(),
        [this, word, requestedAt, callback, useLocalCache](HttpResult result) {
            if (!result.error.empty() || result.statusCode < 200 || result.statusCode >= 300) {
                useLocalCache("请求失败：" +
                              (result.error.empty() ? "HTTP " + std::to_string(result.statusCode)
                                                    : result.error));
                return;
            }
            ParsedPage page = parseBingDictHtml(result.body);
            if (!page.valid) {
                useLocalCache("解析失败：" + page.error);
                return;
            }

            std::function<void(const std::vector<std::pair<int, std::string>>&)> finishLookup =
                [this, word, requestedAt, page, callback, useLocalCache](
                    const std::vector<std::pair<int, std::string>>& sentencePages) mutable {
                if (!sentencePages.empty()) {
                    page.wordContent = mergeSentencePages(page.wordContent, sentencePages);
                }
                std::string saveError;
                if (!cacheDb_.upsertWord(word, page.phoneticJson, page.definitionsJson,
                                         page.wordContent, requestedAt, &saveError)) {
                    callback(std::nullopt, "写入缓存失败：" + saveError);
                    return;
                }

                cacheAudioAsync(word, page.phonetics);
                auto entry = loadEntry(word, &saveError);
                if (!entry.has_value()) {
                    callback(std::nullopt, "读取缓存失败：" + saveError);
                    return;
                }
                callback(std::move(entry), "");
            };

            // 必应主页面只带第一页 10 条例句；按分页链接抓取其余页并写入同一份缓存，
            // 这样桌面/Android 的 Web 视图无需发起额外网络请求即可换页，复习时也可离线换页。
            const std::vector<int> offsets = extractSentenceOffsets(page.wordContent);
            if (offsets.empty()) {
                finishLookup({});
                return;
            }

            struct SentenceFetchState {
                std::mutex mutex;
                size_t remaining = 0;
                std::vector<std::pair<int, std::string>> fragments;
            };
            auto state = std::make_shared<SentenceFetchState>();
            state->remaining = offsets.size();
            for (int offset : offsets) {
                context_.httpClient().get(
                    bingSentenceUrl(word, offset), requestHeaders(),
                    [this, offset, state, finishLookup](HttpResult pageResult) {
                        std::string fragment;
                        if (pageResult.error.empty() && pageResult.statusCode >= 200 &&
                            pageResult.statusCode < 300) {
                            fragment = rewriteSentenceFragment(pageResult.body);
                        } else {
                            context_.log(
                                LogLevel::Warning,
                                "例句分页抓取失败 offset=" + std::to_string(offset) + "：" +
                                    (pageResult.error.empty()
                                         ? "HTTP " + std::to_string(pageResult.statusCode)
                                         : pageResult.error));
                        }
                        bool done = false;
                        std::vector<std::pair<int, std::string>> fragments;
                        {
                            std::lock_guard<std::mutex> lock(state->mutex);
                            if (!fragment.empty()) {
                                state->fragments.emplace_back(offset, std::move(fragment));
                            }
                            done = (--state->remaining == 0);
                            if (done) fragments = state->fragments;
                        }
                        if (done) finishLookup(fragments);
                    });
            }
        });
}

std::optional<WordEntry> WordService::loadEntry(const std::string& word,
                                                std::string* error) const {
    WordRecord record;
    if (!cacheDb_.getWord(word, &record, error)) {
        return std::nullopt;
    }
    WordEntry entry;
    entry.word = word;
    entry.phoneticJson = record.phonetic;
    entry.definitionsJson = record.definitions;
    entry.wordContent = record.wordContent;
    entry.tick = record.tick;
    entry.phonetics = phoneticsFromJson(record.phonetic);
    return entry;
}

void WordService::cacheAudioAsync(const std::string& word,
                                  const std::vector<Phonetic>& phonetics) const {
    for (const Phonetic& item : phonetics) {
        if (item.url.empty() || item.name.empty()) continue;
        const std::string localPath = joinPath(context_.audioCacheDir(), word + "_" + item.name + ".mp3");
        if (fileExists(localPath)) continue;
        ensureParentDir(localPath);
        context_.httpClient().download(
            context_.audioUrl(item.url), localPath,
            [this](bool ok, std::string error) {
                if (!ok) context_.log(LogLevel::Warning, "音标音频缓存失败：" + error);
            });
    }
}

std::string WordService::getNote(const std::string& rawWord, std::string* error) const {
    if (!isReady()) {
        if (error) *error = initializationError();
        return {};
    }
    NoteRecord note;
    if (!userDb_.getNote(normalizeWord(rawWord), &note, error)) return {};
    return note.note;
}

void WordService::saveNote(const std::string& rawWord, const std::string& note,
                           std::string* error) {
    if (!isReady()) {
        if (error) *error = initializationError();
        return;
    }
    userDb_.saveNote(normalizeWord(rawWord), note, nowUtcIso(), error);
}

std::vector<WordSummary> WordService::reviewList(std::string* error) const {
    std::vector<WordSummary> result;
    if (!isReady()) {
        if (error) *error = initializationError();
        return result;
    }
    std::vector<ReviewPlanRow> rows;
    if (!userDb_.dueWords(nowUtcIso(), &rows, error)) return result;
    for (const ReviewPlanRow& row : rows) {
        WordSummary summary;
        summary.word = row.word;
        summary.dueAt = row.dueAt;
        summary.stage = row.stage;
        NoteRecord note;
        std::string noteError;
        if (userDb_.getNote(row.word, &note, &noteError)) summary.note = note.note;
        std::string entryError;
        auto entry = loadEntry(row.word, &entryError);
        if (entry.has_value()) {
            summary.cached = true;
            summary.html = WordHelper::renderHtml(*entry, context_);
        }
        result.push_back(summary);
    }
    return result;
}

void WordService::submitReview(const std::string& rawWord, ReviewGrade grade,
                               std::string* error) {
    if (!isReady()) {
        if (error) *error = initializationError();
        return;
    }
    const std::string word = normalizeWord(rawWord);
    const std::string now = nowUtcIso();
    ReviewPlanRow plan;
    std::string planError;
    if (!userDb_.getPlan(word, &plan, &planError) && !planError.empty()) {
        if (error) *error = planError;
        return;
    }
    ReviewState state;
    state.dueAt = plan.dueAt.empty() ? now : plan.dueAt;
    state.intervalDays = plan.intervalDays;
    state.stage = plan.stage;
    state.repetition = plan.repetition;
    state.stability = plan.stability > 0.0 ? plan.stability : 1.0;

    const ReviewState next = ReviewScheduler::next(state, grade, now);
    plan.word = word;
    plan.dueAt = next.dueAt;
    plan.intervalDays = next.intervalDays;
    plan.stage = next.stage;
    plan.repetition = next.repetition;
    plan.stability = next.stability;
    plan.updatedAt = now;

    if (!userDb_.upsertPlan(plan, error)) return;
    userDb_.insertReviewRecord(word, now, grade, error);
}

std::string WordService::renderHtml(const WordEntry& entry) const {
    return WordHelper::renderHtml(entry, context_);
}

}  // namespace WordHelper

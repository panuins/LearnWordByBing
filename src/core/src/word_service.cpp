#include "core/word_service.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <functional>
#include <sstream>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_set>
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

std::string strategyToString(ReviewStrategy strategy) {
    return strategy == ReviewStrategy::Retention ? "Retention" : "Steps";
}

ReviewStrategy strategyFromString(const std::string& value) {
    return toLowerAscii(trim(value)) == "retention" ? ReviewStrategy::Retention
                                                    : ReviewStrategy::Steps;
}

std::string languageToString(QuizLanguage language) {
    return language == QuizLanguage::English ? "English" : "Chinese";
}

QuizLanguage languageFromString(const std::string& value) {
    return toLowerAscii(trim(value)) == "english" ? QuizLanguage::English : QuizLanguage::Chinese;
}

std::string quizTypesToString(const std::vector<QuizType>& types) {
    std::string out;
    for (QuizType t : types) {
        if (!out.empty()) out += ",";
        out += std::to_string(static_cast<int>(t));
    }
    return out.empty() ? "1,2,3,4" : out;
}

std::vector<QuizType> quizTypesFromString(const std::string& value) {
    std::vector<QuizType> out;
    std::unordered_set<int> seen;
    size_t start = 0;
    while (start <= value.size()) {
        const size_t comma = value.find(',', start);
        const std::string token = trim(value.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
        if (!token.empty()) {
            try {
                const int n = std::stoi(token);
                if (n >= 1 && n <= 4 && seen.insert(n).second) out.push_back(static_cast<QuizType>(n));
            } catch (const std::exception&) {
            }
        }
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    if (out.empty()) out = {QuizType::WordToMeaning, QuizType::AudioToWordAndMeaning, QuizType::MeaningToWordTyping, QuizType::MeaningToWordChoice};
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
    lookupWithPlan(rawWord, manualRefresh, [callback = std::move(callback)](LookupResult result) {
        if (callback) callback(std::move(result.entry), std::move(result.error));
    });
}

void WordService::lookupWithPlan(const std::string& rawWord, bool manualRefresh,
                                 std::function<void(LookupResult)> callback) {
    if (!callback) return;
    if (!isReady()) {
        callback({std::nullopt, false, initializationError()});
        return;
    }
    const std::string word = normalizeWord(rawWord);
    if (word.empty()) {
        callback({std::nullopt, false, "请输入单词"});
        return;
    }
    (void)manualRefresh;

    std::string error;
    std::string recordedDay;
    const bool hasRecord = cacheDb_.requestDay(word, &recordedDay, &error);
    if (!error.empty()) {
        callback({std::nullopt, false, "读取请求记录失败：" + error});
        return;
    }
    auto planState = [this](const std::string& w) {
        ReviewPlanRow plan;
        std::string e;
        return userDb_.getPlan(w, &plan, &e);
    };

    const std::string today = todayUtc();
    if (hasRecord && recordedDay == today) {
        std::string loadError;
        auto entry = loadEntry(word, &loadError);
        if (entry.has_value()) callback({std::move(entry), planState(word), ""});
        else callback({std::nullopt, planState(word), "今日已查询过该词，本地无缓存"});
        return;
    }

    const std::string requestedAt = nowUtcIso();
    if (!cacheDb_.recordRequest(word, today, requestedAt, &error)) {
        callback({std::nullopt, planState(word), "记录请求日期失败：" + error});
        return;
    }

    auto useLocalCache = [this, word, callback, planState](const std::string& message) {
        std::string loadError;
        auto entry = loadEntry(word, &loadError);
        if (entry.has_value()) callback({std::move(entry), planState(word), message + "，使用本地缓存"});
        else callback({std::nullopt, planState(word), message + (loadError.empty() ? "" : "；" + loadError)});
    };

    context_.httpClient().get(
        bingSearchUrl(word), requestHeaders(),
        [this, word, requestedAt, callback, useLocalCache, planState](HttpResult result) {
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
                [this, word, requestedAt, page, callback, useLocalCache, planState](
                    const std::vector<std::pair<int, std::string>>& sentencePages) mutable {
                if (!sentencePages.empty()) {
                    page.wordContent = mergeSentencePages(page.wordContent, sentencePages);
                }
                std::string saveError;
                if (!cacheDb_.upsertWord(word, page.phoneticJson, page.definitionsJson,
                                         page.wordContent, requestedAt, &saveError)) {
                    callback({std::nullopt, planState(word), "写入缓存失败：" + saveError});
                    return;
                }

                cacheAudioAsync(word, page.phonetics);
                auto entry = loadEntry(word, &saveError);
                if (!entry.has_value()) {
                    callback({std::nullopt, planState(word), "读取缓存失败：" + saveError});
                    return;
                }
                callback({std::move(entry), planState(word), ""});
            };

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

std::vector<WordListItem> WordService::cachedWordList(std::string* error) const {
    std::vector<WordListItem> out;
    if (!isReady()) {
        if (error) *error = initializationError();
        return out;
    }
    std::vector<CachedWordRow> words;
    if (!cacheDb_.listWords(&words, error)) return out;
    std::unordered_set<std::string> planned;
    std::vector<ReviewPlanRow> plans;
    if (!userDb_.listPlans(&plans, error)) return {};
    for (const auto& p : plans) planned.insert(p.word);

    out.reserve(words.size());
    for (const auto& w : words) {
        WordListItem item;
        item.word = w.word;
        item.hasCache = true;
        item.inRecitePlan = planned.find(w.word) != planned.end();
        NoteRecord note;
        std::string noteError;
        if (userDb_.getNote(w.word, &note, &noteError)) item.note = note.note;
        out.push_back(std::move(item));
    }
    return out;
}

CachedWordDetail WordService::cachedWord(const std::string& rawWord, std::string* error) const {
    CachedWordDetail detail;
    if (!isReady()) {
        if (error) *error = initializationError();
        return detail;
    }
    const std::string word = normalizeWord(rawWord);
    detail.entry = loadEntry(word, error);
    NoteRecord note;
    std::string noteError;
    if (userDb_.getNote(word, &note, &noteError)) detail.note = note.note;
    ReviewPlanRow plan;
    std::string planError;
    detail.inRecitePlan = userDb_.getPlan(word, &plan, &planError);
    return detail;
}

void WordService::setRecitePlan(const std::string& rawWord, bool inPlan, std::string* error) {
    if (!isReady()) {
        if (error) *error = initializationError();
        return;
    }
    const std::string word = normalizeWord(rawWord);
    if (word.empty()) {
        if (error) *error = "单词为空";
        return;
    }
    if (!inPlan) {
        userDb_.deletePlan(word, error);
        return;
    }
    ReviewPlanRow existing;
    std::string planError;
    if (userDb_.getPlan(word, &existing, &planError)) return; // already in plan
    if (!planError.empty()) {
        if (error) *error = planError;
        return;
    }
    const std::string now = nowUtcIso();
    ReviewPlanRow plan;
    plan.word = word;
    plan.dueAt = now;
    plan.intervalDays = 0.0;
    plan.stage = 0;
    plan.repetition = 0;
    plan.stability = 1.0;
    plan.updatedAt = now;
    userDb_.upsertPlan(plan, error);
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
    const bool hasPlan = userDb_.getPlan(word, &plan, &planError);
    if (!planError.empty()) {
        if (error) *error = planError;
        return;
    }
    if (!hasPlan) {
        if (error) *error = "该单词不在背诵计划中";
        return;
    }
    ReviewState state;
    state.dueAt = plan.dueAt.empty() ? now : plan.dueAt;
    state.intervalDays = plan.intervalDays;
    state.stage = plan.stage;
    state.repetition = plan.repetition;
    state.stability = plan.stability > 0.0 ? plan.stability : 1.0;

    std::string strategyError;
    const ReviewStrategy strategy = getReviewStrategy(&strategyError);
    if (!strategyError.empty()) {
        if (error) *error = strategyError;
        return;
    }
    const ReviewState next = ReviewScheduler::next(strategy, state, grade, now);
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

QuizSettings WordService::getQuizSettings(std::string* error) const {
    QuizSettings settings;
    if (!isReady()) {
        if (error) *error = initializationError();
        return settings;
    }
    std::string value;
    if (userDb_.getSetting("quiz_types", &value, error)) settings.enabledTypes = quizTypesFromString(value);
    if (error && !error->empty()) return settings;
    if (userDb_.getSetting("quiz_language", &value, error)) settings.language = languageFromString(value);
    if (error && !error->empty()) return settings;
    if (userDb_.getSetting("quiz_option_count", &value, error)) {
        try { settings.optionCount = std::clamp(std::stoi(value), 2, 6); } catch (...) { settings.optionCount = 4; }
    }
    return settings;
}

void WordService::saveQuizSettings(const QuizSettings& settings, std::string* error) {
    if (!isReady()) { if (error) *error = initializationError(); return; }
    if (settings.enabledTypes.empty()) { if (error) *error = "至少保留 1 种出题方式"; return; }
    const int optionCount = std::clamp(settings.optionCount, 2, 6);
    if (!userDb_.setSetting("quiz_types", quizTypesToString(settings.enabledTypes), error)) return;
    if (!userDb_.setSetting("quiz_language", languageToString(settings.language), error)) return;
    userDb_.setSetting("quiz_option_count", std::to_string(optionCount), error);
}

ReviewStrategy WordService::getReviewStrategy(std::string* error) const {
    if (!isReady()) { if (error) *error = initializationError(); return ReviewStrategy::Steps; }
    std::string value;
    if (!userDb_.getSetting("review_strategy", &value, error)) {
        if (error && !error->empty()) return ReviewStrategy::Steps;
        return ReviewStrategy::Steps;
    }
    return strategyFromString(value);
}

void WordService::switchReviewStrategy(ReviewStrategy target, std::string* error) {
    if (!isReady()) { if (error) *error = initializationError(); return; }
    std::string currentValue;
    std::string err;
    ReviewStrategy from = ReviewStrategy::Steps;
    if (userDb_.getSetting("review_strategy", &currentValue, &err)) from = strategyFromString(currentValue);
    else if (!err.empty()) { if (error) *error = err; return; }
    if (from == target) {
        userDb_.setSetting("review_strategy", strategyToString(target), error);
        return;
    }

    std::vector<ReviewPlanRow> plans;
    if (!userDb_.listPlans(&plans, &err)) { if (error) *error = err; return; }
    const std::string now = nowUtcIso();
    for (auto& plan : plans) {
        ReviewState state;
        state.dueAt = plan.dueAt;
        state.intervalDays = plan.intervalDays;
        state.stage = plan.stage;
        state.repetition = plan.repetition;
        state.stability = plan.stability > 0.0 ? plan.stability : 1.0;
        const ReviewState converted = ReviewScheduler::convert(from, target, state, now);
        plan.dueAt = converted.dueAt;
        plan.intervalDays = converted.intervalDays;
        plan.stage = converted.stage;
        plan.repetition = converted.repetition;
        plan.stability = converted.stability;
        plan.updatedAt = now;
    }
    if (!userDb_.replacePlansAndSetting(plans, "review_strategy", strategyToString(target), error)) return;
}

namespace {

struct DefItem { std::string pos; std::string ee; std::vector<std::string> ec; };

std::vector<DefItem> parseDefGroup(const json& group) {
    std::vector<DefItem> out;
    if (!group.is_array()) return out;
    for (const auto& item : group) {
        if (!item.is_object()) continue;
        DefItem d;
        d.pos = item.value("pos", "");
        d.ee = item.value("ee", "");
        if (item.contains("ec")) {
            if (item["ec"].is_array()) {
                for (const auto& v : item["ec"]) if (v.is_string()) { const auto s = trim(v.get<std::string>()); if (!s.empty()) d.ec.push_back(s); }
            } else if (item["ec"].is_string()) {
                const auto s = trim(item["ec"].get<std::string>()); if (!s.empty()) d.ec.push_back(s); // 兼容旧缓存
            }
        }
        if (!d.ee.empty() || !d.ec.empty()) out.push_back(std::move(d));
    }
    return out;
}

std::vector<std::pair<std::string, std::vector<DefItem>>> parseDefinitions(const std::string& text) {
    std::vector<std::pair<std::string, std::vector<DefItem>>> groups;
    try {
        const json j = json::parse(text.empty() ? "{}" : text);
        for (const char* key : {"AdvancedEC", "EC", "EE", "WebDefinition"}) {
            if (j.contains(key)) groups.emplace_back(key, parseDefGroup(j[key]));
        }
    } catch (const json::exception&) {
    }
    return groups;
}

std::string firstMeaning(const std::vector<std::pair<std::string, std::vector<DefItem>>>& groups, QuizLanguage lang) {
    static const std::vector<std::string> orderZh = {"AdvancedEC","EC","EE","WebDefinition"};
    static const std::vector<std::string> orderEn = {"AdvancedEC","EC","EE"};
    const auto& order = (lang == QuizLanguage::English) ? orderEn : orderZh;
    for (const auto& key : order) {
        for (const auto& g : groups) {
            if (g.first != key) continue;
            for (const auto& item : g.second) {
                if (lang == QuizLanguage::English) { if (!item.ee.empty()) return item.ee; }
                else { if (!item.ec.empty()) return item.ec.front(); }
            }
        }
    }
    // fallback: any
    for (const auto& g : groups) {
        for (const auto& item : g.second) {
            if (lang == QuizLanguage::English) { if (!item.ee.empty()) return item.ee; }
            else { if (!item.ec.empty()) return item.ec.front(); if (!item.ee.empty()) return item.ee; }
        }
    }
    return {};
}

std::vector<std::string> allMeanings(const std::vector<std::pair<std::string, std::vector<DefItem>>>& groups, QuizLanguage lang) {
    std::vector<std::string> out;
    std::unordered_set<std::string> seen;
    for (const auto& g : groups) {
        if (lang == QuizLanguage::English && g.first == "WebDefinition") continue;
        for (const auto& item : g.second) {
            if (lang == QuizLanguage::English) {
                if (!item.ee.empty() && seen.insert(item.ee).second) out.push_back(item.ee);
            } else {
                for (const auto& ec : item.ec) if (seen.insert(ec).second) out.push_back(ec);
                if (item.ec.empty() && !item.ee.empty() && seen.insert(item.ee).second) out.push_back(item.ee);
            }
        }
    }
    return out;
}

bool containsMeaning(const std::vector<std::string>& meanings, const std::string& value) {
    for (const auto& m : meanings) if (m == value) return true;
    return false;
}

} // namespace

namespace {

std::vector<WordHelper::QuizType> shuffledTypes(const std::vector<WordHelper::QuizType>& types,
                                                unsigned seed) {
    auto out = types;
    for (size_t i = out.size(); i > 1; --i) {
        size_t j = (seed / 7 + i * 101u) % i;
        std::swap(out[i - 1], out[j]);
    }
    return out;
}

const char* quizTypeName(WordHelper::QuizType type) {
    switch (type) {
        case WordHelper::QuizType::WordToMeaning: return "WordToMeaning(看单词选释义)";
        case WordHelper::QuizType::AudioToWordAndMeaning: return "AudioToWordAndMeaning(听发音拼写+选释义)";
        case WordHelper::QuizType::MeaningToWordTyping: return "MeaningToWordTyping(看释义拼写单词)";
        case WordHelper::QuizType::MeaningToWordChoice: return "MeaningToWordChoice(看释义选单词)";
    }
    return "Unknown";
}

const char* quizLanguageName(WordHelper::QuizLanguage lang) {
    return lang == WordHelper::QuizLanguage::English ? "English" : "Chinese";
}

// 通过 core 的日志抽象输出（桌面端映射到 qInfo/qDebug，Android 映射到 Logcat，测试平台可输出到 stdout）。
void debugLogQuiz(const WordHelper::PlatformContext& context, const std::string& line) {
    context.log(WordHelper::LogLevel::Info,
                (!line.empty() && line.back() == '\n') ? line : line + "\n");
}

void debugPrintQuizQuestion(const WordHelper::PlatformContext& context,
                            const WordHelper::QuizQuestion& q, size_t index, size_t total, bool retest) {
    std::ostringstream oss;
    oss << "[Quiz] " << (retest ? "重测" : "首轮") << "题目 " << (index + 1) << "/" << total
        << " | type=" << quizTypeName(q.type)
        << " | lang=" << quizLanguageName(q.language)
        << " | word=" << q.word << "\n";
    oss << "  prompt: " << q.prompt << "\n";
    oss << "  requireSpelling=" << (q.requireSpelling ? "yes" : "no")
        << " requireMeaningChoice=" << (q.requireMeaningChoice ? "yes" : "no") << "\n";
    if (!q.audioFile.empty()) oss << "  audioFile: " << q.audioFile << "\n";
    if (!q.options.empty()) {
        oss << "  options:\n";
        for (size_t i = 0; i < q.options.size(); ++i) {
            oss << "    [" << i << "] " << (q.options[i].correct ? "*" : " ")
                << " " << q.options[i].text << "\n";
        }
    }
    debugLogQuiz(context, oss.str());
}

}  // namespace

std::optional<QuizQuestion> WordService::generateQuizQuestion(
    const std::string& word, const QuizSettings& settings,
    const std::vector<CachedWordRow>& allWords, unsigned seed) const {
    const CachedWordRow* target = nullptr;
    for (const auto& w : allWords) {
        if (w.word == word) { target = &w; break; }
    }
    if (!target) return std::nullopt;

    const auto groups = parseDefinitions(target->definitions);
    const std::string meaning = firstMeaning(groups, settings.language);
    const auto meaningsAll = allMeanings(groups, settings.language);
    auto phonetics = phoneticsFromJson(target->phonetic);
    // 题型 2 仅使用本地缓存的音标音频：背单词流程不发网络请求
    std::string localAudioPath;
    for (const auto& ph : phonetics) {
        if (ph.name.empty()) continue;
        const std::string lp = joinPath(context_.audioCacheDir(), word + "_" + ph.name + ".mp3");
        if (fileExists(lp)) { localAudioPath = lp; break; }
    }

    for (QuizType type : shuffledTypes(settings.enabledTypes, seed)) {
        if (meaning.empty() && type != QuizType::WordToMeaning) continue;
        if (type == QuizType::AudioToWordAndMeaning && localAudioPath.empty()) continue;

        QuizQuestion q;
        q.type = type;
        q.language = settings.language;
        q.word = word;
        q.prompt = (type == QuizType::WordToMeaning) ? word : meaning;
        q.audioFile = (type == QuizType::AudioToWordAndMeaning) ? localAudioPath : "";
        q.requireSpelling = (type == QuizType::AudioToWordAndMeaning || type == QuizType::MeaningToWordTyping);
        q.requireMeaningChoice = (type == QuizType::WordToMeaning ||
                                  type == QuizType::AudioToWordAndMeaning ||
                                  type == QuizType::MeaningToWordChoice);

        if (type == QuizType::WordToMeaning || type == QuizType::AudioToWordAndMeaning) {
            QuizOption correct; correct.text = meaning; correct.correct = true; q.options.push_back(correct);
            std::vector<std::string> pool;
            for (const auto& w : allWords) {
                if (w.word == word) continue;
                const auto g2 = parseDefinitions(w.definitions);
                for (const auto& m : allMeanings(g2, settings.language)) {
                    if (!m.empty() && !containsMeaning(meaningsAll, m)) pool.push_back(m);
                }
            }
            std::vector<std::string> uniq; std::unordered_set<std::string> seen;
            for (auto& m : pool) if (seen.insert(m).second) uniq.push_back(std::move(m));
            for (size_t i=uniq.size(); i>1; --i) { size_t j = (seed + i*97u) % i; std::swap(uniq[i-1], uniq[j]); }
            for (const auto& m : uniq) {
                if ((int)q.options.size() >= settings.optionCount) break;
                QuizOption o; o.text = m; o.correct = false; q.options.push_back(o);
            }
            if ((int)q.options.size() < 2) continue;
            for (size_t i=q.options.size(); i>1; --i) { size_t j = (seed + i*131u) % i; std::swap(q.options[i-1], q.options[j]); }
        } else if (type == QuizType::MeaningToWordChoice) {
            q.prompt = meaning;
            QuizOption correct; correct.text = word; correct.correct = true; q.options.push_back(correct);
            std::vector<std::string> pool;
            for (const auto& w : allWords) { if (w.word != word) pool.push_back(w.word); }
            for (size_t i=pool.size(); i>1; --i) { size_t j = (seed + i*17u) % i; std::swap(pool[i-1], pool[j]); }
            for (const auto& w : pool) {
                if ((int)q.options.size() >= settings.optionCount) break;
                QuizOption o; o.text = w; o.correct = false; q.options.push_back(o);
            }
            if ((int)q.options.size() < 2) continue;
            for (size_t i=q.options.size(); i>1; --i) { size_t j = (seed + i*33u) % i; std::swap(q.options[i-1], q.options[j]); }
        } else {
            // type 3: spelling only
            q.prompt = meaning;
        }
        return q;
    }
    return std::nullopt;
}

void WordService::startQuizSession(std::string* error) {
    quizSession_ = QuizSessionState{};
    if (!isReady()) { if (error) *error = initializationError(); return; }
    std::string settingsError;
    const QuizSettings settings = getQuizSettings(&settingsError);
    if (!settingsError.empty()) { if (error) *error = settingsError; return; }
    if (settings.enabledTypes.empty()) { if (error) *error = "未配置出题方式"; return; }

    std::vector<ReviewPlanRow> plans;
    if (!userDb_.listPlans(&plans, error)) return;
    if (plans.empty()) {
        quizSession_.finished = true;
        if (error) *error = "背诵计划为空，请先在查词/复习页加入单词";
        return;
    }
    const std::string now = nowUtcIso();
    std::vector<ReviewPlanRow> duePlans;
    for (const auto& p : plans) {
        if (!p.dueAt.empty() && p.dueAt <= now) duePlans.push_back(p);
    }
    if (duePlans.empty()) {
        // 今日无到期单词，视为今天的复习已完成
        quizSession_.finished = true;
        if (error) error->clear();
        return;
    }
    std::stable_sort(duePlans.begin(), duePlans.end(), [](const ReviewPlanRow& a, const ReviewPlanRow& b) {
        if (a.dueAt != b.dueAt) return a.dueAt < b.dueAt;
        return a.updatedAt > b.updatedAt;
    });

    std::vector<CachedWordRow> allWords;
    std::string wordsError;
    if (!cacheDb_.listWords(&allWords, &wordsError)) {
        if (error) *error = wordsError;
        return;
    }
    debugLogQuiz(context_, "[Quiz] ===== 开始生成今天的复习试题 =====");
    debugLogQuiz(context_, "[Quiz] 到期单词数: " + std::to_string(duePlans.size()));
    const unsigned baseSeed = static_cast<unsigned>(std::hash<std::string>{}(nowUtcIso()));
    size_t skipped = 0;
    for (size_t i = 0; i < duePlans.size(); ++i) {
        const std::string& word = duePlans[i].word;
        const unsigned seed = baseSeed + static_cast<unsigned>(i * 131u);
        auto q = generateQuizQuestion(word, settings, allWords, seed);
        if (!q.has_value()) {
            ++skipped;
            debugLogQuiz(context_, "[Quiz] 跳过（无法生成题目）: " + word);
            continue;
        }
        debugPrintQuizQuestion(context_, *q, quizSession_.initialQuestions.size(), duePlans.size() - skipped, false);
        quizSession_.initialQuestions.push_back(*q);
    }
    debugLogQuiz(context_, "[Quiz] 生成完成: 题目数=" +
                 std::to_string(quizSession_.initialQuestions.size()) +
                 " 跳过=" + std::to_string(skipped));
    debugLogQuiz(context_, "[Quiz] ================================");

    if (quizSession_.initialQuestions.empty()) {
        quizSession_.finished = true;
        if (error) *error = "没有可生成的题目（缺少释义/音频或词库不足）";
        return;
    }
    quizSession_.active = true;
}

bool WordService::quizSessionFinished() const {
    return quizSession_.finished;
}

void WordService::finishQuizSession(std::string* error) {
    quizSession_.active = false;
    quizSession_.finished = true;
    quizSession_.currentQuestion.reset();
    if (error) error->clear();
}

std::optional<QuizQuestion> WordService::nextQuizQuestion(std::string* error) {
    if (!isReady()) { if (error) *error = initializationError(); return std::nullopt; }
    if (!quizSession_.active) {
        if (quizSession_.finished) {
            // 已完成测试，不自动开始新一轮；由 UI 显式重启。
            if (error) error->clear();
            return std::nullopt;
        }
        startQuizSession(error);
        if (error && !error->empty()) {
            quizSession_.finished = true;
            return std::nullopt;
        }
        if (!quizSession_.active) {
            quizSession_.finished = true;
            return std::nullopt;
        }
    }
    if (quizSession_.currentQuestion.has_value()) return quizSession_.currentQuestion;

    // 首轮题目已在 startQuizSession() 生成并输出，这里按序取出
    if (quizSession_.initialIndex < quizSession_.initialQuestions.size()) {
        quizSession_.currentIsRetest = false;
        quizSession_.currentQuestion = quizSession_.initialQuestions[quizSession_.initialIndex++];
        if (error) error->clear();
        return quizSession_.currentQuestion;
    }

    // 首轮结束后重测答错单词（每词仅重测一次）；重测题在此时生成并输出
    if (quizSession_.retestIndex < quizSession_.retestQueue.size()) {
        std::string settingsError;
        const QuizSettings settings = getQuizSettings(&settingsError);
        if (!settingsError.empty()) {
            quizSession_.active = false;
            quizSession_.finished = true;
            if (error) *error = settingsError;
            return std::nullopt;
        }
        std::vector<CachedWordRow> allWords;
        if (!cacheDb_.listWords(&allWords, error)) {
            quizSession_.active = false;
            quizSession_.finished = true;
            return std::nullopt;
        }
        const unsigned baseSeed = static_cast<unsigned>(std::hash<std::string>{}(nowUtcIso()));
        while (quizSession_.retestIndex < quizSession_.retestQueue.size()) {
            const std::string word = quizSession_.retestQueue[quizSession_.retestIndex++];
            const unsigned seed = baseSeed + static_cast<unsigned>(quizSession_.retestIndex * 257u + 99991u);
            auto q = generateQuizQuestion(word, settings, allWords, seed);
            if (!q.has_value()) {
                // 重测题若因条件不足被跳过，仍按未通过提交一次复习结果
                if (quizSession_.gradedWords.insert(word).second) {
                    std::string gradeError;
                    submitReview(word, ReviewGrade::Again, &gradeError);
                    if (!gradeError.empty() && error) *error = gradeError;
                }
                debugLogQuiz(context_, "[Quiz] 重测跳过（无法生成题目）: " + word);
                continue;
            }
            debugLogQuiz(context_, "[Quiz] ===== 生成重测题 =====");
            debugPrintQuizQuestion(context_, *q, quizSession_.retestIndex - 1,
                                   quizSession_.retestQueue.size(), true);
            debugLogQuiz(context_, "[Quiz] ======================");
            quizSession_.currentIsRetest = true;
            quizSession_.currentQuestion = *q;
            if (error) error->clear();
            return *q;
        }
    }

    finishQuizSession(error);
    return std::nullopt;
}

QuizResult WordService::submitQuizAnswer(const QuizQuestion& question, const QuizAnswer& answer,
                                         std::string* error) {
    QuizResult result;
    result.correctSpelling = question.word;
    result.correctMeaning = question.prompt;
    for (const auto& o : question.options) if (o.correct) { result.correctMeaning = o.text; break; }
    if (question.type == QuizType::MeaningToWordTyping || question.type == QuizType::MeaningToWordChoice) {
        result.correctMeaning = question.prompt;
    }

    const std::string typed = normalizeWord(answer.spelling);
    const std::string expected = normalizeWord(question.word);
    result.spellingCorrect = !question.requireSpelling || (!typed.empty() && typed == expected);
    result.meaningCorrect = true;
    if (question.requireMeaningChoice) {
        result.meaningCorrect = false;
        if (answer.optionIndex >= 0 && answer.optionIndex < static_cast<int>(question.options.size())) {
            result.meaningCorrect = question.options[static_cast<size_t>(answer.optionIndex)].correct;
        }
    }
    result.correct = result.spellingCorrect && result.meaningCorrect;
    result.grade = result.correct ? ReviewGrade::Good : ReviewGrade::Again;

    const std::string word = normalizeWord(question.word);
    std::string reviewError;
    if (quizSession_.active) {
        const bool isRetest = quizSession_.currentIsRetest;
        if (!result.correct) {
            quizSession_.failedWords.insert(word);
            // 首轮答错：加入重测队列，测试完成后重测一次
            if (!isRetest && quizSession_.retestQueued.insert(word).second) {
                quizSession_.retestQueue.push_back(word);
            }
        }
        const bool gradeNow = isRetest || result.correct;
        if (gradeNow && quizSession_.gradedWords.insert(word).second) {
            // 存在任一错误最终判为 Again（未通过），首次即全部正确判为 Good
            const ReviewGrade finalGrade =
                (isRetest || quizSession_.failedWords.count(word)) ? ReviewGrade::Again : ReviewGrade::Good;
            submitReview(word, finalGrade, &reviewError);
        }
        quizSession_.currentQuestion.reset();
        if (quizSession_.initialIndex >= quizSession_.initialQuestions.size() &&
            quizSession_.retestIndex >= quizSession_.retestQueue.size()) {
            quizSession_.active = false;
            quizSession_.finished = true;
        }
    } else {
        submitReview(word, result.grade, &reviewError);
    }
    if (!reviewError.empty() && error) *error = reviewError;
    return result;
}

std::string WordService::renderHtml(const WordEntry& entry) const {
    return WordHelper::renderHtml(entry, context_);
}

}  // namespace WordHelper

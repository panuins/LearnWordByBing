#include "core/word_service.h"

#include <nlohmann/json.hpp>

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

std::string phoneticFilePath(const PlatformContext& context, const std::string& word) {
    return joinPath(context.phoneticsDir(), word + ".json");
}

std::vector<std::pair<std::string, std::string>> requestHeaders() {
    return {{"User-Agent",
             "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
             "(KHTML, like Gecko) Chrome/126.0 Safari/537.36"},
            {"Accept-Language", "en-US,en;q=0.9"}};
}

json definitionsToJson(const std::vector<Definition>& definitions) {
    json array = json::array();
    for (const Definition& item : definitions) {
        array.push_back({{"name", item.name}, {"definition", item.definition}});
    }
    return array;
}

json formsToJson(const std::vector<WordForm>& forms) {
    json array = json::array();
    for (const WordForm& item : forms) {
        array.push_back({{"name", item.name}, {"word", item.word}});
    }
    return array;
}

json phoneticsToJson(const std::vector<Phonetic>& phonetics) {
    json array = json::array();
    for (const Phonetic& item : phonetics) {
        array.push_back({{"name", item.name},
                         {"phonetic", item.phonetic},
                         {"file", item.file}});
    }
    return array;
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
    if (!callback) {
        return;
    }
    if (!isReady()) {
        callback(std::nullopt, initializationError());
        return;
    }
    const std::string word = normalizeWord(rawWord);
    if (word.empty()) {
        callback(std::nullopt, "请输入单词");
        return;
    }
    // 手动刷新与首次查询共用判断，均受"同一天同一单词最多一次请求"限制。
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
        if (entry.has_value()) {
            callback(std::move(entry), "");
        } else {
            callback(std::nullopt, "今日已查询过该词，本地无缓存");
        }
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
        if (entry.has_value()) {
            callback(std::move(entry), message + "，使用本地缓存");
        } else {
            callback(std::nullopt, message + (loadError.empty() ? "" : "；" + loadError));
        }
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

            std::string error;
            std::string phoneticsError;
            std::string phoneticsPath = phoneticFilePath(context_, word);
            if (!writeFile(phoneticsPath, phoneticsToJson(page.phonetics).dump(),
                           &phoneticsError)) {
                context_.log(LogLevel::Warning, "音标文件写入失败：" + phoneticsError);
            }
            if (!cacheDb_.upsertWord(word, formsToJson(page.forms).dump(), page.synonym,
                                     page.antonym, page.collocation,
                                     definitionsToJson(page.definitions).dump(), page.examples,
                                     requestedAt, &error)) {
                callback(std::nullopt, "写入缓存失败：" + error);
                return;
            }

            cacheAudioAsync(word, page.phonetics);
            auto entry = loadEntry(word, &error);
            if (!entry.has_value()) {
                callback(std::nullopt, "读取缓存失败：" + error);
                return;
            }
            callback(std::move(entry), "");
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
    entry.synonym = record.synonym;
    entry.antonym = record.antonym;
    entry.collocation = record.collocation;
    entry.examples = record.examples;
    entry.tick = record.tick;
    try {
        const json saved = json::parse(record.form.empty() ? "[]" : record.form);
        for (const auto& item : saved) {
            WordForm form;
            form.name = item.value("name", "");
            form.word = item.value("word", "");
            entry.forms.push_back(form);
        }
    } catch (const json::exception&) {
        context_.log(LogLevel::Warning, "词形缓存损坏：" + word);
    }
    try {
        const json saved = json::parse(record.definitions);
        for (const auto& item : saved) {
            Definition definition;
            definition.name = item.value("name", "");
            definition.definition = item.value("definition", "");
            entry.definitions.push_back(definition);
        }
    } catch (const json::exception& e) {
        if (error) {
            *error = std::string("释义缓存损坏：") + e.what();
        }
        return std::nullopt;
    }

    std::string content;
    std::string fileError;
    if (readFile(phoneticFilePath(context_, word), &content, &fileError)) {
        try {
            const json saved = json::parse(content);
            for (const auto& item : saved) {
                Phonetic phonetic;
                phonetic.name = item.value("name", "");
                phonetic.phonetic = item.value("phonetic", "");
                phonetic.file = item.value("file", "");
                entry.phoneticSymbols.push_back(phonetic);
            }
        } catch (const json::exception&) {
            context_.log(LogLevel::Warning, "音标文件损坏：" + phoneticFilePath(context_, word));
        }
    }
    return entry;
}

void WordService::cacheAudioAsync(const std::string& word,
                                  const std::vector<Phonetic>& phonetics) const {
    for (const Phonetic& item : phonetics) {
        if (item.file.empty() || item.name.empty()) {
            continue;
        }
        const std::string localPath =
            joinPath(context_.audioCacheDir(), word + "_" + item.name + ".mp3");
        if (fileExists(localPath)) {
            continue;
        }
        ensureParentDir(localPath);
        context_.httpClient().download(
            context_.audioUrl(item.file), localPath,
            [this](bool ok, std::string error) {
                if (!ok) {
                    context_.log(LogLevel::Warning, "音标音频缓存失败：" + error);
                }
            });
    }
}

std::string WordService::getNote(const std::string& rawWord, std::string* error) const {
    if (!isReady()) {
        if (error) {
            *error = initializationError();
        }
        return {};
    }
    NoteRecord note;
    if (!userDb_.getNote(normalizeWord(rawWord), &note, error)) {
        // getNote 返回 false 既可能是“无记录”也可能是真错误；error 仅在 stmt.failed() 时设置。
        return {};
    }
    return note.note;
}

void WordService::saveNote(const std::string& rawWord, const std::string& note,
                           std::string* error) {
    if (!isReady()) {
        if (error) {
            *error = initializationError();
        }
        return;
    }
    userDb_.saveNote(normalizeWord(rawWord), note, nowUtcIso(), error);
}

std::vector<WordSummary> WordService::reviewList(std::string* error) const {
    std::vector<WordSummary> result;
    if (!isReady()) {
        if (error) {
            *error = initializationError();
        }
        return result;
    }
    std::vector<ReviewPlanRow> rows;
    if (!userDb_.dueWords(nowUtcIso(), &rows, error)) {
        return result;
    }
    for (const ReviewPlanRow& row : rows) {
        WordSummary summary;
        summary.word = row.word;
        summary.dueAt = row.dueAt;
        summary.stage = row.stage;
        NoteRecord note;
        std::string noteError;
        if (userDb_.getNote(row.word, &note, &noteError)) {
            summary.note = note.note;
        }
        // 复习只读本地缓存，绝不触发网络或写缓存。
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
        if (error) {
            *error = initializationError();
        }
        return;
    }
    const std::string word = normalizeWord(rawWord);
    const std::string now = nowUtcIso();
    ReviewPlanRow plan;
    std::string planError;
    if (!userDb_.getPlan(word, &plan, &planError) && !planError.empty()) {
        if (error) {
            *error = planError;
        }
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

    if (!userDb_.upsertPlan(plan, error)) {
        return;
    }
    userDb_.insertReviewRecord(word, now, grade, error);
}

std::string WordService::renderHtml(const WordEntry& entry) const {
    return WordHelper::renderHtml(entry, context_);
}

}  // namespace WordHelper

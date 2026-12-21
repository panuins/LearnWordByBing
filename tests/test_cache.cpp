#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <utility>

#include "core/database/cache_db.h"
#include "core/database/user_db.h"
#include "core/util.h"
#include "core/word_service.h"
#include "fake_platform.h"

#ifndef SAMPLES_DIR
#define SAMPLES_DIR "samples"
#endif

using namespace WordHelper;
using WordHelper::test::FakePlatform;
using WordHelper::test::TempDir;

namespace {

std::string loadSample(const std::string& name) {
    std::string html;
    std::string error;
    if (!readFile(joinPath(SAMPLES_DIR, name), &html, &error)) {
        ADD_FAILURE() << error;
    }
    return html;
}

std::string loadSample() {
    return loadSample("jade.html");
}

}  // namespace

TEST(WordService, DailyRequestCacheAndReview) {
    TempDir dir;
    FakePlatform platform(dir);
    platform.client_.result = HttpResult{200, loadSample(), ""};
    WordService service(platform);
    ASSERT_TRUE(service.isReady()) << service.initializationError();

    std::optional<WordEntry> entry;
    std::string error;
    service.lookup("  JADE ", false,
                   [&entry, &error](std::optional<WordEntry> e, std::string err) {
                       entry = std::move(e);
                       error = std::move(err);
                   });
    ASSERT_TRUE(entry.has_value()) << error;
    EXPECT_EQ(entry->word, "jade");
    EXPECT_EQ(entry->phoneticSymbols.size(), 2u);
    EXPECT_FALSE(entry->definitions.empty());
    EXPECT_FALSE(entry->examples.empty());
    ASSERT_EQ(entry->forms.size(), 1u);
    EXPECT_EQ(entry->forms[0].name, "Plural Form:");
    EXPECT_EQ(entry->forms[0].word, "jades");
    EXPECT_EQ(platform.client_.getCount, 1);
    EXPECT_EQ(platform.client_.lastUrl,
              "https://www.bing.com/dict/search?q=jade");
    EXPECT_FALSE(platform.client_.downloads.empty());  // 音标音频自动缓存

    std::string phonetics;
    ASSERT_TRUE(readFile(joinPath(platform.phoneticsDir(), std::string("jade") + ".json"),
                         &phonetics, &error)) << error;
    EXPECT_NE(phonetics.find("dʒeɪd"), std::string::npos);

    // 同一天再次查询（含手动刷新）不得再发请求
    service.lookup("jade", true,
                   [&entry, &error](std::optional<WordEntry> e, std::string err) {
                       entry = std::move(e);
                       error = std::move(err);
                   });
    EXPECT_EQ(platform.client_.getCount, 1);
    ASSERT_TRUE(entry.has_value()) << error;

    // 复习与注解都不触发网络
    service.submitReview("jade", ReviewGrade::Good, &error);
    ASSERT_TRUE(error.empty()) << error;

    UserDb userDb;
    ASSERT_TRUE(userDb.open(platform.userDataDbPath(), &error)) << error;
    ReviewPlanRow plan;
    ASSERT_TRUE(userDb.getPlan("jade", &plan, &error));
    plan.dueAt = "2020-01-01T00:00:00Z";
    ASSERT_TRUE(userDb.upsertPlan(plan, &error)) << error;

    service.saveNote("jade", "我的注解", &error);
    ASSERT_TRUE(error.empty()) << error;

    auto summaries = service.reviewList(&error);
    ASSERT_TRUE(error.empty()) << error;
    ASSERT_EQ(summaries.size(), 1u);
    EXPECT_EQ(summaries[0].word, "jade");
    EXPECT_EQ(summaries[0].note, "我的注解");
    EXPECT_TRUE(summaries[0].cached);
    EXPECT_NE(summaries[0].html.find("<h1>jade</h1>"), std::string::npos);
    EXPECT_EQ(platform.client_.getCount, 1);

    service.saveNote("jade", "", &error);
    summaries = service.reviewList(&error);
    ASSERT_EQ(summaries.size(), 1u);
    EXPECT_TRUE(summaries[0].note.empty());

    // 跨天后再次查询才允许新请求
    CacheDb cacheDb;
    ASSERT_TRUE(cacheDb.open(platform.cacheDbPath(), &error)) << error;
    ASSERT_TRUE(cacheDb.recordRequest("jade", "2020-01-01", "2020-01-01T00:00:00Z", &error));
    service.lookup("jade", false,
                   [&entry, &error](std::optional<WordEntry> e, std::string err) {
                       entry = std::move(e);
                       error = std::move(err);
                   });
    EXPECT_EQ(platform.client_.getCount, 2);
    ASSERT_TRUE(entry.has_value()) << error;
}

TEST(WordService, RequestFailureFallsBackToCache) {
    TempDir dir;
    FakePlatform platform(dir);
    platform.client_.result = HttpResult{200, loadSample(), ""};
    WordService service(platform);
    std::string error;
    service.lookup("jade", false, [](std::optional<WordEntry>, std::string) {});

    CacheDb cacheDb;
    ASSERT_TRUE(cacheDb.open(platform.cacheDbPath(), &error)) << error;
    ASSERT_TRUE(cacheDb.recordRequest("jade", "2020-01-01", "2020-01-01T00:00:00Z", &error));

    platform.client_.result = HttpResult{0, "", "模拟网络失败"};
    std::optional<WordEntry> entry;
    std::string lookupError;
    service.lookup("jade", false,
                   [&entry, &lookupError](std::optional<WordEntry> e, std::string err) {
                       entry = std::move(e);
                       lookupError = std::move(err);
                   });
    ASSERT_TRUE(entry.has_value()) << lookupError;
    EXPECT_NE(lookupError.find("使用本地缓存"), std::string::npos);
}

TEST(WordService, StoresFormsSynonymAndAntonym) {
    TempDir dir;
    FakePlatform platform(dir);
    platform.client_.result = HttpResult{200, loadSample("lofty.html"), ""};
    WordService service(platform);
    ASSERT_TRUE(service.isReady()) << service.initializationError();

    auto lookup = [&service](std::optional<WordEntry>* out, std::string* err) {
        service.lookup("lofty", false, [out, err](std::optional<WordEntry> e, std::string error) {
            *out = std::move(e);
            *err = std::move(error);
        });
    };

    std::optional<WordEntry> entry;
    std::string error;
    lookup(&entry, &error);
    ASSERT_TRUE(entry.has_value()) << error;
    ASSERT_EQ(entry->forms.size(), 2u);
    EXPECT_EQ(entry->forms[0].name, "Comparative Degree:");
    EXPECT_EQ(entry->forms[0].word, "loftier");
    EXPECT_EQ(entry->forms[1].name, "Superlative:");
    EXPECT_EQ(entry->forms[1].word, "loftiest");
    EXPECT_NE(entry->synonym.find("supercilious"), std::string::npos);
    EXPECT_NE(entry->antonym.find("humble"), std::string::npos);

    const std::string html = service.renderHtml(*entry);
    EXPECT_NE(html.find("<h2>Word Forms</h2>"), std::string::npos);
    EXPECT_NE(html.find("loftier"), std::string::npos);
    EXPECT_NE(html.find("<h2>Synonym</h2>"), std::string::npos);
    EXPECT_NE(html.find("supercilious"), std::string::npos);
    EXPECT_NE(html.find("<h2>Antonym</h2>"), std::string::npos);
    EXPECT_NE(html.find("humble"), std::string::npos);

    // 跨天重新查询走缓存读取路径，新字段必须完整保留
    CacheDb cacheDb;
    ASSERT_TRUE(cacheDb.open(platform.cacheDbPath(), &error)) << error;
    ASSERT_TRUE(cacheDb.recordRequest("lofty", "2020-01-01", "2020-01-01T00:00:00Z", &error));
    lookup(&entry, &error);
    ASSERT_TRUE(entry.has_value()) << error;
    ASSERT_EQ(entry->forms.size(), 2u);
    EXPECT_NE(entry->synonym.find("supercilious"), std::string::npos);
    EXPECT_NE(entry->antonym.find("humble"), std::string::npos);
}

TEST(WordService, StoresCollocations) {
    TempDir dir;
    FakePlatform platform(dir);
    platform.client_.result = HttpResult{200, loadSample("potato.html"), ""};
    WordService service(platform);
    ASSERT_TRUE(service.isReady()) << service.initializationError();

    auto lookup = [&service](std::optional<WordEntry>* out, std::string* err) {
        service.lookup("potato", false,
                       [out, err](std::optional<WordEntry> e, std::string error) {
                           *out = std::move(e);
                           *err = std::move(error);
                       });
    };

    std::optional<WordEntry> entry;
    std::string error;
    lookup(&entry, &error);
    ASSERT_TRUE(entry.has_value()) << error;
    ASSERT_FALSE(entry->collocation.empty());
    EXPECT_NE(entry->collocation.find("peel potato"), std::string::npos);
    EXPECT_NE(entry->collocation.find("mash potato"), std::string::npos);

    const std::string html = service.renderHtml(*entry);
    EXPECT_NE(html.find("<h2>Collocations</h2>"), std::string::npos);
    EXPECT_NE(html.find("peel potato"), std::string::npos);

    // 跨天重新查询走缓存读取路径，搭配字段必须完整保留
    CacheDb cacheDb;
    ASSERT_TRUE(cacheDb.open(platform.cacheDbPath(), &error)) << error;
    ASSERT_TRUE(cacheDb.recordRequest("potato", "2020-01-01", "2020-01-01T00:00:00Z", &error));
    lookup(&entry, &error);
    ASSERT_TRUE(entry.has_value()) << error;
    EXPECT_NE(entry->collocation.find("peel potato"), std::string::npos);
}

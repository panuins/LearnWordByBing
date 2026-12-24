#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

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
using json = nlohmann::json;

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
    ASSERT_EQ(entry->phonetics.size(), 2u);
    EXPECT_EQ(entry->phonetics[0].name, "US");
    EXPECT_EQ(entry->phonetics[0].file, "jade_US.mp3");
    EXPECT_NE(entry->phoneticJson.find("dʒeɪd"), std::string::npos);
    EXPECT_FALSE(entry->definitionsJson.empty());
    EXPECT_NE(entry->wordContent.find("wordhelper://lookup?word="), std::string::npos);
    // 主页面 1 次请求 + 样例区 4 个分页各 1 次请求
    EXPECT_EQ(platform.client_.getCount, 5);
    EXPECT_EQ(platform.client_.urls[0], "https://www.bing.com/dict/search?q=jade");
    EXPECT_EQ(platform.client_.urls[1],
              "https://cn.bing.com/dict/service?q=jade&offset=10&dtype=sen");
    EXPECT_FALSE(platform.client_.downloads.empty());  // 音标音频自动缓存

    // 音标文本 JSON 存于 cache.db，不再单独写 JSON 文件
    EXPECT_FALSE(fileExists(joinPath(platform.phoneticsDir(), "jade.json")));

    // 同一天再次查询（含手动刷新）不得再发请求
    service.lookup("jade", true,
                   [&entry, &error](std::optional<WordEntry> e, std::string err) {
                       entry = std::move(e);
                       error = std::move(err);
                   });
    EXPECT_EQ(platform.client_.getCount, 5);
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
    EXPECT_NE(summaries[0].html.find("jade"), std::string::npos);
    EXPECT_NE(summaries[0].html.find("wordhelper://lookup?word="), std::string::npos);
    EXPECT_EQ(platform.client_.getCount, 5);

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
    EXPECT_EQ(platform.client_.getCount, 10);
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

TEST(WordService, DefinitionsOnlyForQuizAndContentForDisplay) {
    TempDir dir;
    FakePlatform platform(dir);
    platform.client_.result = HttpResult{200, loadSample("that.html"), ""};
    WordService service(platform);
    ASSERT_TRUE(service.isReady()) << service.initializationError();

    std::optional<WordEntry> entry;
    std::string error;
    service.lookup("that", false,
                   [&entry, &error](std::optional<WordEntry> e, std::string err) {
                       entry = std::move(e);
                       error = std::move(err);
                   });
    ASSERT_TRUE(entry.has_value()) << error;

    const json definitions = json::parse(entry->definitionsJson);
    EXPECT_TRUE(definitions.contains("AdvancedEC"));
    EXPECT_FALSE(definitions.contains("WebDefinition"));
    EXPECT_NE(entry->wordContent.find("Advanced E-C"), std::string::npos);
    EXPECT_NE(entry->wordContent.find("Sample Sentence"), std::string::npos);

    const std::string html = service.renderHtml(*entry);
    EXPECT_NE(html.find("wordhelper://lookup?word="), std::string::npos);
    EXPECT_NE(html.find("qrc:///wordhelper/arrow.png"), std::string::npos);

    // 例句筛选控件整块丢弃（真实样例端到端校验）
    EXPECT_EQ(html.find("id=\"filter\""), std::string::npos);
    EXPECT_EQ(html.find("id=\"filshow\""), std::string::npos);
    EXPECT_EQ(html.find("id=\"filhide\""), std::string::npos);
    EXPECT_EQ(html.find("id=\"morefilter\""), std::string::npos);
    EXPECT_EQ(html.find("id=\"hidefilter\""), std::string::npos);
    EXPECT_EQ(html.find("id=\"confil\""), std::string::npos);
    // 例句列表本身必须保留
    EXPECT_NE(html.find("id=\"sentenceSeg\""), std::string::npos);

    // 跨天重新查询走缓存读取路径，内容必须完整保留
    CacheDb cacheDb;
    ASSERT_TRUE(cacheDb.open(platform.cacheDbPath(), &error)) << error;
    ASSERT_TRUE(cacheDb.recordRequest("that", "2020-01-01", "2020-01-01T00:00:00Z", &error));
    service.lookup("that", false,
                   [&entry, &error](std::optional<WordEntry> e, std::string err) {
                       entry = std::move(e);
                       error = std::move(err);
                   });
    ASSERT_TRUE(entry.has_value()) << error;
    EXPECT_EQ(entry->definitionsJson, definitions.dump());
    EXPECT_NE(entry->wordContent.find("Sample Sentence"), std::string::npos);
}

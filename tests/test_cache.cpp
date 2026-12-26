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

std::string loadSample() { return loadSample("jade.html"); }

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
    EXPECT_EQ(platform.client_.getCount, 5);

    // Join plan then submit test result (pass). No manual rating UI; only Good/Again from tests.
    service.setRecitePlan("jade", true, &error);
    ASSERT_TRUE(error.empty()) << error;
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
    EXPECT_EQ(platform.client_.getCount, 5);
}

TEST(WordService, CachedWordListAndPlanToggle) {
    TempDir dir;
    FakePlatform platform(dir);
    platform.client_.result = HttpResult{200, loadSample(), ""};
    WordService service(platform);
    std::string error;
    service.lookup("jade", false, [](std::optional<WordEntry>, std::string) {});

    service.setRecitePlan("jade", true, &error);
    ASSERT_TRUE(error.empty()) << error;
    auto list = service.cachedWordList(&error);
    ASSERT_TRUE(error.empty()) << error;
    ASSERT_EQ(list.size(), 1u);
    EXPECT_EQ(list[0].word, "jade");
    EXPECT_TRUE(list[0].inRecitePlan);

    service.setRecitePlan("jade", false, &error);
    ASSERT_TRUE(error.empty()) << error;
    list = service.cachedWordList(&error);
    ASSERT_EQ(list.size(), 1u);
    EXPECT_FALSE(list[0].inRecitePlan);
}

TEST(WordService, SwitchReviewStrategyMapsPlans) {
    TempDir dir;
    FakePlatform platform(dir);
    platform.client_.result = HttpResult{200, loadSample(), ""};
    WordService service(platform);
    std::string error;
    service.lookup("jade", false, [](std::optional<WordEntry>, std::string) {});
    service.setRecitePlan("jade", true, &error);
    ASSERT_TRUE(error.empty()) << error;

    UserDb userDb;
    ASSERT_TRUE(userDb.open(platform.userDataDbPath(), &error)) << error;
    ReviewPlanRow plan;
    ASSERT_TRUE(userDb.getPlan("jade", &plan, &error));
    plan.stage = 2; plan.intervalDays = 2.0; plan.stability = 1.0; plan.repetition = 5; plan.updatedAt = "2026-11-28T00:00:00Z";
    ASSERT_TRUE(userDb.upsertPlan(plan, &error));

    service.switchReviewStrategy(ReviewStrategy::Retention, &error);
    ASSERT_TRUE(error.empty()) << error;
    ReviewPlanRow converted;
    ASSERT_TRUE(userDb.getPlan("jade", &converted, &error));
    EXPECT_NEAR(converted.intervalDays, 2.0, 1e-6);
    EXPECT_EQ(converted.repetition, 5);

    service.switchReviewStrategy(ReviewStrategy::Steps, &error);
    ASSERT_TRUE(error.empty()) << error;
    ASSERT_TRUE(userDb.getPlan("jade", &converted, &error));
    EXPECT_EQ(converted.stage, 2);
    EXPECT_DOUBLE_EQ(converted.intervalDays, 2.0);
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

TEST(WordService, QuizSessionRetestsWrongWordAndFinishes) {
    TempDir dir;
    FakePlatform platform(dir);
    platform.client_.result = HttpResult{200, loadSample(), ""};
    WordService service(platform);
    std::string error;
    service.lookup("jade", false, [](std::optional<WordEntry>, std::string) {});
    ASSERT_TRUE(error.empty());

    CacheDb cacheDb;
    ASSERT_TRUE(cacheDb.open(platform.cacheDbPath(), &error)) << error;
    ASSERT_TRUE(cacheDb.upsertWord("potato", "{}",
                                   R"({"EC":[{"pos":"n.","ec":["土豆"]}]})",
                                   "<div>potato</div>", "2026-01-01T00:00:00Z", &error)) << error;

    QuizSettings settings;
    settings.enabledTypes = {QuizType::WordToMeaning};
    settings.language = QuizLanguage::Chinese;
    settings.optionCount = 2;
    service.saveQuizSettings(settings, &error);
    ASSERT_TRUE(error.empty()) << error;
    service.setRecitePlan("jade", true, &error);
    ASSERT_TRUE(error.empty()) << error;

    service.startQuizSession(&error);
    ASSERT_TRUE(error.empty()) << error;
    auto q1 = service.nextQuizQuestion(&error);
    ASSERT_TRUE(q1.has_value()) << error;
    EXPECT_EQ(q1->word, "jade");
    ASSERT_GE(q1->options.size(), 2u);
    int wrongIndex = -1;
    int correctIndex = -1;
    for (size_t i = 0; i < q1->options.size(); ++i) {
        if (q1->options[i].correct) correctIndex = static_cast<int>(i);
        else if (wrongIndex < 0) wrongIndex = static_cast<int>(i);
    }
    ASSERT_GE(wrongIndex, 0);
    ASSERT_GE(correctIndex, 0);

    QuizAnswer wrong;
    wrong.optionIndex = wrongIndex;
    auto r1 = service.submitQuizAnswer(*q1, wrong, &error);
    EXPECT_FALSE(r1.correct);
    EXPECT_FALSE(service.quizSessionFinished());

    // 首轮结束后重测答错单词
    auto q2 = service.nextQuizQuestion(&error);
    ASSERT_TRUE(q2.has_value()) << error;
    EXPECT_EQ(q2->word, "jade");
    EXPECT_FALSE(service.quizSessionFinished());

    QuizAnswer right;
    right.optionIndex = correctIndex;
    // 从重测题中找正确选项
    correctIndex = -1;
    for (size_t i = 0; i < q2->options.size(); ++i) {
        if (q2->options[i].correct) correctIndex = static_cast<int>(i);
    }
    ASSERT_GE(correctIndex, 0);
    right.optionIndex = correctIndex;
    auto r2 = service.submitQuizAnswer(*q2, right, &error);
    EXPECT_TRUE(r2.correct);
    EXPECT_TRUE(service.quizSessionFinished());
    EXPECT_FALSE(service.nextQuizQuestion(&error).has_value());

    // 存在错误：最终复习结果为 Again（stage 保持 0、repetition 0）
    UserDb userDb;
    ASSERT_TRUE(userDb.open(platform.userDataDbPath(), &error)) << error;
    ReviewPlanRow plan;
    ASSERT_TRUE(userDb.getPlan("jade", &plan, &error));
    EXPECT_EQ(plan.stage, 0);
    EXPECT_EQ(plan.repetition, 0);
}

TEST(WordService, QuizSessionPassingWordFinishesWithoutRetest) {
    TempDir dir;
    FakePlatform platform(dir);
    platform.client_.result = HttpResult{200, loadSample(), ""};
    WordService service(platform);
    std::string error;
    service.lookup("jade", false, [](std::optional<WordEntry>, std::string) {});

    CacheDb cacheDb;
    ASSERT_TRUE(cacheDb.open(platform.cacheDbPath(), &error)) << error;
    ASSERT_TRUE(cacheDb.upsertWord("potato", "{}",
                                   R"({"EC":[{"pos":"n.","ec":["土豆"]}]})",
                                   "<div>potato</div>", "2026-01-01T00:00:00Z", &error)) << error;

    QuizSettings settings;
    settings.enabledTypes = {QuizType::WordToMeaning};
    settings.language = QuizLanguage::Chinese;
    settings.optionCount = 2;
    service.saveQuizSettings(settings, &error);
    ASSERT_TRUE(error.empty()) << error;
    service.setRecitePlan("jade", true, &error);
    ASSERT_TRUE(error.empty()) << error;

    service.startQuizSession(&error);
    ASSERT_TRUE(error.empty()) << error;
    auto q = service.nextQuizQuestion(&error);
    ASSERT_TRUE(q.has_value()) << error;
    int correctIndex = -1;
    for (size_t i = 0; i < q->options.size(); ++i) {
        if (q->options[i].correct) correctIndex = static_cast<int>(i);
    }
    ASSERT_GE(correctIndex, 0);
    QuizAnswer answer;
    answer.optionIndex = correctIndex;
    auto r = service.submitQuizAnswer(*q, answer, &error);
    EXPECT_TRUE(r.correct);
    EXPECT_TRUE(service.quizSessionFinished());
    EXPECT_FALSE(service.nextQuizQuestion(&error).has_value());

    UserDb userDb;
    ASSERT_TRUE(userDb.open(platform.userDataDbPath(), &error)) << error;
    ReviewPlanRow plan;
    ASSERT_TRUE(userDb.getPlan("jade", &plan, &error));
    EXPECT_EQ(plan.stage, 1);
    EXPECT_EQ(plan.repetition, 1);
}

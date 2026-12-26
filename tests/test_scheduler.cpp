#include <gtest/gtest.h>

#include <string>

#include "core/scheduler/review_scheduler.h"

using namespace WordHelper;

namespace {
const char* kNow = "2026-11-28T00:00:00Z";
}

TEST(Scheduler, StepsGoodAdvancesOneStage) {
    ReviewState state;
    state.stage = 0;
    const ReviewState next = ReviewScheduler::next(ReviewStrategy::Steps, state, ReviewGrade::Good, kNow);
    EXPECT_EQ(next.stage, 1);
    EXPECT_DOUBLE_EQ(next.intervalDays, 1.0);
    EXPECT_EQ(next.dueAt, "2026-11-29T00:00:00Z");
    EXPECT_EQ(next.repetition, 1);
}

TEST(Scheduler, StepsAgainReturnsToFirstStage) {
    ReviewState state;
    state.stage = 4;
    state.repetition = 9;
    const ReviewState next = ReviewScheduler::next(ReviewStrategy::Steps, state, ReviewGrade::Again, kNow);
    EXPECT_EQ(next.stage, 0);
    EXPECT_EQ(next.dueAt, "2026-11-28T00:20:00Z");
    EXPECT_EQ(next.repetition, 0);
}

TEST(Scheduler, RetentionGoodIncreasesStability) {
    ReviewState state;
    state.stability = 10.0;
    state.stage = 1;
    const ReviewState next = ReviewScheduler::next(ReviewStrategy::Retention, state, ReviewGrade::Good, kNow);
    EXPECT_DOUBLE_EQ(next.stability, 17.0);
    EXPECT_GT(next.intervalDays, 1.7);
    EXPECT_LT(next.intervalDays, 1.9);
    EXPECT_EQ(next.dueAt.substr(0, 13), "2026-11-29T18");
    EXPECT_EQ(next.repetition, 1);
    EXPECT_EQ(next.stage, 2);
}

TEST(Scheduler, RetentionAgainResetsRepetition) {
    ReviewState state;
    state.stability = 10.0;
    state.repetition = 5;
    state.stage = 3;
    const ReviewState next = ReviewScheduler::next(ReviewStrategy::Retention, state, ReviewGrade::Again, kNow);
    EXPECT_DOUBLE_EQ(next.stability, 5.0);
    EXPECT_EQ(next.repetition, 0);
    EXPECT_EQ(next.stage, 0);
}

TEST(Scheduler, ConvertStepsToRetentionUsesHighestNotExceedingDays) {
    ReviewState state;
    state.stage = 2;  // 2 days
    state.intervalDays = 2.0;
    state.stability = 1.0;
    state.repetition = 3;
    const ReviewState converted = ReviewScheduler::convert(ReviewStrategy::Steps, ReviewStrategy::Retention, state, kNow);
    EXPECT_NEAR(converted.intervalDays, 2.0, 1e-9);
    EXPECT_NEAR(converted.stability, 2.0 / 0.10536051565782628, 1e-6);
    EXPECT_EQ(converted.repetition, 3);  // unchanged
    EXPECT_EQ(converted.stage, 2);
}

TEST(Scheduler, ConvertRetentionToStepsMapsDownNotUp) {
    ReviewState state;
    state.stage = 3;
    state.intervalDays = 3.5;  // between 2 and 4 days
    state.stability = 10.0;
    state.repetition = 4;
    const ReviewState converted = ReviewScheduler::convert(ReviewStrategy::Retention, ReviewStrategy::Steps, state, kNow);
    EXPECT_EQ(converted.stage, 2);  // 2 days is highest <= 3.5
    EXPECT_DOUBLE_EQ(converted.intervalDays, 2.0);
    EXPECT_EQ(converted.repetition, 4);
}

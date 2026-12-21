#include <gtest/gtest.h>

#include <string>

#include "core/scheduler/review_scheduler.h"

#define STEPS 0
#define RETENTION 1
#ifndef EBBINGHAUS_STRATEGY
#define EBBINGHAUS_STRATEGY STEPS
#endif

using namespace WordHelper;

namespace {

const char* kNow = "2026-11-28T00:00:00Z";

}  // namespace

#if EBBINGHAUS_STRATEGY == RETENTION

TEST(Scheduler, RetentionGoodIncreasesStability) {
    ReviewState state;
    state.stability = 10.0;
    state.stage = 1;
    const ReviewState next = ReviewScheduler::next(state, ReviewGrade::Good, kNow);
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
    const ReviewState next = ReviewScheduler::next(state, ReviewGrade::Again, kNow);
    EXPECT_DOUBLE_EQ(next.stability, 5.0);
    EXPECT_EQ(next.repetition, 0);
    EXPECT_EQ(next.stage, 0);
}

#else

TEST(Scheduler, StepsGoodAdvancesOneStage) {
    ReviewState state;
    state.stage = 0;
    const ReviewState next = ReviewScheduler::next(state, ReviewGrade::Good, kNow);
    EXPECT_EQ(next.stage, 1);
    EXPECT_DOUBLE_EQ(next.intervalDays, 1.0);
    EXPECT_EQ(next.dueAt, "2026-11-29T00:00:00Z");
    EXPECT_EQ(next.repetition, 1);
}

TEST(Scheduler, StepsAgainReturnsToFirstStage) {
    ReviewState state;
    state.stage = 4;
    state.repetition = 9;
    const ReviewState next = ReviewScheduler::next(state, ReviewGrade::Again, kNow);
    EXPECT_EQ(next.stage, 0);
    EXPECT_EQ(next.dueAt, "2026-11-28T00:20:00Z");
    EXPECT_EQ(next.repetition, 0);
}

TEST(Scheduler, StepsHardKeepsStage) {
    ReviewState state;
    state.stage = 3;
    const ReviewState next = ReviewScheduler::next(state, ReviewGrade::Hard, kNow);
    EXPECT_EQ(next.stage, 3);
    EXPECT_DOUBLE_EQ(next.intervalDays, 4.0);
    EXPECT_EQ(next.dueAt, "2026-12-02T00:00:00Z");
}

#endif

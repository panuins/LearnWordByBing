#include "core/scheduler/review_scheduler.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "core/util.h"

namespace WordHelper {
namespace {

constexpr double kMinStability = 0.1;
constexpr double kMaxStability = 365.0;
constexpr double kLn09 = 0.10536051565782628;  // -ln(0.9)
constexpr std::array<double, 7> kStepsDays = {20.0 / 1440.0, 1.0, 2.0, 4.0, 7.0, 15.0, 30.0};

int clampStage(int stage) { return std::clamp(stage, 0, 6); }

double stepsDaysForStage(int stage) {
    return kStepsDays[static_cast<size_t>(clampStage(stage))];
}

int stepsStageForDays(double days) {
    if (days <= kStepsDays.front()) return 0;
    int stage = 0;
    for (int i = 0; i < static_cast<int>(kStepsDays.size()); ++i) {
        if (kStepsDays[static_cast<size_t>(i)] <= days) stage = i;
    }
    return stage;
}

double retentionDays(const ReviewState& state) {
    if (state.intervalDays > 0.0) return state.intervalDays;
    const double stability = state.stability > 0.0 ? state.stability : 1.0;
    return stability * kLn09;
}

ReviewState nextSteps(const ReviewState& state, ReviewGrade grade, const std::string& nowUtc) {
    ReviewState next = state;
    int stage = clampStage(state.stage);
    switch (grade) {
        case ReviewGrade::Again:
            stage = 0;
            next.repetition = 0;
            break;
        case ReviewGrade::Good:
            stage = std::min(stage + 1, 6);
            ++next.repetition;
            break;
    }
    next.stage = stage;
    next.intervalDays = stepsDaysForStage(stage);
    next.stability = state.stability > 0.0 ? state.stability : 1.0;
    next.dueAt = addSeconds(nowUtc, next.intervalDays * 24.0 * 3600.0);
    return next;
}

// 保持率策略：R = e^(-t/S)，目标 R = 0.9，故 t = S * (-ln(0.9))。
ReviewState nextRetention(const ReviewState& state, ReviewGrade grade, const std::string& nowUtc) {
    ReviewState next = state;
    double stability = state.stability > 0.0 ? state.stability : 1.0;
    switch (grade) {
        case ReviewGrade::Again:
            stability *= 0.5;
            next.stage = 0;
            next.repetition = 0;
            break;
        case ReviewGrade::Good:
            stability *= 1.7;
            next.stage = clampStage(next.stage + 1);
            ++next.repetition;
            break;
    }
    next.stability = std::clamp(stability, kMinStability, kMaxStability);
    next.stage = clampStage(next.stage);
    next.intervalDays = next.stability * kLn09;
    next.dueAt = addSeconds(nowUtc, next.intervalDays * 24.0 * 3600.0);
    return next;
}

}  // namespace

ReviewState ReviewScheduler::next(ReviewStrategy strategy, const ReviewState& state,
                                  ReviewGrade grade, const std::string& nowUtc) {
    if (strategy == ReviewStrategy::Retention) return nextRetention(state, grade, nowUtc);
    return nextSteps(state, grade, nowUtc);
}

double ReviewScheduler::levelDays(ReviewStrategy strategy, const ReviewState& state) {
    if (strategy == ReviewStrategy::Steps) return stepsDaysForStage(state.stage);
    return retentionDays(state);
}

ReviewState ReviewScheduler::convert(ReviewStrategy from, ReviewStrategy to,
                                     const ReviewState& state, const std::string& nowUtc) {
    const double sourceDays = levelDays(from, state);
    ReviewState next = state;
    next.repetition = state.repetition;  // 切换不改变 repetition

    if (to == ReviewStrategy::Steps) {
        const int stage = stepsStageForDays(sourceDays);
        next.stage = stage;
        next.intervalDays = stepsDaysForStage(stage);
        next.stability = std::max(kMinStability, next.intervalDays / kLn09);
    } else {
        const double targetDays = (from == ReviewStrategy::Steps)
                                      ? stepsDaysForStage(state.stage)
                                      : sourceDays;
        next.intervalDays = targetDays > 0.0 ? targetDays : stepsDaysForStage(0);
        next.stability = std::max(kMinStability, next.intervalDays / kLn09);
        next.stage = stepsStageForDays(next.intervalDays);
    }
    next.dueAt = addSeconds(nowUtc, next.intervalDays * 24.0 * 3600.0);
    return next;
}

}  // namespace WordHelper

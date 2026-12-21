#include "core/scheduler/review_scheduler.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "core/util.h"

// CMake 传 EBBINGHAUS_STRATEGY=STEPS 或 =RETENTION；这里把符号转成可比较的整数。
#define STEPS 0
#define RETENTION 1

#ifndef EBBINGHAUS_STRATEGY
#define EBBINGHAUS_STRATEGY STEPS
#endif

namespace WordHelper {

#if EBBINGHAUS_STRATEGY == RETENTION

// 保持率策略：R = e^(-t/S)，目标 R = 0.9，故 t = -S·ln(0.9)。
ReviewState ReviewScheduler::next(const ReviewState& state, ReviewGrade grade,
                                  const std::string& nowUtc) {
    ReviewState next = state;
    double stability = state.stability > 0.0 ? state.stability : 1.0;
    switch (grade) {
        case ReviewGrade::Again: stability *= 0.5; next.stage = 0; next.repetition = 0; break;
        case ReviewGrade::Hard: stability *= 0.9; ++next.repetition; break;
        case ReviewGrade::Good: stability *= 1.7; ++next.stage; ++next.repetition; break;
        case ReviewGrade::Easy: stability *= 2.5; next.stage += 2; ++next.repetition; break;
    }
    next.stability = std::clamp(stability, 0.1, 365.0);
    next.stage = std::clamp(next.stage, 0, 6);
    next.intervalDays = -next.stability * std::log(0.9);
    next.dueAt = addSeconds(nowUtc, next.intervalDays * 24.0 * 3600.0);
    return next;
}

#else

// 固定阶梯策略（默认）：20 分钟 / 1 天 / 2 天 / 4 天 / 7 天 / 15 天 / 30 天。
ReviewState ReviewScheduler::next(const ReviewState& state, ReviewGrade grade,
                                  const std::string& nowUtc) {
    static const std::array<double, 7> kStepsSeconds = {
        20.0 * 60.0, 1.0 * 86400.0, 2.0 * 86400.0, 4.0 * 86400.0,
        7.0 * 86400.0, 15.0 * 86400.0, 30.0 * 86400.0};

    ReviewState next = state;
    switch (grade) {
        case ReviewGrade::Again:
            next.stage = 0;
            next.repetition = 0;
            break;
        case ReviewGrade::Hard:
            next.stage = std::clamp(next.stage, 0, static_cast<int>(kStepsSeconds.size()) - 1);
            ++next.repetition;
            break;
        case ReviewGrade::Good:
        case ReviewGrade::Easy:
            next.stage = std::clamp(next.stage + 1, 0,
                                    static_cast<int>(kStepsSeconds.size()) - 1);
            ++next.repetition;
            break;
    }
    next.intervalDays = kStepsSeconds[static_cast<size_t>(next.stage)] / 86400.0;
    next.dueAt = addSeconds(nowUtc, kStepsSeconds[static_cast<size_t>(next.stage)]);
    return next;
}

#endif

}  // namespace WordHelper

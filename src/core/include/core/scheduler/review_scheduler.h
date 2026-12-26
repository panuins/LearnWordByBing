#pragma once

#include <string>

#include "core/model.h"

namespace WordHelper {

// 两种策略同时保留，运行时按 settings.review_strategy 选择；默认 Steps。
class ReviewScheduler {
public:
    static ReviewState next(ReviewStrategy strategy, const ReviewState& state,
                            ReviewGrade grade, const std::string& nowUtc);
    // 计算“当前档位对应天数”，用于策略切换时的档位映射
    static double levelDays(ReviewStrategy strategy, const ReviewState& state);
    // 将源策略状态映射到目标策略：目标档位取“不超过源档位天数”的最高档
    static ReviewState convert(ReviewStrategy from, ReviewStrategy to,
                               const ReviewState& state, const std::string& nowUtc);
};

}  // namespace WordHelper


#pragma once

#include <string>

#include "core/model.h"

namespace WordHelper {

// 两种艾滨浩斯策略接口完全一致，通过编译宏 EBBINGHAUS_STRATEGY 选择。
class ReviewScheduler {
public:
    static ReviewState next(const ReviewState& state, ReviewGrade grade,
                            const std::string& nowUtc);
};

}  // namespace WordHelper

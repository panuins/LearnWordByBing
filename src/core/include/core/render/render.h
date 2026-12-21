#pragma once

#include <string>

#include "core/model.h"
#include "core/platform.h"

namespace WordHelper {

// 生成两端共用的完整 HTML 文档。音标音频优先使用本地缓存，不存在时回退在线地址。
std::string renderHtml(const WordEntry& entry, const PlatformContext& context);

}  // namespace WordHelper

#pragma once

#include <string>

#include "core/model.h"
#include "core/platform.h"

namespace WordHelper {

// 生成两端共用的完整 HTML 文档。音标音频优先使用本地缓存，不存在时回退在线地址。
std::string renderHtml(const WordEntry& entry, const PlatformContext& context);

// 生成查询失败提示页（两端共用，不加载任何远程资源）。
// 页面主文案为“查询<word>失败，请确保拼写正确。”，detail 可选显示简要失败原因。
std::string renderErrorHtml(const std::string& word, const std::string& detail = "");

}  // namespace WordHelper

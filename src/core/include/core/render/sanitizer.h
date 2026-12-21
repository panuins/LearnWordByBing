#pragma once

#include <string>

namespace WordHelper {

// HTML 白名单过滤：移除 script/iframe/img/audio/form 等、on* 事件属性与
// style 中的 url()/expression()，a 仅保留文本。可重复调用（幂等）。
std::string sanitizeHtmlFragment(const std::string& html);

}  // namespace WordHelper

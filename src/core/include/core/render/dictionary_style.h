#pragma once

namespace WordHelper {

// 必应词典内容块的内置样式表（写死在 core 中，不随单词抓取、不写入数据库）。
const char* dictionaryStyleCss();

// 必应词典内容块的内置受控交互脚本（写死在 core 中，不写入数据库）。
const char* dictionaryInteractionScript();

}  // namespace WordHelper

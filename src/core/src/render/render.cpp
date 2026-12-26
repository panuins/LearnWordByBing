#include "core/render/render.h"

#include <string>

#include "core/render/dictionary_style.h"
#include "core/util.h"

namespace WordHelper {
namespace {

std::string escapeHtml(const std::string& value) {
    std::string out;
    for (char c : value) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

std::string absoluteBingUrl(const std::string& url) {
    if (url.empty()) return url;
    if (url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0) return url;
    if (url.rfind("//", 0) == 0) return "https:" + url;
    return std::string("https://cn.bing.com") + (url[0] == '/' ? "" : "/") + url;
}

// 给词头音标按钮注入 data-lwwb-audio，优先使用本地缓存文件，缺失时回退必应音频。
void injectAudioPlayers(const WordEntry& entry, const PlatformContext& context, std::string* html) {
    if (html == nullptr) return;
    for (const Phonetic& p : entry.phonetics) {
        const std::string localPath = joinPath(context.audioCacheDir(), entry.word + "_" + p.name + ".mp3");
        std::string src;
        if (fileExists(localPath)) src = context.audioPlaybackUrl(localPath);
        else if (!p.url.empty()) src = absoluteBingUrl(p.url);
        if (src.empty()) continue;
        const std::string marker = (p.name == "US") ? "id=\"bigaud_us\"" : "id=\"bigaud_uk\"";
        const size_t pos = html->find(marker);
        if (pos == std::string::npos) continue;
        const size_t tagStart = html->rfind('<', pos);
        const size_t tagEnd = html->find('>', pos);
        if (tagStart == std::string::npos || tagEnd == std::string::npos || tagEnd < pos) continue;
        std::string tag = html->substr(tagStart, tagEnd - tagStart + 1);
        if (tag.find("data-lwwb-audio=") != std::string::npos) continue;
        tag.insert(tag.size() - 1, " data-lwwb-audio=\"" + escapeHtml(src) + "\"");
        html->replace(tagStart, tagEnd - tagStart + 1, tag);
    }
}

// 兼容旧缓存：旧版解析器把页面 <style> 一并写进了 word_content，
// 现在样式表写死在 core 中，这里把历史遗留的 <style> 块剔除，避免样式重复。
std::string stripLegacyStyleBlocks(const std::string& content) {
    std::string out;
    out.reserve(content.size());
    size_t pos = 0;
    while (true) {
        const size_t begin = content.find("<style", pos);
        if (begin == std::string::npos) {
            out += content.substr(pos);
            break;
        }
        const size_t end = content.find("</style>", begin);
        if (end == std::string::npos) {
            out += content.substr(pos);
            break;
        }
        out += content.substr(pos, begin - pos);
        pos = end + 8;  // strlen("</style>")
    }
    return out;
}

// 兼容旧缓存：旧版解析器把“例句筛选”控件（#filter 面板、#filshow / #filhide 展开收起按钮）
// 写进了 word_content。解析阶段已整块丢弃，这里把历史遗留的控件从旧缓存中剔除，
// 使用户不必等到下一次抓取就能看到干净的样例区。
bool isSentenceFilterTag(const std::string& tag) {
    // 属性一律带前导空格（解析器序列化时保证），避免误匹配 data-id="filter"
    return tag.find(" id=\"filter\"") != std::string::npos ||
           tag.find(" id=\"filshow\"") != std::string::npos ||
           tag.find(" id=\"filhide\"") != std::string::npos;
}

// 找到与 content[pos] 处 <div> 配对的 </div> 之后的位置；结构不完整时返回 npos。
size_t findDivBlockEnd(const std::string& content, size_t pos) {
    int depth = 0;
    size_t cursor = pos;
    while (cursor < content.size()) {
        const size_t open = content.find("<div", cursor);
        const size_t close = content.find("</div>", cursor);
        if (close == std::string::npos) return std::string::npos;
        if (open != std::string::npos && open < close) {
            const size_t after = open + 4;
            if (after < content.size()) {
                const char c = content[after];
                if (c == '>' || c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                    const size_t tagEnd = content.find('>', after);
                    // 自闭合标签不计入嵌套深度
                    if (tagEnd != std::string::npos && content[tagEnd - 1] != '/') ++depth;
                }
            }
            cursor = after;
            continue;
        }
        --depth;
        cursor = close + 6;  // strlen("</div>")
        if (depth <= 0) return cursor;
    }
    return std::string::npos;
}

std::string stripLegacySentenceFilters(const std::string& content) {
    std::string out;
    out.reserve(content.size());
    size_t pos = 0;
    while (pos < content.size()) {
        // 定位下一个带 id="filter" / "filshow" / "filhide" 的 <div>
        size_t target = std::string::npos;
        size_t scan = pos;
        while (true) {
            const size_t open = content.find("<div", scan);
            if (open == std::string::npos) break;
            const size_t tagEnd = content.find('>', open);
            if (tagEnd == std::string::npos) break;
            if (isSentenceFilterTag(content.substr(open, tagEnd - open + 1))) {
                target = open;
                break;
            }
            scan = tagEnd + 1;
        }
        if (target == std::string::npos) {
            out += content.substr(pos);
            break;
        }
        out += content.substr(pos, target - pos);
        const size_t end = findDivBlockEnd(content, target);
        if (end == std::string::npos) {
            // 结构不完整：只去掉开始标签，保留其后内容，避免误删整页
            const size_t tagEnd = content.find('>', target);
            pos = (tagEnd == std::string::npos) ? content.size() : tagEnd + 1;
            continue;
        }
        pos = end;
    }
    return out;
}

// 应用内嵌视图的基础样式：放在必应词典样式表之后，只覆盖页面级布局，
// 词典内容块自身的排版（字号、颜色、间距、图标）完全沿用必应原始样式。
const char* const kBaseStyle =
    "html,body{margin:0;padding:0;background:#fff;}"
    ".lwwb-wrap{box-sizing:border-box;padding:10px 12px;}"
    ".contentPadding{padding:0;}"          // 必应原值 41px 0 0 160px，是页面侧栏留白
    ".lf_area{float:none;width:auto;}"     // 必应原值固定 532px 宽，应用内按容器自适应
    ".rs_area{float:none;width:auto;}"
    ".sidebar{display:none;}"              // 侧栏内容不在词典内容块内
    ".b_pag{box-sizing:border-box;}"
    "img{max-width:100%;height:auto;}"
    ".b_pag ul{list-style:none;display:flex;gap:8px;padding:0;margin:0;}"
    ".b_pag a{padding:2px 6px;}"
    ".bigaud,.bigaud_us,.bigaud_uk,.pos_open,.pos_close,.tg_open,.tg_close,.linkBtn{cursor:pointer;}";

}  // namespace

std::string renderHtml(const WordEntry& entry, const PlatformContext& context) {
    std::string content = stripLegacySentenceFilters(stripLegacyStyleBlocks(entry.wordContent));
    // Android 端显示前会把 qrc:///wordhelper/ 替换为 appassets 域名；桌面端保持 qrc。
    injectAudioPlayers(entry, context, &content);

    std::string html;
    html.reserve(content.size() + 65536);
    html += "<!DOCTYPE html><html><head><meta charset=\"utf-8\">";
    html += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">";
    html += "<title>" + escapeHtml(entry.word) + "</title>";
    // 必应词典样式表：写死在 core 中，不随单词写入数据库。
    html += "<style>";
    html += dictionaryStyleCss();
    html += "</style><style>";
    html += kBaseStyle;
    html += "</style>";
    // 受控交互脚本：写死在 core 中，不随单词写入数据库。
    html += "<script>" + std::string(dictionaryInteractionScript()) + "</script>";
    html += "</head><body><div class=\"contentPadding lwwb-wrap\">";
    html += content;
    html += "</div></body></html>";
    return html;
}

std::string renderErrorHtml(const std::string& word, const std::string& detail) {
    std::string html;
    html.reserve(2048);
    html += "<!DOCTYPE html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\">";
    html += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">";
    html += "<title>查询失败</title>";
    html += "<style>"
            "html,body{margin:0;padding:0;min-height:100%;background:#f6f8fb;}"
            "body{min-height:100vh;box-sizing:border-box;display:flex;align-items:center;"
            "justify-content:center;padding:24px;color:#253241;"
            "font-family:\"Segoe UI\",\"Microsoft YaHei\",\"PingFang SC\",\"Noto Sans CJK SC\","
            "\"Helvetica Neue\",Arial,sans-serif;-webkit-font-smoothing:antialiased;}"
            ".lwwb-error-card{box-sizing:border-box;width:100%;max-width:520px;padding:36px 32px;"
            "background:#fff;border:1px solid #e6ebf2;border-radius:12px;"
            "box-shadow:0 8px 28px rgba(24,54,96,.06);text-align:center;}"
            ".lwwb-error-mark{display:inline-flex;align-items:center;justify-content:center;"
            "width:48px;height:48px;border-radius:50%;background:#fdf0ee;color:#d94f3d;"
            "font-size:26px;font-weight:700;line-height:1;}"
            ".lwwb-error-title{margin:18px 0 8px;font-size:20px;font-weight:600;line-height:1.6;"
            "letter-spacing:.2px;color:#1f2d3d;overflow-wrap:anywhere;}"
            ".lwwb-error-word{color:#c83e2b;font-weight:700;}"
            ".lwwb-error-detail{margin:0;font-size:14px;line-height:1.7;color:#7a8796;"
            "overflow-wrap:anywhere;}"
            "</style></head><body><main class=\"lwwb-error-card\">";
    html += "<div class=\"lwwb-error-mark\" aria-hidden=\"true\">!</div>";
    html += "<h1 class=\"lwwb-error-title\">查询<span class=\"lwwb-error-word\">" +
            escapeHtml(word) + "</span>失败，请确保拼写正确。</h1>";
    if (!detail.empty()) {
        html += "<p class=\"lwwb-error-detail\">" + escapeHtml(detail) + "</p>";
    }
    html += "</main></body></html>";
    return html;
}

}  // namespace WordHelper

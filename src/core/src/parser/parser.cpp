#include "core/parser/parser.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <exception>
#include <string>
#include <utility>
#include <vector>

#include <gumbo.h>
#include <nlohmann/json.hpp>

#include "core/util.h"

namespace WordHelper {
namespace {

using json = nlohmann::json;

const GumboNode* findById(const GumboNode* node, const std::string& id) {
    if (node == nullptr) return nullptr;
    if (node->type == GUMBO_NODE_ELEMENT) {
        const GumboAttribute* attr = gumbo_get_attribute(&node->v.element.attributes, "id");
        if (attr != nullptr && attr->value != nullptr && id == attr->value) return node;
    }
    if (node->type == GUMBO_NODE_ELEMENT || node->type == GUMBO_NODE_DOCUMENT) {
        const GumboVector* children = node->type == GUMBO_NODE_ELEMENT
                                          ? &node->v.element.children
                                          : &node->v.document.children;
        for (size_t i = 0; i < children->length; ++i) {
            const GumboNode* found = findById(static_cast<const GumboNode*>(children->data[i]), id);
            if (found != nullptr) return found;
        }
    }
    return nullptr;
}

bool hasClass(const GumboNode* node, const std::string& className) {
    if (node == nullptr || node->type != GUMBO_NODE_ELEMENT) return false;
    const GumboAttribute* attr = gumbo_get_attribute(&node->v.element.attributes, "class");
    if (attr == nullptr || attr->value == nullptr) return false;
    const std::string classes = attr->value;
    size_t start = 0;
    while (start <= classes.size()) {
        const size_t space = classes.find_first_of(" \t\r\n", start);
        const std::string token = classes.substr(start, space == std::string::npos ? std::string::npos : space - start);
        if (token == className) return true;
        if (space == std::string::npos) break;
        start = space + 1;
    }
    return false;
}

void collectByClass(const GumboNode* node, const std::string& className, std::vector<const GumboNode*>* result) {
    if (node == nullptr) return;
    if (hasClass(node, className)) result->push_back(node);
    if (node->type == GUMBO_NODE_ELEMENT || node->type == GUMBO_NODE_DOCUMENT) {
        const GumboVector* children = node->type == GUMBO_NODE_ELEMENT ? &node->v.element.children : &node->v.document.children;
        for (size_t i = 0; i < children->length; ++i) {
            collectByClass(static_cast<const GumboNode*>(children->data[i]), className, result);
        }
    }
}

std::string nodeText(const GumboNode* node) {
    std::string out;
    if (node == nullptr) return out;
    if (node->type == GUMBO_NODE_TEXT || node->type == GUMBO_NODE_WHITESPACE || node->type == GUMBO_NODE_CDATA) {
        out += node->v.text.text;
        return out;
    }
    if (node->type == GUMBO_NODE_ELEMENT) {
        const GumboTag tag = node->v.element.tag;
        if (tag == GUMBO_TAG_SCRIPT || tag == GUMBO_TAG_STYLE || tag == GUMBO_TAG_NOSCRIPT) return out;
        if (tag == GUMBO_TAG_BR) return "\n";
    }
    if (node->type == GUMBO_NODE_ELEMENT || node->type == GUMBO_NODE_DOCUMENT) {
        const GumboVector* children = node->type == GUMBO_NODE_ELEMENT ? &node->v.element.children : &node->v.document.children;
        for (size_t i = 0; i < children->length; ++i) out += nodeText(static_cast<const GumboNode*>(children->data[i]));
    }
    return out;
}

std::string normalizeText(const std::string& text) {
    std::string out;
    bool pendingSpace = false;
    bool pendingNl = false;
    const std::string nbsp = "\xC2\xA0";
    for (size_t i = 0; i < text.size();) {
        if (text.compare(i, nbsp.size(), nbsp) == 0) { i += nbsp.size(); pendingSpace = true; continue; }
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == '\r' || c == '\n') { ++i; pendingNl = true; pendingSpace = false; continue; }
        if (c == ' ' || c == '\t' || c == '\f') { ++i; pendingSpace = true; continue; }
        if (pendingNl && !out.empty()) out += '\n';
        else if (pendingSpace && !out.empty()) out += ' ';
        pendingNl = false; pendingSpace = false;
        out += text[i++];
    }
    // collapse spaces around newlines
    std::string out2;
    for (size_t i = 0; i < out.size(); ++i) {
        if (out[i] == '\n') {
            while (!out2.empty() && out2.back() == ' ') out2.pop_back();
            out2.push_back('\n');
            while (i + 1 < out.size() && out[i + 1] == ' ') ++i;
        } else out2.push_back(out[i]);
    }
    return trim(out2);
}

const GumboAttribute* findAttr(const GumboNode* node, const char* name) {
    if (node == nullptr || node->type != GUMBO_NODE_ELEMENT) return nullptr;
    return gumbo_get_attribute(&node->v.element.attributes, name);
}

std::string attrValue(const GumboNode* node, const char* name) {
    const GumboAttribute* attr = findAttr(node, name);
    return (attr != nullptr && attr->value != nullptr) ? attr->value : "";
}

void collectFirstByTag(const GumboNode* node, GumboTag tag, const GumboNode** result) {
    if (node == nullptr || *result != nullptr) return;
    if (node->type == GUMBO_NODE_ELEMENT && node->v.element.tag == tag) { *result = node; return; }
    if (node->type == GUMBO_NODE_ELEMENT || node->type == GUMBO_NODE_DOCUMENT) {
        const GumboVector* children = node->type == GUMBO_NODE_ELEMENT ? &node->v.element.children : &node->v.document.children;
        for (size_t i = 0; i < children->length; ++i) {
            collectFirstByTag(static_cast<const GumboNode*>(children->data[i]), tag, result);
            if (*result != nullptr) return;
        }
    }
}

std::string htmlEscape(const std::string& text) {
    std::string out;
    for (char c : text) {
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

bool isBingDictSearch(const std::string& url) {
    return url.find("/dict/search?") != std::string::npos || url.find("bing.com/dict/search?") != std::string::npos;
}

std::string extractQueryWord(const std::string& url) {
    const std::string key = "q=";
    size_t pos = url.find(key);
    if (pos == std::string::npos) return {};
    pos += key.size();
    size_t end = url.find('&', pos);
    std::string raw = url.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
    // minimal decode for + and %XX
    std::string out;
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '+') out.push_back(' ');
        else if (raw[i] == '%' && i + 2 < raw.size()) {
            auto hex = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return 10 + c - 'a';
                if (c >= 'A' && c <= 'F') return 10 + c - 'A';
                return -1;
            };
            int hi = hex(raw[i + 1]), lo = hex(raw[i + 2]);
            if (hi >= 0 && lo >= 0) { out.push_back(static_cast<char>((hi << 4) | lo)); i += 2; }
            else out.push_back(raw[i]);
        } else out.push_back(raw[i]);
    }
    return trim(out);
}

std::string rewriteImageSrc(const std::string& src) {
    if (src.find("sELsmGMx14tjWB0Mgm6l_mYUXlk.png") != std::string::npos) return "qrc:///wordhelper/arrow.png";
    if (src.find("AtARG30j112F-dQHQsDT2Z12JkI.png") != std::string::npos) return "qrc:///wordhelper/arrow_border.png";
    if (src.find("UcDv6OGKscUZY3PngG0O-W7gfbo.png") != std::string::npos) return "qrc:///wordhelper/phonetic.png";
    return {}; // drop unknown remote image
}

// 必应样例区（Sample Sentence）的“例句筛选”控件：筛选面板 #filter 与展开/收起按钮
// #filshow / #filhide。应用只需要例句列表本身，整块丢弃（含子节点）。
bool isSentenceFilterNode(const GumboNode* node) {
    if (node == nullptr || node->type != GUMBO_NODE_ELEMENT) return false;
    const std::string id = attrValue(node, "id");
    return id == "filter" || id == "filshow" || id == "filhide";
}

bool isSentenceMediaNode(const GumboNode* node) {
    if (node == nullptr || node->type != GUMBO_NODE_ELEMENT) return false;
    const GumboTag tag = node->v.element.tag;
    if (tag == GUMBO_TAG_AUDIO || tag == GUMBO_TAG_VIDEO || tag == GUMBO_TAG_SOURCE) return true;
    // 常见句子音频/媒体按钮容器
    const std::string cls = attrValue(node, "class");
    if (cls.find("mm_div") != std::string::npos || cls.find("se_mm") != std::string::npos ||
        cls.find("bigaud_s") != std::string::npos) return true;
    return false;
}

std::string serializeNode(const GumboNode* node);

std::string serializeChildren(const GumboNode* node) {
    std::string out;
    if (node == nullptr || (node->type != GUMBO_NODE_ELEMENT && node->type != GUMBO_NODE_DOCUMENT)) return out;
    const GumboVector* children = node->type == GUMBO_NODE_ELEMENT ? &node->v.element.children : &node->v.document.children;
    for (size_t i = 0; i < children->length; ++i) out += serializeNode(static_cast<const GumboNode*>(children->data[i]));
    return out;
}

std::string serializeNode(const GumboNode* node) {
    if (node == nullptr) return {};
    if (node->type == GUMBO_NODE_TEXT || node->type == GUMBO_NODE_WHITESPACE) {
        return htmlEscape(node->v.text.text);
    }
    if (node->type != GUMBO_NODE_ELEMENT) return {};
    const GumboElement& el = node->v.element;
    const GumboTag tag = el.tag;

    if (tag == GUMBO_TAG_SCRIPT || tag == GUMBO_TAG_STYLE || tag == GUMBO_TAG_NOSCRIPT ||
        tag == GUMBO_TAG_IFRAME || tag == GUMBO_TAG_OBJECT || tag == GUMBO_TAG_EMBED ||
        tag == GUMBO_TAG_FORM || tag == GUMBO_TAG_INPUT || tag == GUMBO_TAG_BUTTON ||
        tag == GUMBO_TAG_SELECT || tag == GUMBO_TAG_TEXTAREA || tag == GUMBO_TAG_META ||
        tag == GUMBO_TAG_LINK || tag == GUMBO_TAG_BASE) {
        // 保留 button? no, form controls not needed; but some buttons are div/a in bing. real <button> rare.
        return {};
    }
    if (isSentenceMediaNode(node)) return {};
    if (isSentenceFilterNode(node)) return {};

    // Drop sentence media icons/images inside sentence area by class hints
    const std::string cls = attrValue(node, "class");
    if (cls.find("se_lis") != std::string::npos) {
        // keep but children will be filtered (audio/video tags removed)
    }

    if (tag == GUMBO_TAG_IMG) {
        const std::string src = attrValue(node, "src");
        const std::string rewritten = rewriteImageSrc(src);
        if (rewritten.empty()) return {};
        std::string alt = attrValue(node, "alt");
        std::string klass = attrValue(node, "class");
        std::string out = "<img src=\"" + htmlEscape(rewritten) + "\"";
        if (!alt.empty()) out += " alt=\"" + htmlEscape(alt) + "\"";
        if (!klass.empty()) out += " class=\"" + htmlEscape(klass) + "\"";
        out += ">";
        return out;
    }

    // tag name
    const char* tagName = gumbo_normalized_tagname(tag);
    std::string name = (tagName != nullptr && tagName[0] != '\0') ? tagName : "div";
    // gumbo may return "" for unknown; fallback
    if (name.empty()) name = "span";

    std::string out = "<" + name;
    // copy safe attributes
    const GumboVector* attrs = &el.attributes;
    bool hasHref = false;
    std::string href;
    for (size_t i = 0; i < attrs->length; ++i) {
        const GumboAttribute* a = static_cast<const GumboAttribute*>(attrs->data[i]);
        if (a == nullptr || a->name == nullptr) continue;
        std::string an = a->name;
        std::string av = a->value != nullptr ? a->value : "";
        std::string lower = toLowerAscii(an);
        if (lower.rfind("on", 0) == 0) continue; // drop inline events
        if (lower == "href") { hasHref = true; href = av; continue; }
        if (lower == "src" || lower == "action") continue;
        if (lower == "style") {
            // keep style but drop url(...) / expression(...)
            std::string sv = av;
            std::string sl = toLowerAscii(sv);
            if (sl.find("url(") != std::string::npos || sl.find("expression(") != std::string::npos) continue;
            out += " style=\"" + htmlEscape(sv) + "\"";
            continue;
        }
        // 仅保留词头美/英音标按钮的音频地址；例句音频控件不保留
        if (lower == "data-mp3link") {
            const std::string id = attrValue(node, "id");
            if (id == "bigaud_us" || id == "bigaud_uk") {
                out += " data-mp3link=\"" + htmlEscape(av) + "\"";
            }
            continue;
        }
        // keep data-*, id, class, aria-*, title, role, lang, name, value-ish display attrs
        if (lower == "id" || lower == "class" || lower == "title" || lower == "role" ||
            lower == "lang" || lower == "aria-label" || lower == "aria-hidden" ||
            lower.rfind("data-", 0) == 0) {
            out += " " + lower + "=\"" + htmlEscape(av) + "\"";
        }
    }

    if (tag == GUMBO_TAG_A) {
        if (hasHref && isBingDictSearch(href)) {
            const std::string w = extractQueryWord(href);
            if (!w.empty()) out += " href=\"wordhelper://lookup?word=" + urlEncode(w) + "\"";
            else out += " href=\"#\"";
        } else if (hasHref && toLowerAscii(trim(href)).rfind("javascript:", 0) == 0) {
            // 页面原有交互入口（换页/折叠/展开/发音），由注入脚本接管
            out += " href=\"#\"";
        } else {
            // 外链不跳转
            out += " href=\"#\" data-lwwb-external=\"1\"";
        }
    }

    // audio for phonetic playback: keep but rewrite src later? source may be absent.
    if (tag == GUMBO_TAG_AUDIO) {
        // should have been filtered as sentence media only in sentenceSeg; but be safe: drop.
        return {};
    }

    out += ">";
    // void-ish
    if (tag == GUMBO_TAG_BR || tag == GUMBO_TAG_HR) return out;
    out += serializeChildren(node);
    out += "</" + name + ">";
    return out;
}

std::string extractWordContent(const GumboNode* root) {
    const GumboNode* content = nullptr;
    std::vector<const GumboNode*> nodes;
    // 设计要求：提取 class="bd_result_full contentPadding" 的内容块。
    collectByClass(root, "contentPadding", &nodes);
    for (const GumboNode* n : nodes) {
        if (hasClass(n, "bd_result_full")) { content = n; break; }
    }
    if (content == nullptr) {
        nodes.clear();
        collectByClass(root, "qdef", &nodes);
        if (!nodes.empty()) content = nodes[0];
    }
    if (content == nullptr) {
        nodes.clear();
        collectByClass(root, "lf_area", &nodes);
        if (!nodes.empty()) content = nodes[0];
    }
    if (content == nullptr) return {};
    // 只缓存内容块本身：样式表与交互脚本对所有单词通用，写死在 core 中（core/render），
    // 不随单词写入数据库，避免每个单词重复存一份几十 KB 的 CSS。
    return serializeChildren(content);
}

void parsePhonetics(const GumboNode* root, const std::string& word, ParsedPage* page) {
    struct Item { const char* name; const char* textClass; const char* audioId; } items[] = {
        {"US", "hd_prUS", "bigaud_us"}, {"UK", "hd_pr", "bigaud_uk"}};
    json obj = json::object();
    for (const auto& it : items) {
        std::vector<const GumboNode*> texts;
        collectByClass(root, it.textClass, &texts);
        if (texts.empty()) continue;
        std::string text = normalizeText(nodeText(texts[0]));
        if (text.empty()) continue;
        const GumboNode* audio = findById(root, it.audioId);
        std::string url = attrValue(audio, "data-mp3link");
        Phonetic p;
        p.name = it.name;
        p.text = text;
        p.file = word + "_" + it.name + ".mp3";
        p.url = url;
        page->phonetics.push_back(p);
        obj[it.name] = {{"text", p.text}, {"file", p.file}, {"url", p.url}};
    }
    page->phoneticJson = obj.empty() ? "{}" : obj.dump();
}

std::string joinTexts(const std::vector<std::string>& parts) {
    std::string out;
    for (const auto& p : parts) {
        const std::string t = trim(p);
        if (t.empty()) continue;
        if (!out.empty()) out += " ";
        out += t;
    }
    return out;
}

void appendDefinitionItems(const GumboNode* root, const char* rootId, const char* key, bool isEe, json* out) {
    const GumboNode* container = findById(root, rootId);
    if (container == nullptr) return;
    std::vector<const GumboNode*> rows;
    collectByClass(container, "def_row", &rows);
    // 过滤出直接属于该 container 的 def_row? collectByClass 会递归，够用；但 homoid/crossid/webid 各自独立。
    json arr = json::array();
    // 需要按 pos 分组：找到包含 pos 的行结构。常见：tr.def_row 下 td>div.pos 或 div.pos.pos1
    // 在 crossid/homoid: <tr class="def_row df_div1"><td><div class="pos pos1">..</div></td><td><div class="def_fl"> <div class="de_li1 de_li3">...
    // 在 authid: more complex (li_pos/div.pos and de_seg rows). We'll handle separately.
    (void)isEe; (void)key;
    for (const GumboNode* row : rows) {
        // get pos
        std::vector<const GumboNode*> poses;
        collectByClass(row, "pos", &poses);
        std::string pos;
        if (!poses.empty()) pos = normalizeText(nodeText(poses[0]));
        // collect definition blocks
        std::vector<const GumboNode*> defs;
        collectByClass(row, "def_fl", &defs);
        if (defs.empty()) defs.push_back(row);
        for (const GumboNode* defFl : defs) {
            std::vector<const GumboNode*> items;
            collectByClass(defFl, "df_cr_w", &items);
            if (!items.empty()) {
                for (const GumboNode* itn : items) {
                    std::string text = normalizeText(nodeText(itn));
                    if (text.empty()) continue;
                    json item = json::object();
                    if (!pos.empty()) item["pos"] = pos;
                    if (isEe) {
                        item["ee"] = text;
                    } else {
                        item["ec"] = json::array({text});
                    }
                    arr.push_back(item);
                }
                continue;
            }
            // webdef: p1-1 b_regtxt / p1-11
            std::vector<const GumboNode*> webDefs;
            collectByClass(defFl, "p1-1", &webDefs);
            for (const GumboNode* itn : webDefs) {
                std::string text = normalizeText(nodeText(itn));
                if (text.empty()) continue;
                json item = json::object();
                if (!pos.empty()) item["pos"] = pos;
                item["ec"] = json::array({text});
                arr.push_back(item);
            }
        }
    }
    if (!arr.empty()) (*out)[key] = arr;
}

std::vector<std::string> splitMeaningText(const std::string& text) {
    std::vector<std::string> out;
    std::string current;
    int paren = 0;
    int bracket = 0;
    auto flush = [&]() {
        const std::string t = trim(current);
        if (!t.empty()) out.push_back(t);
        current.clear();
    };
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (text.compare(i, std::string("（").size(), "（") == 0) { ++paren; current += "（"; i += std::string("（").size() - 1; continue; }
        if (text.compare(i, std::string("）").size(), "）") == 0) { if (paren > 0) --paren; current += "）"; i += std::string("）").size() - 1; continue; }
        if (text.compare(i, std::string("【").size(), "【") == 0) { ++bracket; current += "【"; i += std::string("【").size() - 1; continue; }
        if (text.compare(i, std::string("】").size(), "】") == 0) { if (bracket > 0) --bracket; current += "】"; i += std::string("】").size() - 1; continue; }
        if (c == '(') { ++paren; current.push_back(static_cast<char>(c)); continue; }
        if (c == ')') { if (paren > 0) --paren; current.push_back(static_cast<char>(c)); continue; }
        if (c == '[') { ++bracket; current.push_back(static_cast<char>(c)); continue; }
        if (c == ']') { if (bracket > 0) --bracket; current.push_back(static_cast<char>(c)); continue; }
        const bool isSemi = (c == ';') || (text.compare(i, std::string("；").size(), "；") == 0);
        if (isSemi && paren == 0 && bracket == 0) {
            flush();
            if (c != ';') i += std::string("；").size() - 1;
            continue;
        }
        current.push_back(static_cast<char>(c));
    }
    flush();
    if (out.empty() && !trim(text).empty()) out.push_back(trim(text));
    return out;
}

json splitEcTexts(const std::vector<std::string>& parts) {
    json arr = json::array();
    for (const auto& part : parts) {
        for (const auto& s : splitMeaningText(part)) arr.push_back(s);
    }
    return arr;
}

void parseAdvancedEc(const GumboNode* root, json* out) {
    const GumboNode* container = findById(root, "authid");
    if (container == nullptr) return;
    std::vector<const GumboNode*> segs;
    collectByClass(container, "each_seg", &segs);
    if (segs.empty()) segs.push_back(container);
    json arr = json::array();
    for (const GumboNode* seg : segs) {
        // 结构：.each_seg > .li_pos(.pos) + .de_seg > table > tr.def_row(.bil 中文 / .val 英文)
        std::vector<const GumboNode*> poses;
        collectByClass(seg, "pos", &poses);
        std::string pos;
        if (!poses.empty()) pos = normalizeText(nodeText(poses[0]));

        std::vector<const GumboNode*> rows;
        collectByClass(seg, "def_row", &rows);
        for (const GumboNode* row : rows) {
            std::vector<const GumboNode*> bils;
            std::vector<const GumboNode*> vals;
            collectByClass(row, "bil", &bils);
            collectByClass(row, "val", &vals);
            std::vector<std::string> ecParts;
            std::string ee;
            // Advanced E-C：.bil 为中文释义，.val 为英文解释；纯文本供复习出题。
            for (const GumboNode* n : bils) {
                const std::string t = normalizeText(nodeText(n));
                if (!t.empty()) ecParts.push_back(t);
            }
            for (const GumboNode* n : vals) {
                const std::string t = normalizeText(nodeText(n));
                if (!t.empty()) {
                    if (!ee.empty()) ee += " ";
                    ee += t;
                }
            }
            const json ecArr = splitEcTexts(ecParts);
            if (ee.empty() && ecArr.empty()) continue;
            json item = json::object();
            if (!pos.empty()) item["pos"] = pos;
            if (!ecArr.empty()) item["ec"] = ecArr;
            if (!ee.empty()) item["ee"] = ee;
            arr.push_back(item);
        }
    }
    if (!arr.empty()) (*out)["AdvancedEC"] = arr;
}

std::string buildDefinitionsJson(const GumboNode* root) {
    json out = json::object();
    parseAdvancedEc(root, &out);
    appendDefinitionItems(root, "crossid", "EC", false, &out);
    appendDefinitionItems(root, "homoid", "EE", true, &out);
    // WebDefinition only when English-Chinese definitions missing
    const bool hasEc = (out.contains("AdvancedEC") && !out["AdvancedEC"].empty()) || (out.contains("EC") && !out["EC"].empty());
    if (!hasEc) {
        appendDefinitionItems(root, "webid", "WebDefinition", false, &out);
    }
    return out.empty() ? "{}" : out.dump();
}

// 收集分页链接里的 offset（含 data-nextoffset），供网络层按页抓取例句。
void collectOffsets(const GumboNode* node, std::vector<int>* offsets) {
    if (node == nullptr) return;
    if (node->type == GUMBO_NODE_ELEMENT) {
        for (const char* name : {"data-offset", "data-nextoffset"}) {
            const std::string value = trim(attrValue(node, name));
            if (value.empty()) continue;
            bool digitsOnly = true;
            for (char c : value) {
                if (c < '0' || c > '9') { digitsOnly = false; break; }
            }
            if (!digitsOnly) continue;
            try {
                const int offset = std::stoi(value);
                if (offset > 0) offsets->push_back(offset);
            } catch (const std::exception&) {
            }
        }
    }
    if (node->type == GUMBO_NODE_ELEMENT || node->type == GUMBO_NODE_DOCUMENT) {
        const GumboVector* children = node->type == GUMBO_NODE_ELEMENT
                                          ? &node->v.element.children
                                          : &node->v.document.children;
        for (size_t i = 0; i < children->length; ++i) {
            collectOffsets(static_cast<const GumboNode*>(children->data[i]), offsets);
        }
    }
}

// 找到与 content[openPos] 处 <div> 配对的 </div> 起始位置；结构不完整返回 npos。
size_t findMatchingDivClose(const std::string& content, size_t openPos) {
    int depth = 0;
    size_t cursor = openPos;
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
                    if (tagEnd != std::string::npos && content[tagEnd - 1] != '/') ++depth;
                }
            }
            cursor = after;
            continue;
        }
        --depth;
        if (depth <= 0) return close;
        cursor = close + 6;
    }
    return std::string::npos;
}

}  // namespace

std::vector<int> extractSentenceOffsets(const std::string& content) {
    std::vector<int> offsets;
    if (content.empty()) return offsets;
    const std::string wrapped = "<html><body>" + content + "</body></html>";
    GumboOutput* output = gumbo_parse(wrapped.c_str());
    if (output == nullptr || output->root == nullptr) {
        if (output) gumbo_destroy_output(&kGumboDefaultOptions, output);
        return offsets;
    }
    collectOffsets(output->root, &offsets);
    gumbo_destroy_output(&kGumboDefaultOptions, output);
    std::sort(offsets.begin(), offsets.end());
    offsets.erase(std::unique(offsets.begin(), offsets.end()), offsets.end());
    return offsets;
}

std::string rewriteSentenceFragment(const std::string& fragment) {
    if (fragment.empty()) return {};
    // 必应分页接口只返回例句片段；若误取到完整页面或错误页则跳过，避免重复嵌入整页内容。
    const std::string lower = toLowerAscii(fragment);
    if (lower.find("<html") != std::string::npos || lower.find("<body") != std::string::npos ||
        lower.find("<head") != std::string::npos || fragment.find("class=\"se_li\"") == std::string::npos) {
        return {};
    }
    const std::string wrapped = "<html><body>" + fragment + "</body></html>";
    GumboOutput* output = gumbo_parse(wrapped.c_str());
    if (output == nullptr || output->root == nullptr) {
        if (output) gumbo_destroy_output(&kGumboDefaultOptions, output);
        return {};
    }
    // 分页接口同时返回了重复的分页条（含 #next_link 与 data-offset），
    // 只保留 .se_li 例句行，避免重复分页控件干扰宿主页面的换页交互。
    std::vector<const GumboNode*> items;
    collectByClass(output->root, "se_li", &items);
    std::string out;
    for (const GumboNode* item : items) out += serializeNode(item);
    gumbo_destroy_output(&kGumboDefaultOptions, output);
    return out;
}

std::string mergeSentencePages(const std::string& content,
                               const std::vector<std::pair<int, std::string>>& pages) {
    if (content.empty() || pages.empty()) return content;
    // 按 offset 去重并排序，跳过空片段
    std::vector<std::pair<int, std::string>> sorted;
    for (const auto& item : pages) {
        if (item.first <= 0 || item.second.empty()) continue;
        sorted.push_back(item);
    }
    if (sorted.empty()) return content;
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const std::pair<int, std::string>& a, const std::pair<int, std::string>& b) {
                         return a.first < b.first;
                     });
    sorted.erase(std::unique(sorted.begin(), sorted.end(),
                             [](const std::pair<int, std::string>& a, const std::pair<int, std::string>& b) {
                                 return a.first == b.first;
                             }),
                 sorted.end());

    std::string extra;
    for (const auto& item : sorted) {
        extra += "<div class=\"lwwb-sen-page\" data-page-offset=\"" + std::to_string(item.first) +
                 "\" style=\"display:none\">" + item.second + "</div>";
    }

    const size_t marker = content.find("id=\"sentenceSeg\"");
    if (marker != std::string::npos) {
        const size_t open = content.rfind("<div", marker);
        const size_t openEnd = content.find('>', marker);
        if (open != std::string::npos && openEnd != std::string::npos && openEnd > marker) {
            const size_t close = findMatchingDivClose(content, open);
            if (close != std::string::npos) {
                // 必应的分页条 (.b_pag) 位于 #sentenceSeg 内部，把后续页插到分页条之前
                size_t insertAt = close;
                const size_t pag = content.find("class=\"b_pag", openEnd);
                if (pag != std::string::npos && pag < close) {
                    const size_t pagOpen = content.rfind("<div", pag);
                    if (pagOpen != std::string::npos && pagOpen > openEnd) insertAt = pagOpen;
                }
                std::string out = content;
                out.insert(insertAt, extra);
                return out;
            }
        }
    }
    return content + extra;
}

ParsedPage parseBingDictHtml(const std::string& html) {
    ParsedPage page;
    if (html.empty()) {
        page.error = "HTML 为空";
        return page;
    }
    GumboOutput* output = gumbo_parse(html.c_str());
    if (output == nullptr || output->root == nullptr) {
        page.error = "HTML 解析失败";
        if (output) gumbo_destroy_output(&kGumboDefaultOptions, output);
        return page;
    }
    const GumboNode* root = output->root;

    const GumboNode* headword = findById(root, "headword");
    const GumboNode* heading = nullptr;
    collectFirstByTag(headword, GUMBO_TAG_H1, &heading);
    page.word = normalizeWord(trim(nodeText(heading)));
    if (page.word.empty()) {
        // fallback
        page.word = normalizeWord(trim(nodeText(headword)));
    }

    parsePhonetics(root, page.word, &page);
    page.definitionsJson = buildDefinitionsJson(root);
    page.wordContent = extractWordContent(root);

    page.valid = !page.word.empty() && (!page.wordContent.empty() || !page.phoneticJson.empty() || page.definitionsJson != "{}");
    if (!page.valid && page.error.empty()) page.error = "未找到词头或词典内容";

    gumbo_destroy_output(&kGumboDefaultOptions, output);
    return page;
}

}  // namespace WordHelper


#include "core/parser/parser.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include <gumbo.h>

#include "core/render/sanitizer.h"
#include "core/util.h"

namespace WordHelper {
namespace {

const GumboNode* findById(const GumboNode* node, const std::string& id) {
    if (node == nullptr) {
        return nullptr;
    }
    if (node->type == GUMBO_NODE_ELEMENT) {
        const GumboAttribute* attr = gumbo_get_attribute(&node->v.element.attributes, "id");
        if (attr != nullptr && attr->value != nullptr && id == attr->value) {
            return node;
        }
    }
    if (node->type == GUMBO_NODE_ELEMENT || node->type == GUMBO_NODE_DOCUMENT) {
        const GumboVector* children = node->type == GUMBO_NODE_ELEMENT
                                          ? &node->v.element.children
                                          : &node->v.document.children;
        for (size_t i = 0; i < children->length; ++i) {
            const GumboNode* found = findById(
                static_cast<const GumboNode*>(children->data[i]), id);
            if (found != nullptr) {
                return found;
            }
        }
    }
    return nullptr;
}

bool hasClass(const GumboNode* node, const std::string& className) {
    if (node == nullptr || node->type != GUMBO_NODE_ELEMENT) {
        return false;
    }
    const GumboAttribute* attr = gumbo_get_attribute(&node->v.element.attributes, "class");
    if (attr == nullptr || attr->value == nullptr) {
        return false;
    }
    const std::string classes = attr->value;
    size_t start = 0;
    while (start <= classes.size()) {
        const size_t space = classes.find_first_of(" \t\r\n", start);
        const std::string token = classes.substr(
            start, space == std::string::npos ? std::string::npos : space - start);
        if (token == className) {
            return true;
        }
        if (space == std::string::npos) {
            break;
        }
        start = space + 1;
    }
    return false;
}

void collectByClass(const GumboNode* node, const std::string& className,
                    std::vector<const GumboNode*>* result) {
    if (node == nullptr) {
        return;
    }
    if (hasClass(node, className)) {
        result->push_back(node);
    }
    if (node->type == GUMBO_NODE_ELEMENT || node->type == GUMBO_NODE_DOCUMENT) {
        const GumboVector* children = node->type == GUMBO_NODE_ELEMENT
                                          ? &node->v.element.children
                                          : &node->v.document.children;
        for (size_t i = 0; i < children->length; ++i) {
            collectByClass(static_cast<const GumboNode*>(children->data[i]), className, result);
        }
    }
}

void collectFirstByTag(const GumboNode* node, GumboTag tag, const GumboNode** result) {
    if (node == nullptr || *result != nullptr) {
        return;
    }
    if (node->type == GUMBO_NODE_ELEMENT && node->v.element.tag == tag) {
        *result = node;
        return;
    }
    if (node->type == GUMBO_NODE_ELEMENT || node->type == GUMBO_NODE_DOCUMENT) {
        const GumboVector* children = node->type == GUMBO_NODE_ELEMENT
                                          ? &node->v.element.children
                                          : &node->v.document.children;
        for (size_t i = 0; i < children->length; ++i) {
            collectFirstByTag(static_cast<const GumboNode*>(children->data[i]), tag, result);
            if (*result != nullptr) {
                return;
            }
        }
    }
}

std::string nodeText(const GumboNode* node) {
    std::string out;
    if (node == nullptr) {
        return out;
    }
    if (node->type == GUMBO_NODE_TEXT || node->type == GUMBO_NODE_WHITESPACE ||
        node->type == GUMBO_NODE_CDATA) {
        out += node->v.text.text;
        return out;
    }
    if (node->type == GUMBO_NODE_ELEMENT || node->type == GUMBO_NODE_DOCUMENT) {
        const GumboVector* children = node->type == GUMBO_NODE_ELEMENT
                                          ? &node->v.element.children
                                          : &node->v.document.children;
        for (size_t i = 0; i < children->length; ++i) {
            out += nodeText(static_cast<const GumboNode*>(children->data[i]));
        }
    }
    return out;
}

size_t startOffset(const GumboNode* node) {
    if (node == nullptr) {
        return 0;
    }
    if (node->type == GUMBO_NODE_ELEMENT) {
        return node->v.element.start_pos.offset;
    }
    if (node->type == GUMBO_NODE_TEXT || node->type == GUMBO_NODE_WHITESPACE ||
        node->type == GUMBO_NODE_CDATA) {
        return node->v.text.start_pos.offset;
    }
    return 0;
}

size_t endOffset(const GumboNode* node) {
    if (node == nullptr) {
        return 0;
    }
    if (node->type == GUMBO_NODE_ELEMENT) {
        return node->v.element.end_pos.offset;  // 结束标签起始位置
    }
    if (node->type == GUMBO_NODE_TEXT || node->type == GUMBO_NODE_WHITESPACE ||
        node->type == GUMBO_NODE_CDATA) {
        const GumboStringPiece& original = node->v.text.original_text;
        if (original.data != nullptr && original.length > 0) {
            return startOffset(node) + original.length;
        }
        return startOffset(node) + std::strlen(node->v.text.text);
    }
    return 0;
}

// 取元素内部原始 HTML 的字节区间，再交给统一白名单过滤器清洗。
std::string innerHtml(const std::string& source, const GumboNode* element) {
    if (element == nullptr || element->type != GUMBO_NODE_ELEMENT) {
        return {};
    }
    const GumboVector* children = &element->v.element.children;
    if (children->length == 0) {
        return {};
    }
    const GumboNode* first = static_cast<const GumboNode*>(children->data[0]);
    const GumboNode* last =
        static_cast<const GumboNode*>(children->data[children->length - 1]);
    const size_t begin = startOffset(first);
    const size_t end = endOffset(last);
    if (begin >= end || end > source.size()) {
        return {};
    }
    return source.substr(begin, end - begin);
}

std::string phoneticText(const GumboNode* node) {
    if (node == nullptr) {
        return {};
    }
    const std::string text = trim(nodeText(node));
    const size_t open = text.find('[');
    const size_t close = text.find(']', open == std::string::npos ? 0 : open + 1);
    if (open == std::string::npos || close == std::string::npos || close <= open) {
        return {};
    }
    return trim(text.substr(open + 1, close - open - 1));
}

std::string audioLink(const GumboNode* node) {
    if (node == nullptr || node->type != GUMBO_NODE_ELEMENT) {
        return {};
    }
    const GumboAttribute* attr =
        gumbo_get_attribute(&node->v.element.attributes, "data-mp3link");
    return attr != nullptr && attr->value != nullptr ? attr->value : "";
}

void appendPhonetic(ParsedPage* page, const std::string& name, const GumboNode* textNode,
                    const GumboNode* audioNode) {
    const std::string phonetic = phoneticText(textNode);
    if (phonetic.empty()) {
        return;
    }
    Phonetic item;
    item.name = name;
    item.phonetic = phonetic;
    item.file = audioLink(audioNode);
    page->phonetics.push_back(item);
}

// 标签页 id → 内容区 id；必应不同词条可能缺少其中某些标签页。
const char* contentIdForTab(const std::string& tabId) {
    if (tabId == "authtabid") return "authid";
    if (tabId == "crosstabid") return "crossid";
    if (tabId == "homotabid") return "homoid";
    if (tabId == "webtabid") return "webid";
    return nullptr;
}

void parseDefinitions(const std::string& html, const GumboNode* root, ParsedPage* page) {
    std::vector<const GumboNode*> tabBars;
    collectByClass(root, "tb_div", &tabBars);
    // 页面中可能存在多组 tb_div（广告/相关词条），逐个尝试并按内容 id 去重。
    std::vector<std::string> seen;
    for (const GumboNode* tabBar : tabBars) {
        const GumboVector* children = &tabBar->v.element.children;
        for (size_t i = 0; i < children->length; ++i) {
            const GumboNode* child = static_cast<const GumboNode*>(children->data[i]);
            if (child->type != GUMBO_NODE_ELEMENT || child->v.element.tag != GUMBO_TAG_A) {
                continue;
            }
            const GumboAttribute* label =
                gumbo_get_attribute(&child->v.element.attributes, "aria-label");
            const GumboAttribute* id =
                gumbo_get_attribute(&child->v.element.attributes, "id");
            if (label == nullptr || label->value == nullptr || id == nullptr ||
                id->value == nullptr) {
                continue;
            }
            const char* contentId = contentIdForTab(id->value);
            if (contentId == nullptr) {
                continue;
            }
            if (std::find(seen.begin(), seen.end(), contentId) != seen.end()) {
                continue;
            }
            const GumboNode* content = findById(root, contentId);
            const std::string fragment = sanitizeHtmlFragment(innerHtml(html, content));
            if (fragment.empty()) {
                continue;
            }
            seen.push_back(contentId);
            Definition definition;
            definition.name = label->value;
            definition.definition = fragment;
            page->definitions.push_back(definition);
        }
    }
}

// 形态名统一以英文冒号结尾（页面里可能使用全角冒号）。
std::string formName(const std::string& text) {
    std::string name = trim(text);
    // 全角冒号是 UTF-8 三字节，不能按单个 char 比较。
    const std::string fullWidthColon = "\xEF\xBC\x9A";
    if (name.size() >= fullWidthColon.size() &&
        name.compare(name.size() - fullWidthColon.size(), fullWidthColon.size(),
                     fullWidthColon) == 0) {
        name.replace(name.size() - fullWidthColon.size(), fullWidthColon.size(), ":");
    }
    if (!name.empty() && name.back() != ':') {
        name += ':';
    }
    return name;
}

// hd_if 中依次出现“形态名 span + 对应单词 a”，成对提取为 form 列表。
void parseForms(const GumboNode* root, ParsedPage* page) {
    std::vector<const GumboNode*> blocks;
    collectByClass(root, "hd_if", &blocks);
    for (const GumboNode* block : blocks) {
        if (block->type != GUMBO_NODE_ELEMENT) {
            continue;
        }
        std::vector<WordForm> forms;
        std::string pendingName;
        const GumboVector* children = &block->v.element.children;
        for (size_t i = 0; i < children->length; ++i) {
            const GumboNode* child = static_cast<const GumboNode*>(children->data[i]);
            if (child->type != GUMBO_NODE_ELEMENT) {
                continue;
            }
            if (child->v.element.tag == GUMBO_TAG_SPAN && hasClass(child, "b_primtxt")) {
                pendingName = formName(nodeText(child));
            } else if (child->v.element.tag == GUMBO_TAG_A && !pendingName.empty()) {
                WordForm form;
                form.name = pendingName;
                form.word = trim(nodeText(child));
                pendingName.clear();
                if (!form.word.empty()) {
                    forms.push_back(form);
                }
            }
        }
        if (!forms.empty()) {
            page->forms = std::move(forms);
            return;
        }
    }
}

// synoid/antoid/colid 的内容区直接存经过白名单过滤的 HTML 片段。
std::string sectionHtml(const std::string& html, const GumboNode* root,
                        const std::string& id) {
    const GumboNode* container = findById(root, id);
    return sanitizeHtmlFragment(innerHtml(html, container));
}

void parseExamples(const std::string& html, const GumboNode* root, ParsedPage* page) {
    const GumboNode* container = findById(root, "sentenceSeg");
    if (container == nullptr) {
        return;
    }
    std::vector<const GumboNode*> items;
    collectByClass(container, "se_li", &items);
    std::string result = "<ul>";
    for (const GumboNode* item : items) {
        std::vector<const GumboNode*> english;
        std::vector<const GumboNode*> chinese;
        collectByClass(item, "sen_en", &english);
        collectByClass(item, "sen_cn", &chinese);
        if (english.empty() && chinese.empty()) {
            continue;
        }
        const std::string en =
            english.empty() ? "" : sanitizeHtmlFragment(innerHtml(html, english[0]));
        const std::string cn =
            chinese.empty() ? "" : sanitizeHtmlFragment(innerHtml(html, chinese[0]));
        result += "<li>";
        if (!en.empty()) {
            result += "<div>" + en + "</div>";
        }
        if (!cn.empty()) {
            result += "<div>" + cn + "</div>";
        }
        result += "</li>";
    }
    if (result.size() > 4) {
        result += "</ul>";
        page->examples = result;
    }
}

}  // namespace

ParsedPage parseBingDictHtml(const std::string& html) {
    ParsedPage page;
    if (html.empty()) {
        page.error = "HTML 为空";
        return page;
    }
    GumboOutput* output = gumbo_parse(html.c_str());
    if (output == nullptr || output->root == nullptr) {
        page.error = "HTML 解析失败";
        return page;
    }
    const GumboNode* root = output->root;

    const GumboNode* headword = findById(root, "headword");
    const GumboNode* heading = nullptr;
    collectFirstByTag(headword, GUMBO_TAG_H1, &heading);
    page.word = trim(nodeText(heading));

    std::vector<const GumboNode*> usText;
    std::vector<const GumboNode*> ukText;
    collectByClass(root, "hd_prUS", &usText);
    collectByClass(root, "hd_pr", &ukText);
    if (!usText.empty()) {
        appendPhonetic(&page, "US", usText[0], findById(root, "bigaud_us"));
    }
    if (!ukText.empty()) {
        appendPhonetic(&page, "UK", ukText[0], findById(root, "bigaud_uk"));
    }

    parseForms(root, &page);
    page.synonym = sectionHtml(html, root, "synoid");
    page.antonym = sectionHtml(html, root, "antoid");
    page.collocation = sectionHtml(html, root, "colid");
    parseDefinitions(html, root, &page);
    parseExamples(html, root, &page);

    gumbo_destroy_output(&kGumboDefaultOptions, output);

    page.valid = !page.word.empty() &&
                 (!page.definitions.empty() || !page.examples.empty() ||
                  !page.phonetics.empty() || !page.forms.empty() ||
                  !page.synonym.empty() || !page.antonym.empty() ||
                   !page.collocation.empty());
    if (!page.valid && page.error.empty()) {
        page.error = "未找到词头、音标、词形、释义、例句或搭配等内容";
    }
    return page;
}

}  // namespace WordHelper

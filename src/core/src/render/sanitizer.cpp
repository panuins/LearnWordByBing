#include "core/render/sanitizer.h"

#include <array>
#include <string>

#include <gumbo.h>

namespace WordHelper {
namespace {

bool isAllowedTag(GumboTag tag) {
    switch (tag) {
        case GUMBO_TAG_DIV:
        case GUMBO_TAG_SPAN:
        case GUMBO_TAG_P:
        case GUMBO_TAG_BR:
        case GUMBO_TAG_B:
        case GUMBO_TAG_I:
        case GUMBO_TAG_EM:
        case GUMBO_TAG_STRONG:
        case GUMBO_TAG_U:
        case GUMBO_TAG_SUP:
        case GUMBO_TAG_SUB:
        case GUMBO_TAG_UL:
        case GUMBO_TAG_OL:
        case GUMBO_TAG_LI:
        case GUMBO_TAG_H1:
        case GUMBO_TAG_H2:
        case GUMBO_TAG_H3:
        case GUMBO_TAG_H4:
        case GUMBO_TAG_A:
        case GUMBO_TAG_TABLE:
        case GUMBO_TAG_THEAD:
        case GUMBO_TAG_TBODY:
        case GUMBO_TAG_TR:
        case GUMBO_TAG_TD:
        case GUMBO_TAG_TH:
            return true;
        default:
            return false;
    }
}

// 这些标签的整棵子树都必须丢弃，不能只解包保留文字（脚本内容不能进入渲染结果）。
bool isDangerousTag(GumboTag tag) {
    switch (tag) {
        case GUMBO_TAG_BASE:
        case GUMBO_TAG_LINK:
        case GUMBO_TAG_META:
        case GUMBO_TAG_STYLE:
        case GUMBO_TAG_SCRIPT:
        case GUMBO_TAG_NOSCRIPT:
        case GUMBO_TAG_TEMPLATE:
        case GUMBO_TAG_IMG:
        case GUMBO_TAG_IFRAME:
        case GUMBO_TAG_EMBED:
        case GUMBO_TAG_OBJECT:
        case GUMBO_TAG_VIDEO:
        case GUMBO_TAG_AUDIO:
        case GUMBO_TAG_CANVAS:
        case GUMBO_TAG_SVG:
        case GUMBO_TAG_FOREIGNOBJECT:
        case GUMBO_TAG_FORM:
        case GUMBO_TAG_INPUT:
        case GUMBO_TAG_BUTTON:
        case GUMBO_TAG_SELECT:
        case GUMBO_TAG_TEXTAREA:
        case GUMBO_TAG_NOEMBED:
            return true;
        default:
            return false;
    }
}

const char* tagName(GumboTag tag) {
    switch (tag) {
        case GUMBO_TAG_DIV: return "div";
        case GUMBO_TAG_SPAN: return "span";
        case GUMBO_TAG_P: return "p";
        case GUMBO_TAG_BR: return "br";
        case GUMBO_TAG_B: return "b";
        case GUMBO_TAG_I: return "i";
        case GUMBO_TAG_EM: return "em";
        case GUMBO_TAG_STRONG: return "strong";
        case GUMBO_TAG_U: return "u";
        case GUMBO_TAG_SUP: return "sup";
        case GUMBO_TAG_SUB: return "sub";
        case GUMBO_TAG_UL: return "ul";
        case GUMBO_TAG_OL: return "ol";
        case GUMBO_TAG_LI: return "li";
        case GUMBO_TAG_H1: return "h1";
        case GUMBO_TAG_H2: return "h2";
        case GUMBO_TAG_H3: return "h3";
        case GUMBO_TAG_H4: return "h4";
        case GUMBO_TAG_A: return "a";
        case GUMBO_TAG_TABLE: return "table";
        case GUMBO_TAG_THEAD: return "thead";
        case GUMBO_TAG_TBODY: return "tbody";
        case GUMBO_TAG_TR: return "tr";
        case GUMBO_TAG_TD: return "td";
        case GUMBO_TAG_TH: return "th";
        default: return "";
    }
}

void appendEscaped(std::string* out, const std::string& text) {
    for (char c : text) {
        switch (c) {
            case '&': *out += "&amp;"; break;
            case '<': *out += "&lt;"; break;
            case '>': *out += "&gt;"; break;
            default: out->push_back(c); break;
        }
    }
}

void serialize(const GumboNode* node, std::string* out, int depth) {
    if (node == nullptr || depth > 64) {
        return;
    }
    switch (node->type) {
        case GUMBO_NODE_TEXT:
        case GUMBO_NODE_WHITESPACE:
        case GUMBO_NODE_CDATA:
            appendEscaped(out, node->v.text.text);
            return;
        case GUMBO_NODE_COMMENT:
        case GUMBO_NODE_DOCUMENT:
        case GUMBO_NODE_TEMPLATE:  // 模板内容不参与渲染
            return;
        case GUMBO_NODE_ELEMENT:
            break;
    }

    const GumboElement& element = node->v.element;
    // 危险标签整棵子树丢弃。
    if (isDangerousTag(element.tag)) {
        return;
    }
    // 其余不在白名单内的标签解包保留文字。
    if (!isAllowedTag(element.tag)) {
        const GumboVector* children = &element.children;
        for (size_t i = 0; i < children->length; ++i) {
            serialize(static_cast<const GumboNode*>(children->data[i]), out, depth + 1);
        }
        return;
    }

    const char* name = tagName(element.tag);
    out->append("<");
    out->append(name);
    // 不复制来源页面的任何属性：a 退化为纯文本，on* / style / href 等全部丢弃。
    out->append(">");

    if (element.tag != GUMBO_TAG_BR) {
        const GumboVector* children = &element.children;
        for (size_t i = 0; i < children->length; ++i) {
            serialize(static_cast<const GumboNode*>(children->data[i]), out, depth + 1);
        }
        out->append("</");
        out->append(name);
        out->append(">");
    }
}

}  // namespace

std::string sanitizeHtmlFragment(const std::string& html) {
    if (html.empty()) {
        return {};
    }
    const std::string wrapped = "<html><body>" + html + "</body></html>";
    GumboOutput* output = gumbo_parse(wrapped.c_str());
    if (output == nullptr || output->root == nullptr) {
        return {};
    }
    std::string result;
    const GumboNode* root = output->root;
    const GumboVector* rootChildren = &root->v.element.children;
    const GumboNode* body = nullptr;
    for (size_t i = 0; i < rootChildren->length; ++i) {
        const GumboNode* child = static_cast<const GumboNode*>(rootChildren->data[i]);
        if (child->type == GUMBO_NODE_ELEMENT && child->v.element.tag == GUMBO_TAG_BODY) {
            body = child;
            break;
        }
    }
    if (body != nullptr) {
        const GumboVector* children = &body->v.element.children;
        for (size_t i = 0; i < children->length; ++i) {
            serialize(static_cast<const GumboNode*>(children->data[i]), &result, 0);
        }
    }
    gumbo_destroy_output(&kGumboDefaultOptions, output);
    return result;
}

}  // namespace WordHelper

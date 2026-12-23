#include "core/render/sanitizer.h"

#include <string>

#include <gumbo.h>

#include "core/util.h"

namespace WordHelper {
namespace {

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

// 只保留释义需要的强调、上下标与列表结构；其余标签一律解包保留文字。
bool isPreservedTag(GumboTag tag) {
    switch (tag) {
        case GUMBO_TAG_B:
        case GUMBO_TAG_STRONG:
        case GUMBO_TAG_I:
        case GUMBO_TAG_EM:
        case GUMBO_TAG_U:
        case GUMBO_TAG_SUP:
        case GUMBO_TAG_SUB:
        case GUMBO_TAG_UL:
        case GUMBO_TAG_OL:
        case GUMBO_TAG_LI:
        case GUMBO_TAG_BR:
            return true;
        default:
            return false;
    }
}

// 必应用这些标签做排版；展开成换行即可，不需要在缓存里保留它们。
bool isLayoutTag(GumboTag tag) {
    switch (tag) {
        case GUMBO_TAG_DIV:
        case GUMBO_TAG_P:
        case GUMBO_TAG_TABLE:
        case GUMBO_TAG_THEAD:
        case GUMBO_TAG_TBODY:
        case GUMBO_TAG_TFOOT:
        case GUMBO_TAG_TR:
        case GUMBO_TAG_TD:
        case GUMBO_TAG_TH:
        case GUMBO_TAG_SECTION:
        case GUMBO_TAG_ARTICLE:
        case GUMBO_TAG_MAIN:
        case GUMBO_TAG_HEADER:
        case GUMBO_TAG_FOOTER:
        case GUMBO_TAG_H1:
        case GUMBO_TAG_H2:
        case GUMBO_TAG_H3:
        case GUMBO_TAG_H4:
        case GUMBO_TAG_H5:
        case GUMBO_TAG_H6:
        case GUMBO_TAG_DL:
        case GUMBO_TAG_DT:
        case GUMBO_TAG_DD:
        case GUMBO_TAG_BLOCKQUOTE:
            return true;
        default:
            return false;
    }
}

const char* tagName(GumboTag tag) {
    switch (tag) {
        case GUMBO_TAG_B: return "b";
        case GUMBO_TAG_STRONG: return "strong";
        case GUMBO_TAG_I: return "i";
        case GUMBO_TAG_EM: return "em";
        case GUMBO_TAG_U: return "u";
        case GUMBO_TAG_SUP: return "sup";
        case GUMBO_TAG_SUB: return "sub";
        case GUMBO_TAG_UL: return "ul";
        case GUMBO_TAG_OL: return "ol";
        case GUMBO_TAG_LI: return "li";
        case GUMBO_TAG_BR: return "br";
        default: return "";
    }
}

std::string nodeText(const GumboNode* node) {
    if (node == nullptr) {
        return {};
    }
    if (node->type == GUMBO_NODE_TEXT || node->type == GUMBO_NODE_WHITESPACE ||
        node->type == GUMBO_NODE_CDATA) {
        return node->v.text.text;
    }
    if (node->type != GUMBO_NODE_ELEMENT && node->type != GUMBO_NODE_DOCUMENT) {
        return {};
    }
    const GumboVector* children = node->type == GUMBO_NODE_ELEMENT
                                      ? &node->v.element.children
                                      : &node->v.document.children;
    std::string out;
    for (size_t i = 0; i < children->length; ++i) {
        out += nodeText(static_cast<const GumboNode*>(children->data[i]));
    }
    return out;
}

// 必应页面里的 "Show examples"/"Hide examples" 是按钮文字，不是释义内容。
bool isExampleButtonText(const GumboNode* node) {
    if (node == nullptr || node->type != GUMBO_NODE_ELEMENT) {
        return false;
    }
    const std::string text = trim(nodeText(node));
    return text == "Show examples" || text == "Hide examples";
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

class Serializer {
public:
    void writeText(const std::string& raw) {
        std::string normalized;
        bool pendingSpace = false;
        bool hasNewline = false;
        for (char c : raw) {
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                hasNewline = hasNewline || c == '\n' || c == '\r';
                pendingSpace = true;
                continue;
            }
            if (pendingSpace && !normalized.empty()) {
                normalized += ' ';
            }
            pendingSpace = false;
            normalized += c;
        }
        if (!normalized.empty()) {
            flushBreak();
            appendEscaped(&out_, normalized);
            atLineStart_ = false;
            return;
        }
        if (hasNewline) {
            pendingBreak_ = true;
        } else if (pendingSpace && !atLineStart_ && !pendingBreak_) {
            // 单词之间的单独空格必须保留，否则 "She went" 会变成 "Shewent"。
            out_ += ' ';
        }
    }

    void breakLine() {
        if (!atLineStart_) {
            pendingBreak_ = true;
        }
    }

    void openTag(GumboTag tag) {
        flushBreak();
        out_ += "<";
        out_ += tagName(tag);
        out_ += ">";
    }

    void closeTag(GumboTag tag) {
        out_ += "</";
        out_ += tagName(tag);
        out_ += ">";
    }

    void serialize(const GumboNode* node, int depth) {
        if (node == nullptr || depth > 64) {
            return;
        }
        switch (node->type) {
            case GUMBO_NODE_TEXT:
            case GUMBO_NODE_WHITESPACE:
            case GUMBO_NODE_CDATA:
                writeText(node->v.text.text);
                return;
            case GUMBO_NODE_COMMENT:
            case GUMBO_NODE_DOCUMENT:
            case GUMBO_NODE_TEMPLATE:
                return;
            case GUMBO_NODE_ELEMENT:
                break;
        }

        const GumboElement& element = node->v.element;
        if (isDangerousTag(element.tag) || isExampleButtonText(node)) {
            return;
        }
        const bool preserved = isPreservedTag(element.tag);
        const bool layout = isLayoutTag(element.tag);
        if (preserved && element.tag != GUMBO_TAG_BR) {
            if (element.tag == GUMBO_TAG_UL || element.tag == GUMBO_TAG_OL ||
                element.tag == GUMBO_TAG_LI) {
                breakLine();
            }
            openTag(element.tag);
            serializeChildren(element, depth);
            closeTag(element.tag);
            if (element.tag == GUMBO_TAG_UL || element.tag == GUMBO_TAG_OL ||
                element.tag == GUMBO_TAG_LI) {
                breakLine();
            }
            return;
        }
        if (element.tag == GUMBO_TAG_BR) {
            breakLine();
            return;
        }
        if (layout) {
            breakLine();
        }
        // a/span/font 等都解包：缓存里不保留超链接和布局元素。
        serializeChildren(element, depth);
        if (layout) {
            breakLine();
        }
    }

    std::string finish() {
        flushBreak();
        const std::string tail = "<br>";
        while (out_.size() >= tail.size() &&
               out_.compare(out_.size() - tail.size(), tail.size(), tail) == 0) {
            out_.resize(out_.size() - tail.size());
        }
        return out_;
    }

private:
    void flushBreak() {
        if (pendingBreak_) {
            if (!atLineStart_) {
                out_ += "<br>";
                atLineStart_ = true;
            }
            pendingBreak_ = false;
        }
    }

    void serializeChildren(const GumboElement& element, int depth) {
        for (size_t i = 0; i < element.children.length; ++i) {
            serialize(static_cast<const GumboNode*>(element.children.data[i]), depth + 1);
        }
    }

    std::string out_;
    bool atLineStart_ = true;
    bool pendingBreak_ = false;
};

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
    Serializer serializer;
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
        for (size_t i = 0; i < body->v.element.children.length; ++i) {
            serializer.serialize(
                static_cast<const GumboNode*>(body->v.element.children.data[i]), 0);
        }
    }
    gumbo_destroy_output(&kGumboDefaultOptions, output);
    return serializer.finish();
}

}  // namespace WordHelper

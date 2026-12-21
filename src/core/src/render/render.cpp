#include "core/render/render.h"

#include <string>

#include "core/render/sanitizer.h"
#include "core/util.h"

namespace WordHelper {
namespace {

std::string escape(const std::string& value) {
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

}  // namespace

std::string renderHtml(const WordEntry& entry, const PlatformContext& context) {
    std::string html;
    html.reserve(2048);
    html += "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>";
    html += escape(entry.word);
    html += "</title><style>"
            "body{font-family:system-ui,'Segoe UI',sans-serif;margin:16px;color:#222;"
            "line-height:1.6}h1{font-size:28px;margin:0 0 12px}h2{font-size:17px;"
            "margin:16px 0 6px;color:#555}.phonetic{margin:4px 0}.tag{display:inline-block;"
            "min-width:28px;font-weight:600;color:#2672b8}.text{margin-left:6px}"
            "audio{vertical-align:middle;height:30px;margin-left:8px}"
            ".definition{margin:4px 0}.form{margin:4px 0}"
             ".thesaurus{margin:4px 0}.thesaurus div{margin:2px 0}"
             ".examples li{margin:8px 0}"
            "</style></head><body>";

    html += "<h1>" + escape(entry.word) + "</h1>";
    for (const Phonetic& item : entry.phoneticSymbols) {
        const std::string localPath =
            joinPath(context.audioCacheDir(), entry.word + "_" + item.name + ".mp3");
        std::string src;
        if (fileExists(localPath)) {
            src = context.audioPlaybackUrl(localPath);
        } else if (!item.file.empty()) {
            src = context.audioUrl(item.file);
        }
        html += "<div class=\"phonetic\"><span class=\"tag\">" + escape(item.name) +
                "</span><span class=\"text\">[" + escape(item.phonetic) + "]</span>";
        if (!src.empty()) {
            html += "<audio controls preload=\"none\" src=\"" + escape(src) + "\"></audio>";
        }
        html += "</div>";
    }

    if (!entry.collocation.empty()) {
        html += "<h2>Collocations</h2><div class=\"thesaurus\">" +
                sanitizeHtmlFragment(entry.collocation) + "</div>";
    }
    if (!entry.synonym.empty()) {
        html += "<h2>Synonym</h2><div class=\"thesaurus\">" +
                sanitizeHtmlFragment(entry.synonym) + "</div>";
    }
    if (!entry.antonym.empty()) {
        html += "<h2>Antonym</h2><div class=\"thesaurus\">" +
                sanitizeHtmlFragment(entry.antonym) + "</div>";
    }

    if (!entry.forms.empty()) {
        html += "<h2>Word Forms</h2>";
        for (const WordForm& item : entry.forms) {
            html += "<div class=\"form\"><span class=\"tag\">" + escape(item.name) +
                    "</span><span class=\"text\">" + escape(item.word) + "</span></div>";
        }
    }

    for (const Definition& item : entry.definitions) {
        if (item.name.empty() && item.definition.empty()) {
            continue;
        }
        html += "<h2>" + escape(item.name) + "</h2>";
        html += "<div class=\"definition\">" + sanitizeHtmlFragment(item.definition) + "</div>";
    }

    if (!entry.examples.empty()) {
        html += "<h2>Examples</h2><div class=\"examples\">" +
                sanitizeHtmlFragment(entry.examples) + "</div>";
    }
    if (!entry.tick.empty()) {
        html += "<p style=\"color:#888;font-size:12px\">Updated: " + escape(entry.tick) +
                "</p>";
    }
    html += "</body></html>";
    return html;
}

}  // namespace WordHelper

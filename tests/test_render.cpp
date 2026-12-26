#include <gtest/gtest.h>

#include <string>

#include "core/render/dictionary_style.h"
#include "core/render/render.h"
#include "core/util.h"
#include "fake_platform.h"

using namespace WordHelper;
using WordHelper::test::FakePlatform;
using WordHelper::test::TempDir;

namespace {

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

}  // namespace

TEST(Render, GeneratesDocumentFromWordContent) {
    TempDir dir;
    FakePlatform platform(dir);
    WordEntry entry;
    entry.word = "jade";
    entry.tick = "2026-11-29T10:00:00Z";
    Phonetic us;
    us.name = "US";
    us.text = "US [dʒeɪd]";
    us.file = "jade_US.mp3";
    us.url = "/dict/mediamp3?blob=x.mp3";
    entry.phonetics.push_back(us);
    entry.wordContent =
        "<div id=\"bigaud_us\" class=\"bigaud\" data-mp3link=\"/dict/mediamp3?blob=x.mp3\"></div>"
        "<a href=\"wordhelper://lookup?word=%E7%8E%89\">玉</a>"
        "<img src=\"qrc:///wordhelper/arrow.png\">"
        "<a href=\"#\" data-lwwb-external=\"1\">external</a>";

    const std::string html = renderHtml(entry, platform);
    EXPECT_TRUE(contains(html, "<!DOCTYPE html>"));
    EXPECT_TRUE(contains(html, "<title>jade</title>"));
    EXPECT_TRUE(contains(html, "https://cn.bing.com/dict/mediamp3?blob=x.mp3"));
    EXPECT_TRUE(contains(html, "data-lwwb-audio="));
    EXPECT_TRUE(contains(html, "wordhelper://lookup?word=%E7%8E%89"));
    EXPECT_TRUE(contains(html, "qrc:///wordhelper/arrow.png"));
    EXPECT_TRUE(contains(html, "<script>"));  // 启用受控交互脚本
    EXPECT_FALSE(contains(html, "<audio"));
    EXPECT_FALSE(contains(html, "<video"));
}

// 必应词典样式表写死在 core 中，且不随单词写入数据库。
TEST(Render, EmbedsBuiltinDictionaryStyle) {
    const std::string css = dictionaryStyleCss();
    EXPECT_FALSE(css.empty());
    // 词典内容块的关键排版规则
    EXPECT_TRUE(contains(css, ".qdef"));
    EXPECT_TRUE(contains(css, ".hd_prUS"));
    EXPECT_TRUE(contains(css, ".def_row"));
    EXPECT_TRUE(contains(css, ".se_li"));
    EXPECT_TRUE(contains(css, ".b_pag"));
    // 图标一律指向应用内资源，且是合法的 url(...) 写法
    EXPECT_TRUE(contains(css, "url(qrc:///wordhelper/phonetic.png)"));
    EXPECT_TRUE(contains(css, "url(qrc:///wordhelper/arrow.png)"));
    EXPECT_TRUE(contains(css, "url(qrc:///wordhelper/arrow_border.png)"));
    EXPECT_TRUE(contains(css, "url(qrc:///wordhelper/page_arrow.png)"));
    EXPECT_TRUE(contains(css, "url(qrc:///wordhelper/bullet.png)"));
    EXPECT_EQ(css.find("background-image:qrc:///"), std::string::npos);
    // 不加载任何远程资源
    EXPECT_EQ(css.find("url(/rp/"), std::string::npos);
    EXPECT_EQ(css.find("url(http"), std::string::npos);
    // 样式文本不能意外闭合 <style> 标签
    EXPECT_EQ(css.find("</style"), std::string::npos);

    TempDir dir;
    FakePlatform platform(dir);
    WordEntry entry;
    entry.word = "jade";
    entry.wordContent = "<div class=\"qdef\">jade</div>";
    const std::string html = renderHtml(entry, platform);
    EXPECT_TRUE(contains(html, "<style>"));
    EXPECT_TRUE(contains(html, ".qdef"));
    EXPECT_TRUE(contains(html, "url(qrc:///wordhelper/phonetic.png)"));
    EXPECT_TRUE(contains(html, dictionaryInteractionScript()));
}

// 旧缓存里存过页面 <style>，渲染时要剔除，避免样式重复。
TEST(Render, StripsLegacyStyleBlocksFromCachedContent) {
    TempDir dir;
    FakePlatform platform(dir);
    WordEntry entry;
    entry.word = "jade";
    entry.wordContent = "<style>.qdef{color:red}</style><div class=\"qdef\">jade</div>";

    const std::string html = renderHtml(entry, platform);
    EXPECT_FALSE(contains(html, ".qdef{color:red}"));
    EXPECT_TRUE(contains(html, "<div class=\"qdef\">jade</div>"));
}

// 旧缓存里存过“例句筛选”控件，渲染时要整块剔除，不必等下一次抓取才生效。
TEST(Render, StripsLegacySentenceFiltersFromCachedContent) {
    TempDir dir;
    FakePlatform platform(dir);
    WordEntry entry;
    entry.word = "jade";
    entry.wordContent =
        "<div id=\"sentenceCon\">"
        "<div class=\"filter\" id=\"filter\">"
        "<div class=\"senDef\" id=\"senDef\"><a class=\"fillink\" id=\"sde_all\">All</a></div>"
        "<div id=\"confil\"><div class=\"cate\" id=\"cate\">Category</div></div>"
        "</div>"
        "<div id=\"filshow\"><div id=\"morefilter\">More sentence filters</div></div>"
        "<div id=\"filhide\"><div id=\"hidefilter\">Hide sentence filters</div></div>"
        "<div id=\"sentenceSeg\"><div class=\"se_li\">A jade stone.</div></div>"
        "</div>";

    const std::string html = renderHtml(entry, platform);
    EXPECT_FALSE(contains(html, "id=\"filter\""));
    EXPECT_FALSE(contains(html, "class=\"filter\""));
    EXPECT_FALSE(contains(html, "id=\"filshow\""));
    EXPECT_FALSE(contains(html, "id=\"filhide\""));
    EXPECT_FALSE(contains(html, "id=\"morefilter\""));
    EXPECT_FALSE(contains(html, "id=\"hidefilter\""));
    // #confil 是 #filter 的子节点，应随之剔除
    EXPECT_FALSE(contains(html, "id=\"confil\""));
    EXPECT_FALSE(contains(html, "id=\"senDef\""));
    // 例句列表必须保留
    EXPECT_TRUE(contains(html, "id=\"sentenceSeg\""));
    EXPECT_TRUE(contains(html, "A jade stone."));
}

// 样例区换页脚本：按事件类型绑定（mousedown/click 都要生效），
// 并支持缓存中预存的 offset 分页容器与首页按钮补 data-offset。
TEST(Render, InteractionScriptSupportsSentencePagination) {
    const std::string script = dictionaryInteractionScript();
    EXPECT_TRUE(contains(script, "'__lwwbBound_'+ev"));
    EXPECT_TRUE(contains(script, "data-page-offset"));
    EXPECT_TRUE(contains(script, "a.sb_pagS"));
    EXPECT_TRUE(contains(script, "data-nextoffset"));
    EXPECT_TRUE(contains(script, "on(a,'mousedown',handle)"));
    EXPECT_TRUE(contains(script, "on(a,'click',handle)"));
    EXPECT_TRUE(contains(script, "on(next,'click',function(e)"));
    EXPECT_EQ(script.find("on(next,'mousedown'"), std::string::npos);
    EXPECT_EQ(script.find("el.__lwwbBound=true"), std::string::npos);
    EXPECT_EQ(script.find("new MutationObserver"), std::string::npos);
}

// 查询失败页：主文案清晰、字号与配色可读，且对用户输入做 HTML 转义，不加载远程资源。
TEST(Render, ErrorPageShowsMessageAndEscapesWord) {
    const std::string html = renderErrorHtml("ja<de>&\"", "请求失败：HTTP 404");
    EXPECT_TRUE(contains(html, "<!DOCTYPE html>"));
    EXPECT_TRUE(contains(html, "<title>查询失败</title>"));
    EXPECT_TRUE(contains(html, "<span class=\"lwwb-error-word\">ja&lt;de&gt;&amp;&quot;</span>失败，请确保拼写正确。"));
    EXPECT_TRUE(contains(html, "请求失败：HTTP 404"));
    EXPECT_TRUE(contains(html, "font-family:"));
    EXPECT_TRUE(contains(html, "Microsoft YaHei"));
    EXPECT_FALSE(contains(html, "ja<de>&\""));
    EXPECT_EQ(html.find("http://"), std::string::npos);
    EXPECT_EQ(html.find("https://"), std::string::npos);
    EXPECT_EQ(html.find("<script"), std::string::npos);
}

TEST(Render, PrefersCachedAudio) {
    TempDir dir;
    FakePlatform platform(dir);
    WordEntry entry;
    entry.word = "jade";
    Phonetic us;
    us.name = "US";
    us.text = "US [dʒeɪd]";
    us.file = "jade_US.mp3";
    us.url = "/dict/mediamp3?blob=x.mp3";
    entry.phonetics.push_back(us);
    entry.wordContent = "<a id=\"bigaud_us\" class=\"bigaud\"></a>";

    const std::string localPath = joinPath(platform.audioCacheDir(), "jade_US.mp3");
    std::string error;
    ASSERT_TRUE(writeFile(localPath, "fake", &error)) << error;
    const std::string html = renderHtml(entry, platform);
    EXPECT_TRUE(contains(html, "file:///"));
    EXPECT_FALSE(contains(html, "www.bing.com/dict/mediamp3"));
}

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include <string>
#include <utility>
#include <vector>

#include "core/parser/parser.h"
#include "core/util.h"

#ifndef SAMPLES_DIR
#define SAMPLES_DIR "samples"
#endif

using namespace WordHelper;
using json = nlohmann::json;

namespace {

std::string loadSample(const std::string& name) {
    std::string html;
    std::string error;
    if (!readFile(joinPath(SAMPLES_DIR, name), &html, &error)) {
        ADD_FAILURE() << error;
    }
    return html;
}

void expectContentRewritten(const std::string& content) {
    EXPECT_EQ(content.find("<script"), std::string::npos);
    EXPECT_EQ(content.find("<audio"), std::string::npos);
    EXPECT_EQ(content.find("<video"), std::string::npos);
    EXPECT_EQ(content.find("onclick"), std::string::npos);
    EXPECT_EQ(content.find("http://"), std::string::npos);
    EXPECT_EQ(content.find("https://"), std::string::npos);
    EXPECT_EQ(content.find("sELsmGMx14tjWB0Mgm6l_mYUXlk.png"), std::string::npos);
    EXPECT_EQ(content.find("AtARG30j112F-dQHQsDT2Z12JkI.png"), std::string::npos);
    EXPECT_EQ(content.find("UcDv6OGKscUZY3PngG0O-W7gfbo.png"), std::string::npos);
    EXPECT_EQ(content.find("url(/rp/"), std::string::npos);
    EXPECT_EQ(content.find("bdsen_audio"), std::string::npos);
    EXPECT_EQ(content.find("class=\"mm_div\""), std::string::npos);
    // 仅保留词头 US/UK 两个音标音频地址，例句音频不保留
    size_t pos = 0;
    int audioLinks = 0;
    while ((pos = content.find("data-mp3link=", pos)) != std::string::npos) {
        ++audioLinks;
        pos += 13;
    }
    EXPECT_EQ(audioLinks, 2);
    // 样式表写死在 core 中，不再随单词写入数据库
    EXPECT_EQ(content.find("<style"), std::string::npos);
    EXPECT_EQ(content.find("qrc:///wordhelper/"), std::string::npos);
    // 例句筛选控件整块丢弃：筛选面板 #filter 与展开/收起按钮 #filshow / #filhide
    EXPECT_EQ(content.find("id=\"filter\""), std::string::npos);
    EXPECT_EQ(content.find("class=\"filter\""), std::string::npos);
    EXPECT_EQ(content.find("id=\"filshow\""), std::string::npos);
    EXPECT_EQ(content.find("id=\"filhide\""), std::string::npos);
    EXPECT_EQ(content.find("id=\"morefilter\""), std::string::npos);
    EXPECT_EQ(content.find("id=\"hidefilter\""), std::string::npos);
    // 例句列表本身必须保留
    EXPECT_NE(content.find("id=\"sentenceSeg\""), std::string::npos);
    // 样例交互入口必须保留，供受控脚本接管
    EXPECT_NE(content.find("id=\"authtabid\""), std::string::npos);
    EXPECT_NE(content.find("id=\"tgdef\""), std::string::npos);
    EXPECT_NE(content.find("id=\"next_link\""), std::string::npos);
    // potatoes 等无短语例词的页面没有 Show examples 开关
    if (content.find("id=\"ex_id\"") != std::string::npos) {
        EXPECT_NE(content.find("data-hexamples="), std::string::npos);
    }
}

}  // namespace

TEST(Parser, Jade) {
    const ParsedPage page = parseBingDictHtml(loadSample("jade.html"));
    ASSERT_TRUE(page.valid) << page.error;
    EXPECT_EQ(page.word, "jade");
    ASSERT_EQ(page.phonetics.size(), 2u);
    EXPECT_EQ(page.phonetics[0].name, "US");
    EXPECT_EQ(page.phonetics[0].file, "jade_US.mp3");
    EXPECT_FALSE(page.phonetics[0].url.empty());
    EXPECT_EQ(page.phonetics[1].name, "UK");

    const json phonetic = json::parse(page.phoneticJson);
    EXPECT_TRUE(phonetic.contains("US"));
    EXPECT_TRUE(phonetic["US"].contains("text"));
    EXPECT_TRUE(phonetic["US"].contains("file"));
    EXPECT_TRUE(phonetic["US"].contains("url"));

    const json definitions = json::parse(page.definitionsJson);
    EXPECT_TRUE(definitions.is_object());
    EXPECT_TRUE(definitions.contains("AdvancedEC"));
    EXPECT_GT(page.wordContent.size(), 1000u);
    expectContentRewritten(page.wordContent);
    EXPECT_NE(page.wordContent.find("wordhelper://lookup?word="), std::string::npos);
}

TEST(Parser, ThatAdvancedEcAndWebDefinitionFallback) {
    const ParsedPage page = parseBingDictHtml(loadSample("that.html"));
    ASSERT_TRUE(page.valid) << page.error;
    EXPECT_EQ(page.word, "that");
    const json definitions = json::parse(page.definitionsJson);
    EXPECT_TRUE(definitions.contains("AdvancedEC"));
    EXPECT_TRUE(definitions.contains("EC"));
    EXPECT_FALSE(definitions.contains("WebDefinition"));  // 有英汉释义时不使用 WebDefinition
    for (const auto& item : definitions["AdvancedEC"]) {
        EXPECT_TRUE(item.contains("ee") || item.contains("ec")) << item.dump();
        EXPECT_FALSE(item.contains("source"));
    }
    expectContentRewritten(page.wordContent);
}

TEST(Parser, OtherSamples) {
    for (const char* name : {"go.html", "lofty.html", "jade.html", "potato.html",
                             "potatoes.html", "name.html", "absolute.html",
                             "combination.html"}) {
        const ParsedPage page = parseBingDictHtml(loadSample(name));
        ASSERT_TRUE(page.valid) << name << ": " << page.error;
        EXPECT_FALSE(page.word.empty()) << name;
        EXPECT_FALSE(page.phoneticJson.empty()) << name;
        EXPECT_FALSE(page.definitionsJson.empty()) << name;
        EXPECT_FALSE(page.wordContent.empty()) << name;
        const json definitions = json::parse(page.definitionsJson);
        ASSERT_TRUE(definitions.is_object()) << name;
        EXPECT_TRUE(page.wordContent.find("id=\"authtabid\"") != std::string::npos ||
                    page.wordContent.find("id=\"coltabid\"") != std::string::npos) << name;
        EXPECT_NE(page.wordContent.find("id=\"tgdef\""), std::string::npos) << name;
        EXPECT_NE(page.wordContent.find("id=\"next_link\""), std::string::npos) << name;
    }
}

TEST(Parser, SentenceOffsetsAndPageFragments) {
    const ParsedPage page = parseBingDictHtml(loadSample("combination.html"));
    ASSERT_TRUE(page.valid) << page.error;
    EXPECT_EQ(extractSentenceOffsets(page.wordContent), (std::vector<int>{10, 20, 30, 40}));

    const std::string fragment =
        "<div class=\"se_li\"><div class=\"se_n_d\">1.</div>"
        "<div class=\"se_li1\"><div class=\"sen_en b_regtxt\">"
        "<a href=\"/dict/search?q=In&amp;FORM=BDVSP6&amp;cc=cn\">In</a></div></div>"
        "<div class=\"mm_div\"><a class=\"bdsen_audio\" data-mp3link=\"/x.mp3\"></a></div></div>"
        "<div class=\"b_pag b_cards\"><a id=\"next_link\" data-offset=\"20\" href=\"#\">2</a></div>";
    const std::string rewritten = rewriteSentenceFragment(fragment);
    EXPECT_NE(rewritten.find("wordhelper://lookup?word=In"), std::string::npos);
    EXPECT_EQ(rewritten.find("data-mp3link"), std::string::npos);
    EXPECT_EQ(rewritten.find("mm_div"), std::string::npos);
    EXPECT_EQ(rewritten.find("b_pag"), std::string::npos);
    EXPECT_EQ(rewritten.find("next_link"), std::string::npos);
    // 误取到完整页面或错误页时不作为分页片段嵌入
    EXPECT_TRUE(rewriteSentenceFragment(loadSample("jade.html")).empty());

    const std::string merged = mergeSentencePages(page.wordContent, {{10, rewritten}});
    EXPECT_NE(merged.find("data-page-offset=\"10\""), std::string::npos);
    EXPECT_NE(merged.find("style=\"display:none\""), std::string::npos);
    const size_t seg = merged.find("id=\"sentenceSeg\"");
    const size_t extra = merged.find("data-page-offset=\"10\"");
    const size_t pag = merged.find("class=\"b_pag");
    EXPECT_LT(seg, extra);
    EXPECT_LT(extra, pag);
    EXPECT_EQ(extractSentenceOffsets(merged), (std::vector<int>{10, 20, 30, 40}));
}

TEST(Parser, EmptyInput) {
    const ParsedPage page = parseBingDictHtml("");
    EXPECT_FALSE(page.valid);
    EXPECT_FALSE(page.error.empty());
}

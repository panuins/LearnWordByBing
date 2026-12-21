#include <gtest/gtest.h>

#include <string>

#include "core/parser/parser.h"
#include "core/util.h"

#ifndef SAMPLES_DIR
#define SAMPLES_DIR "samples"
#endif

using namespace WordHelper;

namespace {

std::string loadSample(const std::string& name) {
    std::string html;
    std::string error;
    if (!readFile(joinPath(SAMPLES_DIR, name), &html, &error)) {
        ADD_FAILURE() << error;
    }
    return html;
}

void expectSafeFragment(const std::string& html) {
    EXPECT_EQ(html.find("<script"), std::string::npos);
    EXPECT_EQ(html.find("<img"), std::string::npos);
    EXPECT_EQ(html.find("<audio"), std::string::npos);
    EXPECT_EQ(html.find("onclick"), std::string::npos);
    EXPECT_EQ(html.find("href="), std::string::npos);
}

}  // namespace

TEST(Parser, Jade) {
    const ParsedPage page = parseBingDictHtml(loadSample("jade.html"));
    ASSERT_TRUE(page.valid) << page.error;
    EXPECT_EQ(page.word, "jade");
    ASSERT_EQ(page.phonetics.size(), 2u);
    EXPECT_EQ(page.phonetics[0].name, "US");
    EXPECT_EQ(page.phonetics[0].phonetic, "dʒeɪd");
    EXPECT_FALSE(page.phonetics[0].file.empty());
    EXPECT_EQ(page.phonetics[1].name, "UK");
    EXPECT_FALSE(page.phonetics[1].phonetic.empty());

    ASSERT_FALSE(page.definitions.empty());
    EXPECT_EQ(page.definitions[0].name, "Advanced E-C");
    for (const Definition& definition : page.definitions) {
        expectSafeFragment(definition.definition);
    }
    ASSERT_FALSE(page.examples.empty());
    expectSafeFragment(page.examples);
    EXPECT_NE(page.examples.find("<ul>"), std::string::npos);
    EXPECT_GT(page.examples.size(), 200u);
}

TEST(Parser, Lofty) {
    const ParsedPage page = parseBingDictHtml(loadSample("lofty.html"));
    ASSERT_TRUE(page.valid) << page.error;
    EXPECT_EQ(page.word, "lofty");

    ASSERT_EQ(page.forms.size(), 2u);
    EXPECT_EQ(page.forms[0].name, "Comparative Degree:");
    EXPECT_EQ(page.forms[0].word, "loftier");
    EXPECT_EQ(page.forms[1].name, "Superlative:");
    EXPECT_EQ(page.forms[1].word, "loftiest");

    ASSERT_FALSE(page.synonym.empty());
    EXPECT_NE(page.synonym.find("supercilious"), std::string::npos);
    EXPECT_NE(page.synonym.find("haughty"), std::string::npos);
    ASSERT_FALSE(page.antonym.empty());
    EXPECT_NE(page.antonym.find("humble"), std::string::npos);
    EXPECT_NE(page.antonym.find("base"), std::string::npos);
    expectSafeFragment(page.synonym);
    expectSafeFragment(page.antonym);
    EXPECT_TRUE(page.collocation.empty());  // lofty 样例没有 Coll. 区块

    ASSERT_FALSE(page.definitions.empty());
    for (const Definition& definition : page.definitions) {
        expectSafeFragment(definition.definition);
    }
    ASSERT_FALSE(page.examples.empty());
    expectSafeFragment(page.examples);
}

TEST(Parser, WordFormsAndThesaurusInOtherSamples) {
    const ParsedPage go = parseBingDictHtml(loadSample("go.html"));
    ASSERT_TRUE(go.valid) << go.error;
    ASSERT_EQ(go.forms.size(), 4u);
    EXPECT_EQ(go.forms[0].name, "Simple Present:");
    EXPECT_EQ(go.forms[0].word, "goes");
    EXPECT_EQ(go.forms[1].name, "Present Participle:");
    EXPECT_EQ(go.forms[1].word, "going");
    EXPECT_EQ(go.forms[2].name, "Past Tense:");
    EXPECT_EQ(go.forms[2].word, "went");
    EXPECT_EQ(go.forms[3].name, "Past Participle:");
    EXPECT_EQ(go.forms[3].word, "gone");
    EXPECT_NE(go.synonym.find("become"), std::string::npos);
    EXPECT_NE(go.antonym.find("come"), std::string::npos);
    EXPECT_FALSE(go.collocation.empty());
    EXPECT_NE(go.collocation.find("probably go"), std::string::npos);
    EXPECT_NE(go.collocation.find("go anywhere"), std::string::npos);
    expectSafeFragment(go.collocation);

    const ParsedPage jade = parseBingDictHtml(loadSample("jade.html"));
    ASSERT_TRUE(jade.valid) << jade.error;
    ASSERT_EQ(jade.forms.size(), 1u);
    EXPECT_EQ(jade.forms[0].name, "Plural Form:");
    EXPECT_EQ(jade.forms[0].word, "jades");
    EXPECT_TRUE(jade.synonym.empty());
    EXPECT_TRUE(jade.antonym.empty());
    EXPECT_TRUE(jade.collocation.empty());
}

TEST(Parser, OtherSamples) {
    for (const char* name : {"go.html", "potato.html", "potatoes.html"}) {
        const ParsedPage page = parseBingDictHtml(loadSample(name));
        ASSERT_TRUE(page.valid) << name << ": " << page.error;
        EXPECT_FALSE(page.word.empty()) << name;
        EXPECT_FALSE(page.definitions.empty()) << name;
        EXPECT_FALSE(page.examples.empty()) << name;
        EXPECT_FALSE(page.collocation.empty()) << name;
        expectSafeFragment(page.examples);
        expectSafeFragment(page.collocation);
    }
}

TEST(Parser, EmptyInput) {
    const ParsedPage page = parseBingDictHtml("");
    EXPECT_FALSE(page.valid);
    EXPECT_FALSE(page.error.empty());
}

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

TEST(Parser, OtherSamples) {
    for (const char* name : {"go.html", "potato.html", "potatoes.html"}) {
        const ParsedPage page = parseBingDictHtml(loadSample(name));
        ASSERT_TRUE(page.valid) << name << ": " << page.error;
        EXPECT_FALSE(page.word.empty()) << name;
        EXPECT_FALSE(page.definitions.empty()) << name;
        EXPECT_FALSE(page.examples.empty()) << name;
        expectSafeFragment(page.examples);
    }
}

TEST(Parser, EmptyInput) {
    const ParsedPage page = parseBingDictHtml("");
    EXPECT_FALSE(page.valid);
    EXPECT_FALSE(page.error.empty());
}

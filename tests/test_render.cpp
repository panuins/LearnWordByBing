#include <gtest/gtest.h>

#include <string>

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

TEST(Render, SanitizesAndGeneratesDocument) {
    TempDir dir;
    FakePlatform platform(dir);
    WordEntry entry;
    entry.word = "jade";
    entry.tick = "2026-11-29T10:00:00Z";
    Phonetic us;
    us.name = "US";
    us.phonetic = "dʒeɪd";
    us.file = "/dict/mediamp3?blob=x.mp3";
    entry.phoneticSymbols.push_back(us);
    Definition definition;
    definition.name = "E-C";
    definition.definition =
        "<script>alert(1)</script><img src=x onerror=alert(2)>"
        "<a href=\"https://evil.example\" onclick=\"bad()\">玉</a>";
    entry.definitions.push_back(definition);
    WordForm plural;
    plural.name = "Plural Form:";
    plural.word = "jades";
    entry.forms.push_back(plural);
    entry.synonym = "<div onclick=\"x()\"><a href=\"https://evil.example\">gem</a></div>";
    entry.antonym = "<script>alert(3)</script><div>stone</div>";
    entry.collocation =
        "<div onclick=\"x()\"><a href=\"https://evil.example\">peel potato</a></div>";
    entry.examples = "<div onclick=\"x()\">You are <b>jade</b>.</div>";

    const std::string html = renderHtml(entry, platform);
    EXPECT_TRUE(contains(html, "<!DOCTYPE html>"));
    EXPECT_TRUE(contains(html, "<h1>jade</h1>"));
    EXPECT_TRUE(contains(html, "[dʒeɪd]"));
    EXPECT_TRUE(contains(html, "https://www.bing.com/dict/mediamp3?blob=x.mp3"));
    EXPECT_TRUE(contains(html, "<h2>Word Forms</h2>"));
    EXPECT_TRUE(contains(html, "Plural Form:"));
    EXPECT_TRUE(contains(html, "jades"));
    EXPECT_TRUE(contains(html, "<h2>Synonym</h2>"));
    EXPECT_TRUE(contains(html, "gem"));
    EXPECT_TRUE(contains(html, "<h2>Antonym</h2>"));
    EXPECT_TRUE(contains(html, "stone"));
    EXPECT_TRUE(contains(html, "<h2>Collocations</h2>"));
    EXPECT_TRUE(contains(html, "peel potato"));
    EXPECT_FALSE(contains(html, "<script"));
    EXPECT_FALSE(contains(html, "<img"));
    EXPECT_FALSE(contains(html, "onclick"));
    EXPECT_FALSE(contains(html, "href="));
    EXPECT_FALSE(contains(html, "alert("));
    EXPECT_FALSE(contains(html, "evil.example"));
}

TEST(Render, PrefersCachedAudio) {
    TempDir dir;
    FakePlatform platform(dir);
    WordEntry entry;
    entry.word = "jade";
    Phonetic us;
    us.name = "US";
    us.phonetic = "dʒeɪd";
    us.file = "/dict/mediamp3?blob=x.mp3";
    entry.phoneticSymbols.push_back(us);

    const std::string localPath = joinPath(platform.audioCacheDir(), "jade_US.mp3");
    std::string error;
    ASSERT_TRUE(writeFile(localPath, "fake", &error)) << error;
    const std::string html = renderHtml(entry, platform);
    EXPECT_TRUE(contains(html, "file:///"));
    EXPECT_FALSE(contains(html, "www.bing.com"));
}

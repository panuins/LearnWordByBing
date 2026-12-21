#include <gtest/gtest.h>

#include <chrono>

#include "core/util.h"

using namespace WordHelper;

TEST(Util, Sha256KnownVectors) {
    EXPECT_EQ(sha256Hex(""),
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(sha256Hex("abc"),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

TEST(Util, NormalizeWord) {
    EXPECT_EQ(normalizeWord("  Jade \t"), "jade");
    EXPECT_EQ(normalizeWord("POTATOES"), "potatoes");
}

TEST(Util, UrlEncode) {
    EXPECT_EQ(urlEncode("hello world"), "hello%20world");
    EXPECT_EQ(urlEncode("jade"), "jade");
}

TEST(Util, UtcRoundTrip) {
    std::chrono::system_clock::time_point tp;
    ASSERT_TRUE(parseUtc("2026-11-28T10:00:00Z", &tp));
    EXPECT_EQ(formatUtc(tp), "2026-11-28T10:00:00Z");
    EXPECT_EQ(addSeconds("2026-11-28T10:00:00Z", 3600), "2026-11-28T11:00:00Z");
    EXPECT_TRUE(isDue("2026-11-28T10:00:00Z", "2026-11-29T00:00:00Z"));
    EXPECT_FALSE(isDue("2026-11-30T10:00:00Z", "2026-11-29T00:00:00Z"));
}

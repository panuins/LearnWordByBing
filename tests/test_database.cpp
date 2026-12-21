#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "core/database/cache_db.h"
#include "core/database/user_db.h"
#include "temp_dir.h"

using namespace WordHelper;
using WordHelper::test::TempDir;

TEST(CacheDb, SchemaAndCrud) {
    TempDir dir;
    const std::string path = dir.file("cache.db");
    std::string error;
    CacheDb db;
    ASSERT_TRUE(db.open(path, &error)) << error;

    std::string day;
    EXPECT_FALSE(db.requestDay("jade", &day, &error));
    EXPECT_TRUE(error.empty());

    ASSERT_TRUE(db.recordRequest("jade", "2026-11-29", "2026-11-29T01:02:03Z", &error)) << error;
    ASSERT_TRUE(db.requestDay("jade", &day, &error));
    EXPECT_EQ(day, "2026-11-29");

    WordRecord record;
    EXPECT_FALSE(db.getWord("jade", &record, &error));
    ASSERT_TRUE(db.upsertWord("jade", "[{\"name\":\"E-C\"}]", "<ul><li>x</li></ul>",
                              "2026-11-29T01:02:03Z", &error)) << error;
    ASSERT_TRUE(db.getWord("jade", &record, &error));
    EXPECT_EQ(record.definitions, "[{\"name\":\"E-C\"}]");
    EXPECT_EQ(record.examples, "<ul><li>x</li></ul>");
    EXPECT_EQ(record.tick, "2026-11-29T01:02:03Z");

    ASSERT_TRUE(db.upsertWord("jade", "[]", "", "2026-11-30T00:00:00Z", &error));
    ASSERT_TRUE(db.getWord("jade", &record, &error));
    EXPECT_EQ(record.definitions, "[]");
    EXPECT_EQ(record.tick, "2026-11-30T00:00:00Z");

    // 重复打开时建表脚本必须幂等
    CacheDb reopened;
    ASSERT_TRUE(reopened.open(path, &error)) << error;
}

TEST(UserDb, NotesAndReviewData) {
    TempDir dir;
    const std::string path = dir.file("userdata.db");
    std::string error;
    UserDb db;
    ASSERT_TRUE(db.open(path, &error)) << error;

    ASSERT_TRUE(db.saveNote("jade", "我的注解", "2026-11-28T10:00:00Z", &error)) << error;
    NoteRecord note;
    ASSERT_TRUE(db.getNote("jade", &note, &error));
    EXPECT_EQ(note.note, "我的注解");
    EXPECT_EQ(note.createdAt, "2026-11-28T10:00:00Z");

    ASSERT_TRUE(db.saveNote("jade", "更新后的注解", "2026-11-29T10:00:00Z", &error));
    ASSERT_TRUE(db.getNote("jade", &note, &error));
    EXPECT_EQ(note.note, "更新后的注解");
    EXPECT_EQ(note.createdAt, "2026-11-28T10:00:00Z");

    ReviewPlanRow plan;
    plan.word = "jade";
    plan.dueAt = "2026-11-29T00:00:00Z";
    plan.intervalDays = 1.0;
    plan.stage = 2;
    plan.repetition = 3;
    plan.stability = 4.5;
    plan.updatedAt = "2026-11-28T10:00:00Z";
    ASSERT_TRUE(db.upsertPlan(plan, &error)) << error;

    ReviewPlanRow saved;
    ASSERT_TRUE(db.getPlan("jade", &saved, &error));
    EXPECT_EQ(saved.dueAt, plan.dueAt);
    EXPECT_EQ(saved.stage, 2);
    EXPECT_DOUBLE_EQ(saved.stability, 4.5);

    std::vector<ReviewPlanRow> due;
    ASSERT_TRUE(db.dueWords("2026-11-29T00:00:00Z", &due, &error)) << error;
    ASSERT_EQ(due.size(), 1u);
    EXPECT_EQ(due[0].word, "jade");
    ASSERT_TRUE(db.dueWords("2026-11-28T00:00:00Z", &due, &error));
    EXPECT_TRUE(due.empty());

    ASSERT_TRUE(db.insertReviewRecord("jade", "2026-11-29T00:00:00Z", ReviewGrade::Good,
                                      &error)) << error;

    ASSERT_TRUE(db.saveNote("jade", "", "2026-11-30T00:00:00Z", &error));
    EXPECT_FALSE(db.getNote("jade", &note, &error));
    // 清空注解不得影响复习计划
    EXPECT_TRUE(db.getPlan("jade", &saved, &error));
}

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "core/database/cache_db.h"
#include "core/database/db.h"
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
    ASSERT_TRUE(db.upsertWord("jade", "[{\"name\":\"Plural Form:\",\"word\":\"jades\"}]",
                              "<div>supercilious</div>", "<div>humble</div>", "<div>peel potato</div>",
                              "[{\"name\":\"E-C\"}]", "<ul><li>x</li></ul>",
                              "2026-11-29T01:02:03Z", &error)) << error;
    ASSERT_TRUE(db.getWord("jade", &record, &error));
    EXPECT_EQ(record.form, "[{\"name\":\"Plural Form:\",\"word\":\"jades\"}]");
    EXPECT_EQ(record.synonym, "<div>supercilious</div>");
    EXPECT_EQ(record.antonym, "<div>humble</div>");
    EXPECT_EQ(record.collocation, "<div>peel potato</div>");
    EXPECT_EQ(record.definitions, "[{\"name\":\"E-C\"}]");
    EXPECT_EQ(record.examples, "<ul><li>x</li></ul>");
    EXPECT_EQ(record.tick, "2026-11-29T01:02:03Z");

    ASSERT_TRUE(db.upsertWord("jade", "[]", "", "", "", "[]", "",
                              "2026-11-30T00:00:00Z", &error));
    ASSERT_TRUE(db.getWord("jade", &record, &error));
    EXPECT_EQ(record.form, "[]");
    EXPECT_TRUE(record.synonym.empty());
    EXPECT_TRUE(record.antonym.empty());
    EXPECT_TRUE(record.collocation.empty());
    EXPECT_EQ(record.definitions, "[]");
    EXPECT_EQ(record.tick, "2026-11-30T00:00:00Z");

    // 重复打开时建表脚本必须幂等
    CacheDb reopened;
    ASSERT_TRUE(reopened.open(path, &error)) << error;
}

TEST(CacheDb, MigratesVersion1WordsTable) {
    TempDir dir;
    const std::string path = dir.file("cache.db");
    std::string error;
    {
        Db legacy;
        ASSERT_TRUE(legacy.open(path, &error)) << error;
        const std::string ddl = R"SQL(
CREATE TABLE words (
    word TEXT PRIMARY KEY NOT NULL,
    definitions TEXT NOT NULL DEFAULT '[]',
    examples TEXT NOT NULL DEFAULT '',
    tick TEXT NOT NULL
);
CREATE TABLE request_log (
    word TEXT PRIMARY KEY NOT NULL,
    last_request_day TEXT NOT NULL,
    last_request_at TEXT NOT NULL
);
CREATE TABLE version (version INTEGER NOT NULL);
INSERT INTO version(version) VALUES(1);
INSERT INTO words(word, definitions, examples, tick)
VALUES('jade', '[{"name":"E-C"}]', '<ul><li>x</li></ul>', '2026-11-29T01:02:03Z');
)SQL";
        ASSERT_TRUE(legacy.exec(ddl, &error)) << error;
    }

    CacheDb db;
    ASSERT_TRUE(db.open(path, &error)) << error;
    WordRecord record;
    // 旧缓存行缺少新增解析字段且无法回填；升级时清空可重建缓存，
    // 同时清空请求记录以便下次查询重新抓取。
    EXPECT_FALSE(db.getWord("jade", &record, &error)) << error;
    std::string day;
    EXPECT_FALSE(db.requestDay("jade", &day, &error));
    EXPECT_TRUE(error.empty());

    ASSERT_TRUE(db.upsertWord("jade", "[{\"name\":\"Past Tense:\",\"word\":\"went\"}]",
                              "<div>become</div>", "<div>come</div>", "<div>go well</div>",
                              "[]", "", "2026-11-30T00:00:00Z", &error)) << error;
    ASSERT_TRUE(db.getWord("jade", &record, &error));
    EXPECT_EQ(record.form, "[{\"name\":\"Past Tense:\",\"word\":\"went\"}]");
    EXPECT_EQ(record.collocation, "<div>go well</div>");

    // 升级后再打开必须幂等
    CacheDb reopened;
    ASSERT_TRUE(reopened.open(path, &error)) << error;
    ASSERT_TRUE(reopened.getWord("jade", &record, &error)) << error;
    EXPECT_EQ(record.form, "[{\"name\":\"Past Tense:\",\"word\":\"went\"}]");
}

TEST(CacheDb, MigratesVersion2WordsTable) {
    TempDir dir;
    const std::string path = dir.file("cache.db");
    std::string error;
    {
        Db legacy;
        ASSERT_TRUE(legacy.open(path, &error)) << error;
        const std::string ddl = R"SQL(
 CREATE TABLE words (
     word TEXT PRIMARY KEY NOT NULL,
     form TEXT NOT NULL DEFAULT '[]',
     synonym TEXT NOT NULL DEFAULT '',
     antonym TEXT NOT NULL DEFAULT '',
     definitions TEXT NOT NULL DEFAULT '[]',
     examples TEXT NOT NULL DEFAULT '',
     tick TEXT NOT NULL
 );
 CREATE TABLE request_log (
     word TEXT PRIMARY KEY NOT NULL,
     last_request_day TEXT NOT NULL,
     last_request_at TEXT NOT NULL
 );
 CREATE TABLE version (version INTEGER NOT NULL);
 INSERT INTO version(version) VALUES(2);
 INSERT INTO words(word, synonym, antonym, definitions, examples, tick)
 VALUES('go', '<div>become</div>', '<div>come</div>', '[]', '', '2026-11-29T01:02:03Z');
)SQL";
        ASSERT_TRUE(legacy.exec(ddl, &error)) << error;
    }

    CacheDb db;
    ASSERT_TRUE(db.open(path, &error)) << error;
    WordRecord record;
    EXPECT_FALSE(db.getWord("go", &record, &error)) << error;

    ASSERT_TRUE(db.upsertWord("go", "[]", "<div>become</div>", "<div>come</div>",
                              "<div>go anywhere</div>", "[]", "",
                              "2026-11-30T00:00:00Z", &error)) << error;
    CacheDb reopened;
    ASSERT_TRUE(reopened.open(path, &error)) << error;
    ASSERT_TRUE(reopened.getWord("go", &record, &error)) << error;
    EXPECT_EQ(record.collocation, "<div>go anywhere</div>");
    EXPECT_EQ(record.synonym, "<div>become</div>");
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

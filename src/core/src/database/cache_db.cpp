#include "core/database/cache_db.h"

#include "core/util.h"

namespace WordHelper {
namespace {

constexpr int kSchemaVersion = 4;

// SQLite 的 ADD COLUMN 不支持 IF NOT EXISTS，先查表结构保证迁移可重复执行。
bool hasColumn(sqlite3* raw, const std::string& column, bool* ok, std::string* error) {
    Stmt stmt(raw, "PRAGMA table_info(words);");
    while (stmt.step()) {
        if (stmt.columnText(1) == column) {
            return true;
        }
    }
    if (stmt.failed()) {
        *ok = false;
        if (error) {
            *error = stmt.error();
        }
        return false;
    }
    return false;
}

bool addColumnIfMissing(Db& db, const std::string& column, const std::string& declaration,
                        std::string* error) {
    bool ok = true;
    if (hasColumn(db.raw(), column, &ok, error)) {
        return true;
    }
    if (!ok) {
        return false;
    }
    return db.exec("ALTER TABLE words ADD COLUMN " + column + " " + declaration + ";", error);
}

bool ensureSchema(Db& db, std::string* error) {
    if (!db.begin(error)) {
        return false;
    }
    const std::string ddl = R"SQL(
CREATE TABLE IF NOT EXISTS words (
    word        TEXT PRIMARY KEY NOT NULL,
    form        TEXT NOT NULL DEFAULT '[]',
    synonym     TEXT NOT NULL DEFAULT '',
    antonym     TEXT NOT NULL DEFAULT '',
    collocation TEXT NOT NULL DEFAULT '',
    definitions TEXT NOT NULL DEFAULT '[]',
    examples    TEXT NOT NULL DEFAULT '',
    tick        TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_words_tick ON words(tick);
CREATE TABLE IF NOT EXISTS request_log (
    word             TEXT PRIMARY KEY NOT NULL,
    last_request_day TEXT NOT NULL,
    last_request_at  TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_request_log_day ON request_log(last_request_day);
CREATE TABLE IF NOT EXISTS version (
    version INTEGER NOT NULL
);
INSERT INTO version(version) SELECT 1 WHERE NOT EXISTS (SELECT 1 FROM version);
)SQL";
    if (!db.exec(ddl, error)) {
        db.rollback();
        return false;
    }
    // 旧库补齐形态、同义词、反义词、搭配列；已存在时跳过，保证逐版本升级幂等。
    int current = 0;
    {
        Stmt version(db.raw(), "SELECT MAX(version) FROM version;");
        if (version.step()) {
            current = version.columnInt(0);
        }
        if (version.failed()) {
            if (error) {
                *error = version.error();
            }
            db.rollback();
            return false;
        }
    }
    if (current < kSchemaVersion) {
        if (!addColumnIfMissing(db, "form", "TEXT NOT NULL DEFAULT '[]'", error) ||
            !addColumnIfMissing(db, "synonym", "TEXT NOT NULL DEFAULT ''", error) ||
            !addColumnIfMissing(db, "antonym", "TEXT NOT NULL DEFAULT ''", error) ||
            !addColumnIfMissing(db, "collocation", "TEXT NOT NULL DEFAULT ''", error)) {
            db.rollback();
            return false;
        }
        // 新增的解析字段无法从旧缓存行回填；清空可重建缓存与请求记录，
        // 避免旧记录缺少 form/synonym/antonym/collocation 且因“同日限次”无法刷新。
        if (!db.exec("DELETE FROM words; DELETE FROM request_log;", error)) {
            db.rollback();
            return false;
        }
        const std::string upgrade =
            "UPDATE version SET version = " + std::to_string(kSchemaVersion) + ";";
        if (!db.exec(upgrade, error)) {
            db.rollback();
            return false;
        }
    }
    if (!db.commit(error)) {
        db.rollback();
        return false;
    }
    return true;
}

}  // namespace

bool CacheDb::open(const std::string& path, std::string* error) {
    if (!db_.open(path, error)) {
        return false;
    }
    return ensureSchema(db_, error);
}

bool CacheDb::requestDay(const std::string& word, std::string* day, std::string* error) {
    Stmt stmt(db_.raw(), "SELECT last_request_day FROM request_log WHERE word = ?;");
    stmt.bindText(1, word);
    if (stmt.step()) {
        if (day != nullptr) {
            *day = stmt.columnText(0);
        }
        return true;
    }
    if (stmt.failed()) {
        if (error) {
            *error = stmt.error();
        }
        return false;
    }
    return false;
}

bool CacheDb::recordRequest(const std::string& word, const std::string& day,
                            const std::string& requestedAt, std::string* error) {
    if (!db_.begin(error)) {
        return false;
    }
    Stmt stmt(db_.raw(),
              "INSERT INTO request_log(word, last_request_day, last_request_at) VALUES(?, ?, ?) "
              "ON CONFLICT(word) DO UPDATE SET last_request_day = excluded.last_request_day, "
              "last_request_at = excluded.last_request_at;");
    stmt.bindText(1, word);
    stmt.bindText(2, day);
    stmt.bindText(3, requestedAt);
    stmt.step();
    if (stmt.failed()) {
        if (error) {
            *error = stmt.error();
        }
        db_.rollback();
        return false;
    }
    return db_.commit(error);
}

bool CacheDb::getWord(const std::string& word, WordRecord* record, std::string* error) const {
    if (record == nullptr) {
        return false;
    }
    Stmt stmt(db_.raw(),
              "SELECT form, synonym, antonym, collocation, definitions, examples, tick "
              "FROM words WHERE word = ?;");
    stmt.bindText(1, word);
    if (stmt.step()) {
        record->form = stmt.columnText(0);
        record->synonym = stmt.columnText(1);
        record->antonym = stmt.columnText(2);
        record->collocation = stmt.columnText(3);
        record->definitions = stmt.columnText(4);
        record->examples = stmt.columnText(5);
        record->tick = stmt.columnText(6);
        return true;
    }
    if (stmt.failed()) {
        if (error) {
            *error = stmt.error();
        }
        return false;
    }
    return false;
}

bool CacheDb::upsertWord(const std::string& word, const std::string& form,
                         const std::string& synonym, const std::string& antonym,
                         const std::string& collocation, const std::string& definitions,
                         const std::string& examples, const std::string& tick,
                         std::string* error) {
    if (!db_.begin(error)) {
        return false;
    }
    Stmt stmt(db_.raw(),
              "INSERT INTO words(word, form, synonym, antonym, collocation, definitions, "
              "examples, tick) VALUES(?, ?, ?, ?, ?, ?, ?, ?) "
              "ON CONFLICT(word) DO UPDATE SET form = excluded.form, "
              "synonym = excluded.synonym, antonym = excluded.antonym, "
              "collocation = excluded.collocation, definitions = excluded.definitions, "
              "examples = excluded.examples, tick = excluded.tick;");
    stmt.bindText(1, word);
    stmt.bindText(2, form);
    stmt.bindText(3, synonym);
    stmt.bindText(4, antonym);
    stmt.bindText(5, collocation);
    stmt.bindText(6, definitions);
    stmt.bindText(7, examples);
    stmt.bindText(8, tick);
    stmt.step();
    if (stmt.failed()) {
        if (error) {
            *error = stmt.error();
        }
        db_.rollback();
        return false;
    }
    return db_.commit(error);
}

}  // namespace WordHelper

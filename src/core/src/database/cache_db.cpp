#include "core/database/cache_db.h"

namespace WordHelper {
namespace {

constexpr int kSchemaVersion = 5;

bool ensureSchema(Db& db, std::string* error) {
    if (!db.begin(error)) {
        return false;
    }
    const std::string ddl = R"SQL(
CREATE TABLE IF NOT EXISTS words (
    word         TEXT PRIMARY KEY NOT NULL,
    phonetic     TEXT NOT NULL DEFAULT '{}',
    definitions  TEXT NOT NULL DEFAULT '{}',
    word_content TEXT NOT NULL DEFAULT '',
    tick         TEXT NOT NULL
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
        // cache.db 可重建；不考虑旧版本兼容，直接清空可恢复数据后重建表结构。
        if (!db.exec("DROP TABLE IF EXISTS words; DROP TABLE IF EXISTS request_log; DROP TABLE IF EXISTS version;", error)) {
            db.rollback();
            return false;
        }
        if (!db.exec(ddl, error)) {
            db.rollback();
            return false;
        }
        if (!db.exec("UPDATE version SET version = 5;", error)) {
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
              "SELECT phonetic, definitions, word_content, tick FROM words WHERE word = ?;");
    stmt.bindText(1, word);
    if (stmt.step()) {
        record->phonetic = stmt.columnText(0);
        record->definitions = stmt.columnText(1);
        record->wordContent = stmt.columnText(2);
        record->tick = stmt.columnText(3);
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

bool CacheDb::upsertWord(const std::string& word, const std::string& phonetic,
                         const std::string& definitions, const std::string& wordContent,
                         const std::string& tick, std::string* error) {
    if (!db_.begin(error)) {
        return false;
    }
    Stmt stmt(db_.raw(),
              "INSERT INTO words(word, phonetic, definitions, word_content, tick) "
              "VALUES(?, ?, ?, ?, ?) "
              "ON CONFLICT(word) DO UPDATE SET phonetic = excluded.phonetic, "
              "definitions = excluded.definitions, word_content = excluded.word_content, "
              "tick = excluded.tick;");
    stmt.bindText(1, word);
    stmt.bindText(2, phonetic);
    stmt.bindText(3, definitions);
    stmt.bindText(4, wordContent);
    stmt.bindText(5, tick);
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

bool CacheDb::listWords(std::vector<CachedWordRow>* rows, std::string* error) const {
    if (rows == nullptr) return false;
    rows->clear();
    Stmt stmt(db_.raw(),
              "SELECT word, definitions, phonetic, tick FROM words ORDER BY tick DESC, word ASC;");
    while (stmt.step()) {
        CachedWordRow row;
        row.word = stmt.columnText(0);
        row.definitions = stmt.columnText(1);
        row.phonetic = stmt.columnText(2);
        row.tick = stmt.columnText(3);
        rows->push_back(std::move(row));
    }
    if (stmt.failed()) {
        if (error) *error = stmt.error();
        return false;
    }
    return true;
}

}  // namespace WordHelper

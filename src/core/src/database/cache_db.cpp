#include "core/database/cache_db.h"

#include "core/util.h"

namespace WordHelper {
namespace {

constexpr int kSchemaVersion = 1;

bool ensureSchema(Db& db, std::string* error) {
    if (!db.begin(error)) {
        return false;
    }
    const std::string ddl = R"SQL(
CREATE TABLE IF NOT EXISTS words (
    word        TEXT PRIMARY KEY NOT NULL,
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
    // 迁移按版本逐步升级；当前只有版本 1，后续在此追加 IF NOT EXISTS 语句。
    Stmt version(db.raw(), "SELECT MAX(version) FROM version;");
    int current = 0;
    if (version.step()) {
        current = version.columnInt(0);
    }
    (void)current;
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
    Stmt stmt(db_.raw(), "SELECT definitions, examples, tick FROM words WHERE word = ?;");
    stmt.bindText(1, word);
    if (stmt.step()) {
        record->definitions = stmt.columnText(0);
        record->examples = stmt.columnText(1);
        record->tick = stmt.columnText(2);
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

bool CacheDb::upsertWord(const std::string& word, const std::string& definitions,
                         const std::string& examples, const std::string& tick,
                         std::string* error) {
    if (!db_.begin(error)) {
        return false;
    }
    Stmt stmt(db_.raw(),
              "INSERT INTO words(word, definitions, examples, tick) VALUES(?, ?, ?, ?) "
              "ON CONFLICT(word) DO UPDATE SET definitions = excluded.definitions, "
              "examples = excluded.examples, tick = excluded.tick;");
    stmt.bindText(1, word);
    stmt.bindText(2, definitions);
    stmt.bindText(3, examples);
    stmt.bindText(4, tick);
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

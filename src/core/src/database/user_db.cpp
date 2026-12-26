#include "core/database/user_db.h"

#include <utility>

namespace WordHelper {
namespace {

constexpr int kSchemaVersion = 3;

bool execOrRollback(Db& db, const std::string& sql, std::string* error) {
    if (!db.exec(sql, error)) {
        db.rollback();
        return false;
    }
    return true;
}

bool setSettingInternal(Db& db, const std::string& key, const std::string& value, std::string* error) {
    Stmt stmt(db.raw(),
              "INSERT INTO settings(key, value) VALUES(?, ?) "
              "ON CONFLICT(key) DO UPDATE SET value = excluded.value;");
    stmt.bindText(1, key);
    stmt.bindText(2, value);
    stmt.step();
    if (stmt.failed()) {
        if (error) *error = stmt.error();
        return false;
    }
    return true;
}

bool getSettingInternal(const Db& db, const std::string& key, std::string* value, bool* found,
                        std::string* error) {
    if (found) *found = false;
    Stmt stmt(db.raw(), "SELECT value FROM settings WHERE key = ?;");
    stmt.bindText(1, key);
    if (stmt.step()) {
        if (value) *value = stmt.columnText(0);
        if (found) *found = true;
        return true;
    }
    if (stmt.failed()) {
        if (error) *error = stmt.error();
        return false;
    }
    return true;
}

bool upsertPlanInternal(Db& db, const ReviewPlanRow& plan, std::string* error) {
    Stmt stmt(db.raw(),
              "INSERT INTO review_plan(word, due_at, interval_days, stage, repetition, "
              "stability, updated_at) VALUES(?, ?, ?, ?, ?, ?, ?) "
              "ON CONFLICT(word) DO UPDATE SET due_at = excluded.due_at, "
              "interval_days = excluded.interval_days, stage = excluded.stage, "
              "repetition = excluded.repetition, stability = excluded.stability, "
              "updated_at = excluded.updated_at;");
    stmt.bindText(1, plan.word);
    stmt.bindText(2, plan.dueAt);
    stmt.bindDouble(3, plan.intervalDays);
    stmt.bindInt(4, plan.stage);
    stmt.bindInt(5, plan.repetition);
    stmt.bindDouble(6, plan.stability);
    stmt.bindText(7, plan.updatedAt);
    stmt.step();
    if (stmt.failed()) {
        if (error) *error = stmt.error();
        return false;
    }
    return true;
}

bool ensureSchema(Db& db, std::string* error) {
    if (!db.begin(error)) return false;

    const std::string baseDdl = R"SQL(
CREATE TABLE IF NOT EXISTS word_meta (
    word           TEXT PRIMARY KEY NOT NULL,
    note           TEXT NOT NULL,
    note_updated_at TEXT NOT NULL,
    created_at     TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS review_plan (
    word          TEXT PRIMARY KEY NOT NULL,
    due_at        TEXT NOT NULL,
    interval_days REAL NOT NULL DEFAULT 0,
    stage         INTEGER NOT NULL DEFAULT 0,
    repetition    INTEGER NOT NULL DEFAULT 0,
    stability     REAL NOT NULL DEFAULT 1.0,
    updated_at    TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_review_plan_due ON review_plan(due_at);
CREATE TABLE IF NOT EXISTS review_records (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    word        TEXT NOT NULL,
    reviewed_at TEXT NOT NULL,
    grade       INTEGER NOT NULL
);
CREATE INDEX IF NOT EXISTS idx_review_records_word ON review_records(word);
CREATE TABLE IF NOT EXISTS settings (
    key   TEXT PRIMARY KEY NOT NULL,
    value TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS version (
    version INTEGER NOT NULL
);
INSERT INTO version(version) SELECT 1 WHERE NOT EXISTS (SELECT 1 FROM version);
)SQL";
    if (!execOrRollback(db, baseDdl, error)) return false;

    int current = 0;
    {
        Stmt version(db.raw(), "SELECT MAX(version) FROM version;");
        if (version.step()) current = version.columnInt(0);
        if (version.failed()) {
            if (error) *error = version.error();
            db.rollback();
            return false;
        }
    }

    // v1 -> v2: settings table + defaults
    if (current < 2) {
        if (!execOrRollback(db, "CREATE TABLE IF NOT EXISTS settings (key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL);", error)) return false;
        bool found = false; std::string value;
        if (!getSettingInternal(db, "quiz_types", &value, &found, error)) { db.rollback(); return false; }
        if (!found && !setSettingInternal(db, "quiz_types", "1,2,3,4", error)) { db.rollback(); return false; }
        found = false;
        if (!getSettingInternal(db, "quiz_language", &value, &found, error)) { db.rollback(); return false; }
        if (!found && !setSettingInternal(db, "quiz_language", "Chinese", error)) { db.rollback(); return false; }
        found = false;
        if (!getSettingInternal(db, "quiz_option_count", &value, &found, error)) { db.rollback(); return false; }
        if (!found && !setSettingInternal(db, "quiz_option_count", "4", error)) { db.rollback(); return false; }
        current = 2;
    }

    // v2 -> v3: ensure review_strategy default, do not touch review_plan rows.
    if (current < 3) {
        bool found = false; std::string value;
        if (!getSettingInternal(db, "review_strategy", &value, &found, error)) { db.rollback(); return false; }
        if (!found && !setSettingInternal(db, "review_strategy", "Steps", error)) { db.rollback(); return false; }
        current = 3;
    }

    // ensure defaults exist even if version row was already ahead/odd (idempotent safety)
    {
        bool found = false; std::string value;
        if (!getSettingInternal(db, "quiz_types", &value, &found, error)) { db.rollback(); return false; }
        if (!found && !setSettingInternal(db, "quiz_types", "1,2,3,4", error)) { db.rollback(); return false; }
        found = false; if (!getSettingInternal(db, "quiz_language", &value, &found, error)) { db.rollback(); return false; }
        if (!found && !setSettingInternal(db, "quiz_language", "Chinese", error)) { db.rollback(); return false; }
        found = false; if (!getSettingInternal(db, "quiz_option_count", &value, &found, error)) { db.rollback(); return false; }
        if (!found && !setSettingInternal(db, "quiz_option_count", "4", error)) { db.rollback(); return false; }
        found = false; if (!getSettingInternal(db, "review_strategy", &value, &found, error)) { db.rollback(); return false; }
        if (!found && !setSettingInternal(db, "review_strategy", "Steps", error)) { db.rollback(); return false; }
    }

    Stmt upd(db.raw(), "UPDATE version SET version = ?;");
    upd.bindInt(1, kSchemaVersion);
    upd.step();
    if (upd.failed()) {
        if (error) *error = upd.error();
        db.rollback();
        return false;
    }

    return db.commit(error);
}

}  // namespace

bool UserDb::open(const std::string& path, std::string* error) {
    if (!db_.open(path, error)) {
        return false;
    }
    return ensureSchema(db_, error);
}

bool UserDb::getNote(const std::string& word, NoteRecord* note, std::string* error) const {
    if (note == nullptr) return false;
    Stmt stmt(db_.raw(), "SELECT note, note_updated_at, created_at FROM word_meta WHERE word = ?;");
    stmt.bindText(1, word);
    if (stmt.step()) {
        note->note = stmt.columnText(0);
        note->noteUpdatedAt = stmt.columnText(1);
        note->createdAt = stmt.columnText(2);
        return true;
    }
    if (stmt.failed()) { if (error) *error = stmt.error(); return false; }
    return false;
}

bool UserDb::saveNote(const std::string& word, const std::string& note,
                      const std::string& nowUtc, std::string* error) {
    if (!db_.begin(error)) return false;
    Stmt stmt(db_.raw(), note.empty()
                             ? "DELETE FROM word_meta WHERE word = ?;"
                             : "INSERT INTO word_meta(word, note, note_updated_at, created_at) "
                               "VALUES(?, ?, ?, ?) ON CONFLICT(word) DO UPDATE SET "
                               "note = excluded.note, note_updated_at = excluded.note_updated_at;");
    stmt.bindText(1, word);
    if (!note.empty()) { stmt.bindText(2, note); stmt.bindText(3, nowUtc); stmt.bindText(4, nowUtc); }
    stmt.step();
    if (stmt.failed()) { if (error) *error = stmt.error(); db_.rollback(); return false; }
    return db_.commit(error);
}

bool UserDb::getPlan(const std::string& word, ReviewPlanRow* plan, std::string* error) const {
    if (plan == nullptr) return false;
    Stmt stmt(db_.raw(),
              "SELECT word, due_at, interval_days, stage, repetition, stability, updated_at "
              "FROM review_plan WHERE word = ?;");
    stmt.bindText(1, word);
    if (stmt.step()) {
        plan->word = stmt.columnText(0); plan->dueAt = stmt.columnText(1);
        plan->intervalDays = stmt.columnDouble(2); plan->stage = stmt.columnInt(3);
        plan->repetition = stmt.columnInt(4); plan->stability = stmt.columnDouble(5);
        plan->updatedAt = stmt.columnText(6);
        return true;
    }
    if (stmt.failed()) { if (error) *error = stmt.error(); return false; }
    return false;
}

bool UserDb::upsertPlan(const ReviewPlanRow& plan, std::string* error) {
    if (!db_.begin(error)) return false;
    if (!upsertPlanInternal(db_, plan, error)) { db_.rollback(); return false; }
    return db_.commit(error);
}

bool UserDb::deletePlan(const std::string& word, std::string* error) {
    if (!db_.begin(error)) return false;
    Stmt stmt(db_.raw(), "DELETE FROM review_plan WHERE word = ?;");
    stmt.bindText(1, word);
    stmt.step();
    if (stmt.failed()) { if (error) *error = stmt.error(); db_.rollback(); return false; }
    return db_.commit(error);
}

bool UserDb::listPlans(std::vector<ReviewPlanRow>* rows, std::string* error) const {
    if (rows == nullptr) return false;
    rows->clear();
    Stmt stmt(db_.raw(),
              "SELECT word, due_at, interval_days, stage, repetition, stability, updated_at "
              "FROM review_plan ORDER BY due_at;");
    while (stmt.step()) {
        ReviewPlanRow row;
        row.word = stmt.columnText(0); row.dueAt = stmt.columnText(1);
        row.intervalDays = stmt.columnDouble(2); row.stage = stmt.columnInt(3);
        row.repetition = stmt.columnInt(4); row.stability = stmt.columnDouble(5);
        row.updatedAt = stmt.columnText(6);
        rows->push_back(row);
    }
    if (stmt.failed()) { if (error) *error = stmt.error(); return false; }
    return true;
}

bool UserDb::insertReviewRecord(const std::string& word, const std::string& reviewedAt,
                                ReviewGrade grade, std::string* error) {
    if (!db_.begin(error)) return false;
    Stmt stmt(db_.raw(), "INSERT INTO review_records(word, reviewed_at, grade) VALUES(?, ?, ?);");
    stmt.bindText(1, word); stmt.bindText(2, reviewedAt); stmt.bindInt(3, static_cast<int>(grade));
    stmt.step();
    if (stmt.failed()) { if (error) *error = stmt.error(); db_.rollback(); return false; }
    return db_.commit(error);
}

bool UserDb::dueWords(const std::string& nowUtc, std::vector<ReviewPlanRow>* rows,
                      std::string* error) const {
    if (rows == nullptr) return false;
    rows->clear();
    Stmt stmt(db_.raw(),
              "SELECT word, due_at, interval_days, stage, repetition, stability, updated_at "
              "FROM review_plan WHERE due_at <= ? ORDER BY due_at;");
    stmt.bindText(1, nowUtc);
    while (stmt.step()) {
        ReviewPlanRow row;
        row.word = stmt.columnText(0); row.dueAt = stmt.columnText(1);
        row.intervalDays = stmt.columnDouble(2); row.stage = stmt.columnInt(3);
        row.repetition = stmt.columnInt(4); row.stability = stmt.columnDouble(5);
        row.updatedAt = stmt.columnText(6);
        rows->push_back(row);
    }
    if (stmt.failed()) { if (error) *error = stmt.error(); return false; }
    return true;
}

bool UserDb::getSetting(const std::string& key, std::string* value, std::string* error) const {
    bool found = false;
    if (!getSettingInternal(db_, key, value, &found, error)) return false;
    return found;
}

bool UserDb::setSetting(const std::string& key, const std::string& value, std::string* error) {
    if (!db_.begin(error)) return false;
    if (!setSettingInternal(db_, key, value, error)) { db_.rollback(); return false; }
    return db_.commit(error);
}

bool UserDb::getSettings(std::vector<std::pair<std::string, std::string>>* rows, std::string* error) const {
    if (rows == nullptr) return false;
    rows->clear();
    Stmt stmt(db_.raw(), "SELECT key, value FROM settings;");
    while (stmt.step()) rows->emplace_back(stmt.columnText(0), stmt.columnText(1));
    if (stmt.failed()) { if (error) *error = stmt.error(); return false; }
    return true;
}

bool UserDb::replacePlansAndSetting(const std::vector<ReviewPlanRow>& plans, const std::string& key,
                                    const std::string& value, std::string* error) {
    if (!db_.begin(error)) return false;
    for (const auto& plan : plans) {
        if (!upsertPlanInternal(db_, plan, error)) { db_.rollback(); return false; }
    }
    if (!setSettingInternal(db_, key, value, error)) { db_.rollback(); return false; }
    return db_.commit(error);
}

}  // namespace WordHelper

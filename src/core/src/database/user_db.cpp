#include "core/database/user_db.h"

namespace WordHelper {
namespace {

bool ensureSchema(Db& db, std::string* error) {
    if (!db.begin(error)) {
        return false;
    }
    const std::string ddl = R"SQL(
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
CREATE TABLE IF NOT EXISTS version (
    version INTEGER NOT NULL
);
INSERT INTO version(version) SELECT 1 WHERE NOT EXISTS (SELECT 1 FROM version);
)SQL";
    if (!db.exec(ddl, error)) {
        db.rollback();
        return false;
    }
    // 后续版本迁移在此按 user_version 逐条追加，禁止删除注解与复习记录。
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
    if (note == nullptr) {
        return false;
    }
    Stmt stmt(db_.raw(),
              "SELECT note, note_updated_at, created_at FROM word_meta WHERE word = ?;");
    stmt.bindText(1, word);
    if (stmt.step()) {
        note->note = stmt.columnText(0);
        note->noteUpdatedAt = stmt.columnText(1);
        note->createdAt = stmt.columnText(2);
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

bool UserDb::saveNote(const std::string& word, const std::string& note,
                      const std::string& nowUtc, std::string* error) {
    if (!db_.begin(error)) {
        return false;
    }
    Stmt stmt(db_.raw(), note.empty()
                             ? "DELETE FROM word_meta WHERE word = ?;"
                             : "INSERT INTO word_meta(word, note, note_updated_at, created_at) "
                               "VALUES(?, ?, ?, ?) ON CONFLICT(word) DO UPDATE SET "
                               "note = excluded.note, note_updated_at = excluded.note_updated_at;");
    stmt.bindText(1, word);
    if (!note.empty()) {
        stmt.bindText(2, note);
        stmt.bindText(3, nowUtc);
        stmt.bindText(4, nowUtc);
    }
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

bool UserDb::getPlan(const std::string& word, ReviewPlanRow* plan, std::string* error) {
    if (plan == nullptr) {
        return false;
    }
    Stmt stmt(db_.raw(),
              "SELECT word, due_at, interval_days, stage, repetition, stability, updated_at "
              "FROM review_plan WHERE word = ?;");
    stmt.bindText(1, word);
    if (stmt.step()) {
        plan->word = stmt.columnText(0);
        plan->dueAt = stmt.columnText(1);
        plan->intervalDays = stmt.columnDouble(2);
        plan->stage = stmt.columnInt(3);
        plan->repetition = stmt.columnInt(4);
        plan->stability = stmt.columnDouble(5);
        plan->updatedAt = stmt.columnText(6);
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

bool UserDb::upsertPlan(const ReviewPlanRow& plan, std::string* error) {
    if (!db_.begin(error)) {
        return false;
    }
    Stmt stmt(db_.raw(),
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
        if (error) {
            *error = stmt.error();
        }
        db_.rollback();
        return false;
    }
    return db_.commit(error);
}

bool UserDb::insertReviewRecord(const std::string& word, const std::string& reviewedAt,
                                ReviewGrade grade, std::string* error) {
    if (!db_.begin(error)) {
        return false;
    }
    Stmt stmt(db_.raw(),
              "INSERT INTO review_records(word, reviewed_at, grade) VALUES(?, ?, ?);");
    stmt.bindText(1, word);
    stmt.bindText(2, reviewedAt);
    stmt.bindInt(3, static_cast<int>(grade));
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

bool UserDb::dueWords(const std::string& nowUtc, std::vector<ReviewPlanRow>* rows,
                      std::string* error) const {
    if (rows == nullptr) {
        return false;
    }
    rows->clear();
    Stmt stmt(db_.raw(),
              "SELECT word, due_at, interval_days, stage, repetition, stability, updated_at "
              "FROM review_plan WHERE due_at <= ? ORDER BY due_at;");
    stmt.bindText(1, nowUtc);
    while (stmt.step()) {
        ReviewPlanRow row;
        row.word = stmt.columnText(0);
        row.dueAt = stmt.columnText(1);
        row.intervalDays = stmt.columnDouble(2);
        row.stage = stmt.columnInt(3);
        row.repetition = stmt.columnInt(4);
        row.stability = stmt.columnDouble(5);
        row.updatedAt = stmt.columnText(6);
        rows->push_back(row);
    }
    if (stmt.failed()) {
        if (error) {
            *error = stmt.error();
        }
        return false;
    }
    return true;
}

}  // namespace WordHelper

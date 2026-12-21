#include "core/database/db.h"

namespace WordHelper {

Db::~Db() {
    close();
}

bool Db::open(const std::string& path, std::string* error) {
    close();
    const int rc = sqlite3_open(path.c_str(), &db_);
    if (rc != SQLITE_OK) {
        if (error) {
            *error = std::string("打开数据库失败：") + sqlite3_errmsg(db_);
        }
        close();
        return false;
    }
    return true;
}

void Db::close() {
    if (db_ != nullptr) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

bool Db::exec(const std::string& sql, std::string* error) {
    char* message = nullptr;
    const int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &message);
    if (rc != SQLITE_OK) {
        if (error) {
            *error = message != nullptr ? message : sqlite3_errmsg(db_);
        }
        sqlite3_free(message);
        return false;
    }
    sqlite3_free(message);
    return true;
}

bool Db::begin(std::string* error) {
    return exec("BEGIN TRANSACTION;", error);
}

bool Db::commit(std::string* error) {
    return exec("COMMIT;", error);
}

bool Db::rollback() {
    return exec("ROLLBACK;", nullptr);
}

Stmt::Stmt(sqlite3* db, const std::string& sql) {
    const int rc = sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt_, nullptr);
    if (rc != SQLITE_OK) {
        failed_ = true;
        error_ = db != nullptr ? sqlite3_errmsg(db) : "数据库未打开";
        stmt_ = nullptr;
    }
}

Stmt::~Stmt() {
    if (stmt_ != nullptr) {
        sqlite3_finalize(stmt_);
    }
}

void Stmt::bindText(int index, const std::string& value) {
    if (stmt_ == nullptr) {
        return;
    }
    const int rc = sqlite3_bind_text(stmt_, index, value.data(),
                                     static_cast<int>(value.size()), SQLITE_TRANSIENT);
    if (rc != SQLITE_OK) {
        failed_ = true;
        error_ = sqlite3_errmsg(sqlite3_db_handle(stmt_));
    }
}

void Stmt::bindInt(int index, int value) {
    if (stmt_ == nullptr) {
        return;
    }
    const int rc = sqlite3_bind_int(stmt_, index, value);
    if (rc != SQLITE_OK) {
        failed_ = true;
        error_ = sqlite3_errmsg(sqlite3_db_handle(stmt_));
    }
}

void Stmt::bindDouble(int index, double value) {
    if (stmt_ == nullptr) {
        return;
    }
    const int rc = sqlite3_bind_double(stmt_, index, value);
    if (rc != SQLITE_OK) {
        failed_ = true;
        error_ = sqlite3_errmsg(sqlite3_db_handle(stmt_));
    }
}

bool Stmt::step() {
    if (stmt_ == nullptr) {
        return false;
    }
    const int rc = sqlite3_step(stmt_);
    if (rc == SQLITE_ROW) {
        return true;
    }
    if (rc != SQLITE_DONE) {
        failed_ = true;
        error_ = sqlite3_errmsg(sqlite3_db_handle(stmt_));
    }
    return false;
}

std::string Stmt::columnText(int index) const {
    if (stmt_ == nullptr) {
        return {};
    }
    const unsigned char* text = sqlite3_column_text(stmt_, index);
    if (text == nullptr) {
        return {};
    }
    return reinterpret_cast<const char*>(text);
}

int Stmt::columnInt(int index) const {
    return stmt_ != nullptr ? sqlite3_column_int(stmt_, index) : 0;
}

double Stmt::columnDouble(int index) const {
    return stmt_ != nullptr ? sqlite3_column_double(stmt_, index) : 0.0;
}

}  // namespace WordHelper

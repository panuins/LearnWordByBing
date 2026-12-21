#pragma once

#include <string>

#include <sqlite3.h>

namespace WordHelper {

// SQLite C API 的薄封装，所有 SQL 仍只允许出现在 database 层。
class Db {
public:
    Db() = default;
    ~Db();

    Db(const Db&) = delete;
    Db& operator=(const Db&) = delete;

    bool open(const std::string& path, std::string* error);
    void close();
    bool isOpen() const { return db_ != nullptr; }
    sqlite3* raw() const { return db_; }

    bool exec(const std::string& sql, std::string* error);
    bool begin(std::string* error);
    bool commit(std::string* error);
    bool rollback();

private:
    sqlite3* db_ = nullptr;
};

class Stmt {
public:
    Stmt(sqlite3* db, const std::string& sql);
    ~Stmt();

    Stmt(const Stmt&) = delete;
    Stmt& operator=(const Stmt&) = delete;

    bool valid() const { return stmt_ != nullptr; }
    bool failed() const { return failed_; }
    const std::string& error() const { return error_; }

    void bindText(int index, const std::string& value);
    void bindInt(int index, int value);
    void bindDouble(int index, double value);

    // 返回 true 表示读到一行；false 表示结束或出错（用 failed()/error() 区分）。
    bool step();
    std::string columnText(int index) const;
    int columnInt(int index) const;
    double columnDouble(int index) const;

private:
    sqlite3_stmt* stmt_ = nullptr;
    bool failed_ = false;
    std::string error_;
};

}  // namespace WordHelper

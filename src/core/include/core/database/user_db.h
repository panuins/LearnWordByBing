#pragma once

#include <string>
#include <vector>

#include "core/database/db.h"
#include "core/model.h"

namespace WordHelper {

struct NoteRecord {
    std::string note;
    std::string noteUpdatedAt;
    std::string createdAt;
};

struct ReviewPlanRow {
    std::string word;
    std::string dueAt;
    double intervalDays = 0.0;
    int stage = 0;
    int repetition = 0;
    double stability = 1.0;
    std::string updatedAt;
};

// userdata.db：用户注解与复习数据，不得因 cache.db 重建而丢失，schema 版本 1。
class UserDb {
public:
    bool open(const std::string& path, std::string* error);
    bool isOpen() const { return db_.isOpen(); }

    bool getNote(const std::string& word, NoteRecord* note, std::string* error) const;
    // note 为空时删除该行。
    bool saveNote(const std::string& word, const std::string& note,
                  const std::string& nowUtc, std::string* error);

    bool getPlan(const std::string& word, ReviewPlanRow* plan, std::string* error);
    bool upsertPlan(const ReviewPlanRow& plan, std::string* error);
    bool insertReviewRecord(const std::string& word, const std::string& reviewedAt,
                            ReviewGrade grade, std::string* error);

    bool dueWords(const std::string& nowUtc, std::vector<ReviewPlanRow>* rows,
                  std::string* error) const;

private:
    Db db_;
};

}  // namespace WordHelper

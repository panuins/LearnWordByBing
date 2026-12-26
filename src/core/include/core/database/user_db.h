#pragma once

#include <string>
#include <utility>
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

// userdata.db：用户注解与复习数据，不得因 cache.db 重建而丢失。
class UserDb {
public:
    bool open(const std::string& path, std::string* error);
    bool isOpen() const { return db_.isOpen(); }

    bool getNote(const std::string& word, NoteRecord* note, std::string* error) const;
    // note 为空时删除该行。
    bool saveNote(const std::string& word, const std::string& note,
                  const std::string& nowUtc, std::string* error);

    bool getPlan(const std::string& word, ReviewPlanRow* plan, std::string* error) const;
    bool upsertPlan(const ReviewPlanRow& plan, std::string* error);
    bool deletePlan(const std::string& word, std::string* error);
    bool listPlans(std::vector<ReviewPlanRow>* rows, std::string* error) const;
    bool insertReviewRecord(const std::string& word, const std::string& reviewedAt,
                            ReviewGrade grade, std::string* error);
    bool dueWords(const std::string& nowUtc, std::vector<ReviewPlanRow>* rows,
                  std::string* error) const;

    bool getSetting(const std::string& key, std::string* value, std::string* error) const;
    bool setSetting(const std::string& key, const std::string& value, std::string* error);
    bool getSettings(std::vector<std::pair<std::string, std::string>>* rows, std::string* error) const;
    // 策略切换：在一个事务内更新全部 review_plan 并写入 setting，失败整体回滚。
    bool replacePlansAndSetting(const std::vector<ReviewPlanRow>& plans, const std::string& key,
                                const std::string& value, std::string* error);

private:
    Db db_;
};

}  // namespace WordHelper

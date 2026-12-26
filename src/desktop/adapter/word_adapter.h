#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

#include "core/word_service.h"
#include "qt_platform.h"

struct QuizQuestionDto {
    int type = 0;
    int language = 0;
    QString word;
    QString prompt;
    QString audioFile;
    bool requireSpelling = false;
    bool requireMeaningChoice = false;
    QStringList options;
    QList<bool> optionCorrect;
};

// core 与 Qt UI 之间的唯一桥梁：只做类型转换与信号槽调度，不写 SQL / 网络 / 解析。
class WordAdapter : public QObject {
    Q_OBJECT

public:
    explicit WordAdapter(QObject* parent = nullptr);

    bool isReady() const { return m_service.isReady(); }
    QString initializationError() const;
    bool quizFinished() const { return m_service.quizSessionFinished(); }

public slots:
    void lookup(const QString& word, bool manualRefresh);
    void loadCachedWord(const QString& word);
    void saveNote(const QString& word, const QString& note);
    void setRecitePlan(const QString& word, bool inPlan);
    void refreshCachedWordList();
    void refreshReviewList();
    void getQuizSettings();
    void saveQuizSettings(const QStringList& enabledTypes, const QString& language, int optionCount);
    void getReviewStrategy();
    void switchReviewStrategy(const QString& strategy);
    void startQuiz();
    void nextQuizQuestion();
    void submitQuizAnswer(const QString& spelling, int optionIndex);

signals:
    void lookupFinished(const QString& word, const QString& html, const QString& note, bool inPlan,
                        bool failed, const QString& error);
    void cachedWordReady(const QString& word, const QString& html, const QString& note, bool inPlan,
                         bool hasCache, const QString& error);
    void cachedWordListReady(const QStringList& words, const QStringList& notes,
                             const QList<bool>& inPlans, const QList<bool>& hasCache);
    void reviewListReady(const QStringList& words, const QStringList& notes,
                         const QStringList& htmls);
    void quizSettingsReady(const QStringList& enabledTypes, const QString& language, int optionCount);
    void reviewStrategyReady(const QString& strategy);
    void reviewStrategyChanged(const QString& strategy);
    void quizQuestionReady(int type, int language, const QString& word, const QString& prompt,
                           const QString& audioFile, bool requireSpelling, bool requireMeaningChoice,
                           const QStringList& options, const QList<bool>& optionCorrect,
                           bool finished, const QString& error);
    void quizAnswerResult(bool correct, bool spellingCorrect, bool meaningCorrect,
                          const QString& correctSpelling, const QString& correctMeaning,
                          bool finished, const QString& error);
    void noteSaved(const QString& word);
    void recitePlanSaved(const QString& word, bool inPlan);
    void errorOccurred(const QString& message);

private:
    QtPlatformContext m_context;
    WordHelper::WordService m_service;
    WordHelper::QuizQuestion m_lastQuiz;
    bool m_hasQuiz = false;
};

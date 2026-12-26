#pragma once

#include <QMainWindow>
#include <QStringList>
#include <QButtonGroup>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QStandardItemModel>
#include <QStyledItemDelegate>

#include "adapter/audio_player.h"
#include "adapter/word_adapter.h"
#include "ui_main_window.h"

class MainWindow : public QMainWindow, private Ui::MainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onLookup();
    void onRefresh();
    void onSaveLookupNote();
    void onSaveReviewNote();
    void onLookupFinished(const QString& word, const QString& html, const QString& note, bool inPlan,
                          bool failed, const QString& error);
    void onCachedWordReady(const QString& word, const QString& html, const QString& note, bool inPlan,
                           bool hasCache, const QString& error);
    void onCachedWordListReady(const QStringList& words, const QStringList& notes,
                               const QList<bool>& inPlans, const QList<bool>& hasCache);
    void onReviewSelectionChanged();
    void onReviewItemChanged(QStandardItem* item);
    void onLookupReciteToggled(bool checked);
    void onSaveSettings();
    void onStrategyChangedByUser();
    void onNextQuiz();
    void onSubmitQuiz();
    void onQuizQuestionReady(int type, int language, const QString& word, const QString& prompt,
                             const QString& audioFile, bool requireSpelling, bool requireMeaningChoice,
                             const QStringList& options, const QList<bool>& optionCorrect,
                             bool finished, const QString& error);
    void onQuizAnswerResult(bool correct, bool spellingCorrect, bool meaningCorrect,
                            const QString& correctSpelling, const QString& correctMeaning,
                            bool finished, const QString& error);

private:
    void setQuizButtons(bool showSubmit, bool showNext, bool finished);
    void showQuizFinished(const QString& message);
    void applyWordEditImePreference();
    QString currentLookupWord() const;
    QString currentReviewWord() const;
    void showCachedWordRow(int row);
    void loadSelectedReviewWord();
    void refreshSettingsUi();
    void playQuizAudio();

    WordAdapter* m_adapter = nullptr;
    QStandardItemModel* m_reviewModel = nullptr;
    QStringList m_cachedWords;
    QStringList m_cachedNotes;
    QList<bool> m_cachedInPlans;
    QList<bool> m_cachedHasCache;
    QString m_currentReviewHtml;
    bool m_wordEditImeSwitchedToChinese = false;
    bool m_syncingReciteUi = false;
    bool m_syncingSettingsUi = false;

    // Quiz UI (created in code to keep .ui minimal)
    QLabel* m_quizPromptLabel = nullptr;
    QLabel* m_quizTypeLabel = nullptr;
    QPushButton* m_quizPlayAudioButton = nullptr;
    QLineEdit* m_quizSpellingEdit = nullptr;
    QWidget* m_quizOptionsWidget = nullptr;
    QButtonGroup* m_quizOptionGroup = nullptr;
    QList<QRadioButton*> m_quizOptionButtons;
    QPushButton* m_quizSubmitButton = nullptr;
    QPushButton* m_quizNextButton = nullptr;
    QLabel* m_quizResultLabel = nullptr;
    QString m_quizAudioSource;
    QuizAudioPlayer m_quizAudioPlayer;
    bool m_quizRequireSpelling = false;
    bool m_quizRequireMeaningChoice = false;
    bool m_quizHasQuestion = false;
    bool m_quizSubmitted = false;
};

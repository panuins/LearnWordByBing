#pragma once

#include <QMainWindow>
#include <QStringList>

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
    void onReviewGrade(int grade);
    void onLookupFinished(const QString& word, const QString& html, const QString& note,
                          const QString& error);
    void onReviewListReady(const QStringList& words, const QStringList& notes,
                           const QStringList& htmls);
    void onReviewItemClicked(QListWidgetItem* item);

private:
    void applyWordEditImePreference();

    QString currentLookupWord() const;
    QString currentReviewWord() const;
    void showReviewRow(int row);

    WordAdapter* m_adapter = nullptr;
    QStringList m_reviewWords;
    QStringList m_reviewNotes;
    QStringList m_reviewHtmls;
    bool m_wordEditImeSwitchedToChinese = false;
};

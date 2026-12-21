#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

#include "core/word_service.h"
#include "qt_platform.h"

// core 与 Qt UI 之间的唯一桥梁：只做类型转换与信号槽调度，不写 SQL / 网络 / 解析。
class WordAdapter : public QObject {
    Q_OBJECT

public:
    explicit WordAdapter(QObject* parent = nullptr);

    bool isReady() const { return m_service.isReady(); }
    QString initializationError() const;

public slots:
    void lookup(const QString& word, bool manualRefresh);
    void saveNote(const QString& word, const QString& note);
    void submitReview(const QString& word, int grade);
    void refreshReviewList();

signals:
    void lookupFinished(const QString& word, const QString& html, const QString& note,
                        const QString& error);
    void reviewListReady(const QStringList& words, const QStringList& notes,
                         const QStringList& htmls);
    void noteSaved(const QString& word);
    void errorOccurred(const QString& message);

private:
    QtPlatformContext m_context;
    WordHelper::WordService m_service;
};

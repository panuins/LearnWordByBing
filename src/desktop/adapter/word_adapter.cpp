#include "word_adapter.h"

#include <QMetaObject>
#include <Qt>

#include "core/util.h"

namespace {

QString fromUtf8(const std::string& value) {
    return QString::fromUtf8(value.data(), static_cast<int>(value.size()));
}

std::string toUtf8(const QString& value) {
    const QByteArray bytes = value.toUtf8();
    return std::string(bytes.constData(), static_cast<size_t>(bytes.size()));
}

}  // namespace

WordAdapter::WordAdapter(QObject* parent)
    : QObject(parent), m_context(this), m_service(m_context) {}

QString WordAdapter::initializationError() const {
    return fromUtf8(m_service.initializationError());
}

void WordAdapter::lookup(const QString& word, bool manualRefresh) {
    const std::string request = toUtf8(word);
    m_service.lookup(request, manualRefresh,
                     [this, word, request](std::optional<WordHelper::WordEntry> entry,
                                            std::string error) {
                         const QString html =
                             entry.has_value() ? fromUtf8(m_service.renderHtml(*entry)) : QString();
                         const QString reportedWord =
                             entry.has_value() ? fromUtf8(entry->word) : word;
                         std::string noteError;
                         const std::string noteWord =
                             entry.has_value() ? entry->word : WordHelper::normalizeWord(request);
                         const QString note = fromUtf8(m_service.getNote(noteWord, &noteError));
                         const QString message = fromUtf8(error);
                         QMetaObject::invokeMethod(
                             this,
                             [this, reportedWord, html, note, message]() {
                                 emit lookupFinished(reportedWord, html, note, message);
                             },
                             Qt::QueuedConnection);
                     });
}

void WordAdapter::saveNote(const QString& word, const QString& note) {
    std::string error;
    m_service.saveNote(toUtf8(word), toUtf8(note), &error);
    if (!error.empty()) {
        emit errorOccurred(fromUtf8(error));
        return;
    }
    emit noteSaved(word);
}

void WordAdapter::submitReview(const QString& word, int grade) {
    const int clamped = qBound(0, grade, 3);
    std::string error;
    m_service.submitReview(toUtf8(word), static_cast<WordHelper::ReviewGrade>(clamped), &error);
    if (!error.empty()) {
        emit errorOccurred(fromUtf8(error));
        return;
    }
    refreshReviewList();
}

void WordAdapter::refreshReviewList() {
    std::string error;
    const auto summaries = m_service.reviewList(&error);
    if (!error.empty()) {
        emit errorOccurred(fromUtf8(error));
        return;
    }
    QStringList words;
    QStringList notes;
    QStringList htmls;
    for (const auto& item : summaries) {
        words << fromUtf8(item.word);
        notes << fromUtf8(item.note);
        htmls << fromUtf8(item.html);
    }
    QMetaObject::invokeMethod(
        this,
        [this, words, notes, htmls]() { emit reviewListReady(words, notes, htmls); },
        Qt::QueuedConnection);
}

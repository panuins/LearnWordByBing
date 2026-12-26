#include "word_adapter.h"

#include <QMetaObject>
#include <Qt>

#include <algorithm>

#include "core/render/render.h"
#include "core/util.h"

namespace {

QString fromUtf8(const std::string& value) {
    return QString::fromUtf8(value.data(), static_cast<int>(value.size()));
}

std::string toUtf8(const QString& value) {
    const QByteArray bytes = value.toUtf8();
    return std::string(bytes.constData(), static_cast<size_t>(bytes.size()));
}

QString strategyName(WordHelper::ReviewStrategy strategy) {
    return strategy == WordHelper::ReviewStrategy::Retention ? QStringLiteral("Retention")
                                                             : QStringLiteral("Steps");
}

WordHelper::ReviewStrategy strategyFromName(const QString& value) {
    return value.trimmed().compare(QStringLiteral("Retention"), Qt::CaseInsensitive) == 0
               ? WordHelper::ReviewStrategy::Retention
               : WordHelper::ReviewStrategy::Steps;
}

QString languageName(WordHelper::QuizLanguage language) {
    return language == WordHelper::QuizLanguage::English ? QStringLiteral("English")
                                                         : QStringLiteral("Chinese");
}

WordHelper::QuizLanguage languageFromName(const QString& value) {
    return value.trimmed().compare(QStringLiteral("English"), Qt::CaseInsensitive) == 0
               ? WordHelper::QuizLanguage::English
               : WordHelper::QuizLanguage::Chinese;
}

QStringList typesToNames(const std::vector<WordHelper::QuizType>& types) {
    QStringList out;
    for (auto t : types) out << QString::number(static_cast<int>(t));
    return out;
}

std::vector<WordHelper::QuizType> typesFromNames(const QStringList& names) {
    std::vector<WordHelper::QuizType> out;
    for (const QString& n : names) {
        bool ok = false;
        const int v = n.trimmed().toInt(&ok);
        if (!ok || v < 1 || v > 4) continue;
        const auto t = static_cast<WordHelper::QuizType>(v);
        if (std::find(out.begin(), out.end(), t) == out.end()) out.push_back(t);
    }
    if (out.empty()) {
        out = {WordHelper::QuizType::WordToMeaning, WordHelper::QuizType::AudioToWordAndMeaning,
               WordHelper::QuizType::MeaningToWordTyping, WordHelper::QuizType::MeaningToWordChoice};
    }
    return out;
}

}  // namespace

WordAdapter::WordAdapter(QObject* parent)
    : QObject(parent), m_service(m_context) {}

QString WordAdapter::initializationError() const {
    return fromUtf8(m_service.initializationError());
}

void WordAdapter::lookup(const QString& word, bool manualRefresh) {
    const std::string request = toUtf8(word);
    m_service.lookupWithPlan(request, manualRefresh,
                     [this, word, request](WordHelper::LookupResult result) {
                         const QString message = fromUtf8(result.error);
                         // 有词条（含离线缓存回退）正常渲染；无词条且伴随错误则显示失败页
                         const bool failed = !result.entry.has_value() && !result.error.empty();
                         const QString html =
                             result.entry.has_value()
                                 ? fromUtf8(m_service.renderHtml(*result.entry))
                                 : (failed ? fromUtf8(WordHelper::renderErrorHtml(request, result.error))
                                           : QString());
                         const QString reportedWord =
                             result.entry.has_value() ? fromUtf8(result.entry->word) : word;
                         std::string noteError;
                         const std::string noteWord =
                             result.entry.has_value() ? result.entry->word : WordHelper::normalizeWord(request);
                         const QString note = failed ? QString() : fromUtf8(m_service.getNote(noteWord, &noteError));
                         const bool inPlan = failed ? false : result.inRecitePlan;
                         QMetaObject::invokeMethod(
                             this,
                             [this, reportedWord, html, note, inPlan, failed, message]() {
                                 emit lookupFinished(reportedWord, html, note, inPlan, failed, message);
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

void WordAdapter::setRecitePlan(const QString& word, bool inPlan) {
    std::string error;
    m_service.setRecitePlan(toUtf8(word), inPlan, &error);
    if (!error.empty()) {
        emit errorOccurred(fromUtf8(error));
        return;
    }
    emit recitePlanSaved(word, inPlan);
}

void WordAdapter::loadCachedWord(const QString& word) {
    const std::string request = toUtf8(word);
    std::string error;
    const auto detail = m_service.cachedWord(request, &error);
    const QString html = detail.entry.has_value() ? fromUtf8(m_service.renderHtml(*detail.entry)) : QString();
    const QString reportedWord = detail.entry.has_value() ? fromUtf8(detail.entry->word) : word;
    const QString note = fromUtf8(detail.note);
    const bool inPlan = detail.inRecitePlan;
    const bool hasCache = detail.entry.has_value();
    const QString message = fromUtf8(error);
    QMetaObject::invokeMethod(
        this,
        [this, reportedWord, html, note, inPlan, hasCache, message]() {
            emit cachedWordReady(reportedWord, html, note, inPlan, hasCache, message);
        },
        Qt::QueuedConnection);
}

void WordAdapter::refreshCachedWordList() {
    std::string error;
    const auto items = m_service.cachedWordList(&error);
    if (!error.empty()) {
        emit errorOccurred(fromUtf8(error));
        return;
    }
    QStringList words;
    QStringList notes;
    QList<bool> inPlans;
    QList<bool> hasCache;
    for (const auto& item : items) {
        words << fromUtf8(item.word);
        notes << fromUtf8(item.note);
        inPlans << item.inRecitePlan;
        hasCache << item.hasCache;
    }
    QMetaObject::invokeMethod(
        this,
        [this, words, notes, inPlans, hasCache]() {
            emit cachedWordListReady(words, notes, inPlans, hasCache);
        },
        Qt::QueuedConnection);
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

void WordAdapter::getQuizSettings() {
    std::string error;
    const auto settings = m_service.getQuizSettings(&error);
    if (!error.empty()) {
        emit errorOccurred(fromUtf8(error));
        return;
    }
    emit quizSettingsReady(typesToNames(settings.enabledTypes), languageName(settings.language),
                           settings.optionCount);
}

void WordAdapter::saveQuizSettings(const QStringList& enabledTypes, const QString& language, int optionCount) {
    WordHelper::QuizSettings settings;
    settings.enabledTypes = typesFromNames(enabledTypes);
    settings.language = languageFromName(language);
    settings.optionCount = optionCount;
    std::string error;
    m_service.saveQuizSettings(settings, &error);
    if (!error.empty()) {
        emit errorOccurred(fromUtf8(error));
        return;
    }
    getQuizSettings();
}

void WordAdapter::getReviewStrategy() {
    std::string error;
    const auto strategy = m_service.getReviewStrategy(&error);
    if (!error.empty()) {
        emit errorOccurred(fromUtf8(error));
        return;
    }
    emit reviewStrategyReady(strategyName(strategy));
}

void WordAdapter::switchReviewStrategy(const QString& strategy) {
    std::string error;
    m_service.switchReviewStrategy(strategyFromName(strategy), &error);
    if (!error.empty()) {
        emit errorOccurred(fromUtf8(error));
        return;
    }
    emit reviewStrategyChanged(strategyName(strategyFromName(strategy)));
}

void WordAdapter::startQuiz() {
    std::string error;
    m_service.startQuizSession(&error);
    if (!error.empty()) {
        emit quizQuestionReady(0, 0, QString(), QString(), QString(), false, false,
                               QStringList(), QList<bool>(), true, fromUtf8(error));
        return;
    }
    nextQuizQuestion();
}

void WordAdapter::nextQuizQuestion() {
    std::string error;
    auto q = m_service.nextQuizQuestion(&error);
    if (!q.has_value()) {
        m_hasQuiz = false;
        emit quizQuestionReady(0, 0, QString(), QString(), QString(), false, false,
                               QStringList(), QList<bool>(), m_service.quizSessionFinished(),
                               fromUtf8(error));
        return;
    }
    m_lastQuiz = *q;
    m_hasQuiz = true;
    QStringList options;
    QList<bool> correct;
    for (const auto& o : q->options) { options << fromUtf8(o.text); correct << o.correct; }
    emit quizQuestionReady(static_cast<int>(q->type), static_cast<int>(q->language),
                           fromUtf8(q->word), fromUtf8(q->prompt), fromUtf8(q->audioFile),
                           q->requireSpelling, q->requireMeaningChoice, options, correct,
                           false, QString());
}

void WordAdapter::submitQuizAnswer(const QString& spelling, int optionIndex) {
    if (!m_hasQuiz) {
        emit quizAnswerResult(false, false, false, QString(), QString(),
                              m_service.quizSessionFinished(), QStringLiteral("当前没有题目"));
        return;
    }
    WordHelper::QuizAnswer a;
    a.spelling = toUtf8(spelling);
    a.optionIndex = optionIndex;
    std::string error;
    const auto r = m_service.submitQuizAnswer(m_lastQuiz, a, &error);
    m_hasQuiz = false;
    emit quizAnswerResult(r.correct, r.spellingCorrect, r.meaningCorrect,
                          fromUtf8(r.correctSpelling), fromUtf8(r.correctMeaning),
                          m_service.quizSessionFinished(), fromUtf8(error));
}


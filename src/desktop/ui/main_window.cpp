#include "main_window.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QStandardItem>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyle>
#include <QStyleOptionButton>
#include <QItemSelectionModel>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineUrlRequestInterceptor>

#ifdef Q_OS_WIN
#include <windows.h>
#include <imm.h>
#ifndef IMC_GETCONVERSIONMODE
#define IMC_GETCONVERSIONMODE 0x0001
#endif
#ifndef IMC_SETCONVERSIONMODE
#define IMC_SETCONVERSIONMODE 0x0002
#endif
#endif

#include <functional>
#include <utility>

namespace {

class ReciteCheckDelegate : public QStyledItemDelegate {
public:
    explicit ReciteCheckDelegate(QObject* parent = nullptr) : QStyledItemDelegate(parent) {}

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override {
        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        const bool checked = (opt.checkState == Qt::Checked);
        opt.features &= ~QStyleOptionViewItem::HasCheckIndicator;
        opt.checkState = Qt::Unchecked;

        QStyle* style = opt.widget ? opt.widget->style() : QApplication::style();
        style->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, painter, opt.widget);

        QStyleOptionButton cb;
        cb.rect = checkBoxRect(option);
        cb.state = QStyle::State_Enabled | (checked ? QStyle::State_On : QStyle::State_Off);
        if (opt.state & QStyle::State_MouseOver) cb.state |= QStyle::State_MouseOver;
        style->drawControl(QStyle::CE_CheckBox, &cb, painter, opt.widget);

        QRect textRect = opt.rect;
        textRect.setLeft(cb.rect.right() + 6);
        textRect.setRight(opt.rect.right() - 4);
        const QString text = opt.text;
        style->drawItemText(painter, textRect, Qt::AlignVCenter | Qt::AlignLeft, opt.palette,
                            (opt.state & QStyle::State_Enabled) != 0, text,
                            (opt.state & QStyle::State_Selected) ? QPalette::HighlightedText
                                                                 : QPalette::Text);
    }

    bool editorEvent(QEvent* event, QAbstractItemModel* model,
                     const QStyleOptionViewItem& option, const QModelIndex& index) override {
        if (!(index.flags() & Qt::ItemIsUserCheckable) || (index.flags() & Qt::ItemIsEnabled) == 0) {
            return false;
        }
        const QRect rect = checkBoxRect(option);
        if (event->type() == QEvent::MouseButtonRelease) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton && rect.contains(me->pos())) {
                const auto current = static_cast<Qt::CheckState>(index.data(Qt::CheckStateRole).toInt());
                return model->setData(index,
                                      current == Qt::Checked ? Qt::Unchecked : Qt::Checked,
                                      Qt::CheckStateRole);
            }
        } else if (event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (ke->key() == Qt::Key_Space || ke->key() == Qt::Key_Select) {
                const auto current = static_cast<Qt::CheckState>(index.data(Qt::CheckStateRole).toInt());
                return model->setData(index,
                                      current == Qt::Checked ? Qt::Unchecked : Qt::Checked,
                                      Qt::CheckStateRole);
            }
        }
        return false;
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QSize s = QStyledItemDelegate::sizeHint(option, index);
        QStyleOptionButton cb;
        const QRect indicator = QApplication::style()->subElementRect(QStyle::SE_CheckBoxIndicator, &cb);
        s.setHeight(qMax(s.height(), indicator.height() + 6));
        s.setWidth(s.width() + indicator.width() + 10);
        return s;
    }

private:
    static QRect checkBoxRect(const QStyleOptionViewItem& option) {
        QStyleOptionButton cb;
        const QStyle* style = option.widget ? option.widget->style() : QApplication::style();
        const QRect indicator = style->subElementRect(QStyle::SE_CheckBoxIndicator, &cb, option.widget);
        QRect r = indicator;
        r.moveLeft(option.rect.left() + 4);
        r.moveTop(option.rect.top() + (option.rect.height() - r.height()) / 2);
        return r;
    }
};

bool isAllowedLocalFile(const QString& path) {
    const QString root =
        QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)) +
        QStringLiteral("/");
    return path.startsWith(root, Qt::CaseInsensitive);
}

const QUrl& contentBaseUrl() {
    static const QUrl base(QStringLiteral("qrc:///wordhelper/"));
    return base;
}

class ResourceInterceptor : public QWebEngineUrlRequestInterceptor {
public:
    explicit ResourceInterceptor(QObject* parent = nullptr)
        : QWebEngineUrlRequestInterceptor(parent) {}

    void interceptRequest(QWebEngineUrlRequestInfo& info) override {
        const QUrl url = info.requestUrl();
        const QString scheme = url.scheme();
        if (scheme == QStringLiteral("qrc") || scheme == QStringLiteral("data") ||
            scheme == QStringLiteral("blob") || scheme == QStringLiteral("about")) {
            return;
        }
        if (scheme == QStringLiteral("file")) {
            if (isAllowedLocalFile(url.toLocalFile())) return;
            info.block(true);
            return;
        }
        if ((scheme == QStringLiteral("https") || scheme == QStringLiteral("http")) &&
            (url.host() == QStringLiteral("cn.bing.com") ||
             url.host() == QStringLiteral("www.bing.com")) &&
            url.path().startsWith(QStringLiteral("/dict/mediamp3"), Qt::CaseInsensitive)) {
            return;
        }
        info.block(true);
    }
};

class LookupPage : public QWebEnginePage {
public:
    using Handler = std::function<void(const QString&)>;
    LookupPage(QObject* parent, Handler handler)
        : QWebEnginePage(parent), handler_(std::move(handler)) {}

protected:
    bool acceptNavigationRequest(const QUrl& url, NavigationType type, bool) override {
        if (type == NavigationType::NavigationTypeTyped) return true;
        if (url.scheme() == QStringLiteral("wordhelper") && url.host() == QStringLiteral("lookup")) {
            const QUrlQuery q(url);
            const QString word = q.queryItemValue(QStringLiteral("word"), QUrl::FullyDecoded);
            if (!word.isEmpty() && handler_) handler_(word);
            return false;
        }
        if (url.scheme() == QStringLiteral("qrc") || url.scheme() == QStringLiteral("data") ||
            url.scheme() == QStringLiteral("blob") || url.scheme() == QStringLiteral("about")) {
            return true;
        }
        if (url.scheme() == QStringLiteral("file") && isAllowedLocalFile(url.toLocalFile())) {
            return true;
        }
        // 阻止外部网页跳转
        return false;
    }

private:
    Handler handler_;
};

void configureView(QWebEngineView* view, std::function<void(const QString&)> onLookup) {
    auto* page = new LookupPage(view, std::move(onLookup));
    view->setPage(page);
    auto* settings = view->settings();
    settings->setAttribute(QWebEngineSettings::JavascriptEnabled, true);
    settings->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, true);
    settings->setAttribute(QWebEngineSettings::AutoLoadImages, true);
    settings->setAttribute(QWebEngineSettings::PlaybackRequiresUserGesture, false);
}

}  // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    QWebEngineProfile::defaultProfile()->setUrlRequestInterceptor(
        new ResourceInterceptor(QCoreApplication::instance()));
    setupUi(this);

    m_adapter = new WordAdapter(this);
    if (!m_adapter->isReady()) {
        QMessageBox::warning(this, tr("初始化失败"), m_adapter->initializationError());
    }

    wordEdit->installEventFilter(this);

    configureView(lookupContentView, [this](const QString& word) {
        wordEdit->setText(word);
        onLookup();
    });
    configureView(reviewContentView, [this](const QString& word) {
        wordEdit->setText(word);
        onLookup();
        tabWidget->setCurrentWidget(tabLookup);
    });
    reviewSplitter->setStretchFactor(0, 1);
    reviewSplitter->setStretchFactor(1, 3);

    m_reviewModel = new QStandardItemModel(this);
    reviewListView->setModel(m_reviewModel);
    reviewListView->setItemDelegate(new ReciteCheckDelegate(reviewListView));
    reviewListView->setSelectionMode(QAbstractItemView::SingleSelection);
    reviewListView->setSelectionBehavior(QAbstractItemView::SelectRows);

    connect(lookupButton, &QPushButton::clicked, this, &MainWindow::onLookup);
    connect(refreshButton, &QPushButton::clicked, this, &MainWindow::onRefresh);
    connect(saveLookupNoteButton, &QPushButton::clicked, this, &MainWindow::onSaveLookupNote);
    connect(saveReviewNoteButton, &QPushButton::clicked, this, &MainWindow::onSaveReviewNote);
    connect(wordEdit, &QLineEdit::returnPressed, this, &MainWindow::onLookup);
    connect(checkBox_recite, &QCheckBox::toggled, this, &MainWindow::onLookupReciteToggled);
    connect(saveSettingsButton, &QPushButton::clicked, this, &MainWindow::onSaveSettings);
    connect(radioSteps, &QRadioButton::toggled, this, [this](bool checked) { if (checked) onStrategyChangedByUser(); });
    connect(radioRetention, &QRadioButton::toggled, this, [this](bool checked) { if (checked) onStrategyChangedByUser(); });

    // Quiz tab UI (code-built; keeps .ui small)
    {
        auto* quizLayout = qobject_cast<QVBoxLayout*>(tabQuiz->layout());
        if (!quizLayout) {
            quizLayout = new QVBoxLayout(tabQuiz);
        }
        // clear placeholder label/button from .ui if present
        if (quizHintLabel) quizHintLabel->setText(tr("从背诵计划中抽题。全部正确才算通过；任意错误算未通过。"));
        if (startQuizButton) {
            startQuizButton->setText(tr("开始复习"));
            startQuizButton->show();
        }

        m_quizTypeLabel = new QLabel(tabQuiz);
        m_quizTypeLabel->setText(tr("题型：-"));
        quizLayout->insertWidget(1, m_quizTypeLabel);

        m_quizPromptLabel = new QLabel(tabQuiz);
        m_quizPromptLabel->setWordWrap(true);
        m_quizPromptLabel->setText(tr("点击“开始复习”开始今天的复习。"));
        QFont f = m_quizPromptLabel->font();
        f.setPointSize(f.pointSize() + 2);
        f.setBold(true);
        m_quizPromptLabel->setFont(f);
        quizLayout->insertWidget(2, m_quizPromptLabel);

        m_quizPlayAudioButton = new QPushButton(tr("播放发音"), tabQuiz);
        m_quizPlayAudioButton->setVisible(false);
        quizLayout->insertWidget(3, m_quizPlayAudioButton);

        m_quizSpellingEdit = new QLineEdit(tabQuiz);
        m_quizSpellingEdit->setPlaceholderText(tr("在此输入单词拼写"));
        m_quizSpellingEdit->setVisible(false);
        quizLayout->insertWidget(4, m_quizSpellingEdit);

        m_quizOptionsWidget = new QWidget(tabQuiz);
        auto* optLayout = new QVBoxLayout(m_quizOptionsWidget);
        optLayout->setContentsMargins(0,0,0,0);
        m_quizOptionGroup = new QButtonGroup(m_quizOptionsWidget);
        m_quizOptionGroup->setExclusive(true);
        for (int i = 0; i < 6; ++i) {
            auto* rb = new QRadioButton(m_quizOptionsWidget);
            rb->setVisible(false);
            m_quizOptionGroup->addButton(rb, i);
            optLayout->addWidget(rb);
            m_quizOptionButtons.push_back(rb);
        }
        m_quizOptionsWidget->setVisible(false);
        quizLayout->insertWidget(5, m_quizOptionsWidget);

        auto* actionRow = new QHBoxLayout();
        m_quizSubmitButton = new QPushButton(tr("提交答案"), tabQuiz);
        m_quizNextButton = new QPushButton(tr("下一题"), tabQuiz);
        actionRow->addWidget(m_quizSubmitButton);
        actionRow->addWidget(m_quizNextButton);
        actionRow->addStretch();
        quizLayout->insertLayout(6, actionRow);

        m_quizResultLabel = new QLabel(tabQuiz);
        m_quizResultLabel->setWordWrap(true);
        m_quizResultLabel->setText(QString());
        quizLayout->insertWidget(7, m_quizResultLabel);

        m_quizSubmitButton->setVisible(false);
        m_quizNextButton->setVisible(false);

        connect(startQuizButton, &QPushButton::clicked, this, [this]() {
            m_quizResultLabel->clear();
            m_adapter->startQuiz();
        });
        connect(m_quizNextButton, &QPushButton::clicked, this, &MainWindow::onNextQuiz);
        connect(m_quizSubmitButton, &QPushButton::clicked, this, &MainWindow::onSubmitQuiz);
        connect(m_quizPlayAudioButton, &QPushButton::clicked, this, &MainWindow::playQuizAudio);
    }

    connect(m_adapter, &WordAdapter::lookupFinished, this, &MainWindow::onLookupFinished);
    connect(m_adapter, &WordAdapter::cachedWordReady, this, &MainWindow::onCachedWordReady);
    connect(m_adapter, &WordAdapter::cachedWordListReady, this, &MainWindow::onCachedWordListReady);
    connect(m_adapter, &WordAdapter::quizSettingsReady, this,
            [this](const QStringList& enabledTypes, const QString& language, int optionCount) {
                m_syncingSettingsUi = true;
                const QString t = enabledTypes.isEmpty() ? QStringLiteral("1") : enabledTypes.front();
                radioType1->setChecked(t == QStringLiteral("1") || (t != QStringLiteral("2") && t != QStringLiteral("3") && t != QStringLiteral("4")));
                radioType2->setChecked(t == QStringLiteral("2"));
                radioType3->setChecked(t == QStringLiteral("3"));
                radioType4->setChecked(t == QStringLiteral("4"));
                comboLanguage->setCurrentIndex(language.compare(QStringLiteral("English"), Qt::CaseInsensitive) == 0 ? 1 : 0);
                spinOptionCount->setValue(/*optionCount*/4);
                m_syncingSettingsUi = false;
            });
    connect(m_adapter, &WordAdapter::reviewStrategyReady, this, [this](const QString& strategy) {
        m_syncingSettingsUi = true;
        const bool retention = strategy.compare(QStringLiteral("Retention"), Qt::CaseInsensitive) == 0;
        radioRetention->setChecked(retention);
        radioSteps->setChecked(!retention);
        m_syncingSettingsUi = false;
    });
    connect(m_adapter, &WordAdapter::reviewStrategyChanged, this, [this](const QString& strategy) {
        m_syncingSettingsUi = true;
        const bool retention = strategy.compare(QStringLiteral("Retention"), Qt::CaseInsensitive) == 0;
        radioRetention->setChecked(retention);
        radioSteps->setChecked(!retention);
        m_syncingSettingsUi = false;
        statusBar()->showMessage(tr("复习策略已切换为 %1").arg(strategy));
    });
    connect(m_adapter, &WordAdapter::quizQuestionReady, this, &MainWindow::onQuizQuestionReady);
    connect(m_adapter, &WordAdapter::quizAnswerResult, this, &MainWindow::onQuizAnswerResult);
    connect(m_adapter, &WordAdapter::noteSaved, this, [this](const QString& word) {
        statusBar()->showMessage(tr("注解已保存：%1").arg(word));
        m_adapter->refreshCachedWordList();
    });
    connect(m_adapter, &WordAdapter::recitePlanSaved, this, [this](const QString& word, bool inPlan) {
        statusBar()->showMessage(inPlan ? tr("已加入背诵计划：%1").arg(word)
                                        : tr("已移出背诵计划：%1").arg(word));
        m_adapter->refreshCachedWordList();
    });
    connect(m_adapter, &WordAdapter::errorOccurred, this,
            [this](const QString& message) { statusBar()->showMessage(message); });
    connect(reviewListView->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex&, const QModelIndex&) { onReviewSelectionChanged(); });
    connect(m_reviewModel, &QStandardItemModel::itemChanged, this, &MainWindow::onReviewItemChanged);

    m_adapter->refreshCachedWordList();
    labelOptionCount->hide();
    spinOptionCount->hide();
    refreshSettingsUi();
}

QString MainWindow::currentLookupWord() const { return wordEdit->text().trimmed(); }

QString MainWindow::currentReviewWord() const {
    const QModelIndex idx = reviewListView ? reviewListView->currentIndex() : QModelIndex();
    if (!idx.isValid()) return {};
    const int row = idx.row();
    if (row < 0 || row >= m_cachedWords.size()) return {};
    return m_cachedWords[row];
}

void MainWindow::refreshSettingsUi() {
    m_adapter->getQuizSettings();
    m_adapter->getReviewStrategy();
}

void MainWindow::onLookup() {
    const QString word = currentLookupWord();
    if (word.isEmpty()) { statusBar()->showMessage(tr("请输入单词")); return; }
    statusBar()->showMessage(tr("正在查询：%1").arg(word));
    m_adapter->lookup(word, false);
}

void MainWindow::onRefresh() {
    const QString word = currentLookupWord();
    if (word.isEmpty()) { statusBar()->showMessage(tr("请输入单词")); return; }
    statusBar()->showMessage(tr("正在刷新：%1").arg(word));
    m_adapter->lookup(word, true);
}

void MainWindow::onSaveLookupNote() {
    const QString word = currentLookupWord();
    if (word.isEmpty()) { statusBar()->showMessage(tr("请先查询单词")); return; }
    m_adapter->saveNote(word, lookupNoteEdit->toPlainText());
}

void MainWindow::onSaveReviewNote() {
    const QString word = currentReviewWord();
    if (word.isEmpty()) { statusBar()->showMessage(tr("请先选择一个单词")); return; }
    m_adapter->saveNote(word, reviewNoteEdit->toPlainText());
}

void MainWindow::onLookupFinished(const QString& word, const QString& html,
                                  const QString& note, bool inPlan, bool failed,
                                  const QString& error) {
    if (!word.isEmpty()) wordEdit->setText(word);
    lookupNoteEdit->setPlainText(note);
    m_syncingReciteUi = true;
    checkBox_recite->setChecked(inPlan);
    checkBox_recite->setEnabled(!failed);
    m_syncingReciteUi = false;
    if (!html.isEmpty()) {
        lookupContentView->setHtml(html, contentBaseUrl());
        // 查询失败时不同步到复习页，避免把失败提示页当成词典内容显示
        if (!failed && !currentReviewWord().isEmpty() &&
            currentReviewWord().compare(word, Qt::CaseInsensitive) == 0) {
            reviewContentView->setHtml(html, contentBaseUrl());
            reviewNoteEdit->setPlainText(note);
        }
    }
    statusBar()->showMessage(error.isEmpty() ? tr("查询完成") : error);
    m_adapter->refreshCachedWordList();
}

void MainWindow::onCachedWordReady(const QString& word, const QString& html, const QString& note,
                                   bool inPlan, bool hasCache, const QString& error) {
    Q_UNUSED(note);
    Q_UNUSED(inPlan);
    if (currentReviewWord().isEmpty() || currentReviewWord().compare(word, Qt::CaseInsensitive) != 0) {
        return;
    }
    if (!html.isEmpty()) {
        reviewContentView->setHtml(html, contentBaseUrl());
    } else {
        reviewContentView->setHtml(QString(), contentBaseUrl());
        if (!hasCache) statusBar()->showMessage(tr("本地无缓存：%1").arg(word));
    }
    if (!error.isEmpty() && hasCache) statusBar()->showMessage(error);
}

void MainWindow::onCachedWordListReady(const QStringList& words, const QStringList& notes,
                                       const QList<bool>& inPlans, const QList<bool>& hasCache) {
    const QString previous = currentReviewWord();
    m_cachedWords = words;
    m_cachedNotes = notes;
    m_cachedInPlans = inPlans;
    m_cachedHasCache = hasCache;

    m_syncingReciteUi = true;
    m_reviewModel->clear();
    for (int i = 0; i < words.size(); ++i) {
        const QString label = notes[i].isEmpty() ? words[i]
                                                 : words[i] + QStringLiteral(" — ") + notes[i];
        auto* item = new QStandardItem(label);
        item->setEditable(false);
        item->setCheckable(true);
        item->setCheckState(inPlans.value(i) ? Qt::Checked : Qt::Unchecked);
        item->setData(words[i], Qt::UserRole + 1);
        m_reviewModel->appendRow(item);
    }
    m_syncingReciteUi = false;

    if (words.isEmpty()) {
        reviewWordLabel->setText(tr("当前没有已查单词"));
        reviewNoteEdit->clear();
        reviewContentView->setHtml(QString(), contentBaseUrl());
        return;
    }
    int target = previous.isEmpty() ? 0 : words.indexOf(previous);
    if (target < 0) target = 0;
    const QModelIndex idx = m_reviewModel->index(target, 0);
    reviewListView->setCurrentIndex(idx);
    showCachedWordRow(target);
    loadSelectedReviewWord();
}

void MainWindow::onReviewSelectionChanged() {
    const QModelIndex idx = reviewListView->currentIndex();
    if (!idx.isValid()) return;
    const int row = idx.row();
    if (row < 0 || row >= m_cachedWords.size()) return;
    showCachedWordRow(row);
    loadSelectedReviewWord();
}

void MainWindow::showCachedWordRow(int row) {
    if (row < 0 || row >= m_cachedWords.size()) return;
    reviewWordLabel->setText(tr("单词：%1").arg(m_cachedWords[row]));
    reviewNoteEdit->setPlainText(m_cachedNotes.value(row));
    if (m_currentReviewHtml.isEmpty() || currentReviewWord() != m_cachedWords[row]) {
        reviewContentView->setHtml(QString(), contentBaseUrl());
    }
}

void MainWindow::loadSelectedReviewWord() {
    const QString word = currentReviewWord();
    if (word.isEmpty()) return;
    // 复习/列表只读本地缓存，不触发网络请求。
    m_adapter->loadCachedWord(word);
}

void MainWindow::onReviewItemChanged(QStandardItem* item) {
    if (m_syncingReciteUi || !item) return;
    const int row = item->row();
    if (row < 0 || row >= m_cachedWords.size()) return;
    const bool inPlan = item->checkState() == Qt::Checked;
    if (m_cachedInPlans.value(row) == inPlan) return;
    m_cachedInPlans[row] = inPlan;
    m_adapter->setRecitePlan(m_cachedWords[row], inPlan);

    if (currentLookupWord().compare(m_cachedWords[row], Qt::CaseInsensitive) == 0) {
        m_syncingReciteUi = true;
        checkBox_recite->setChecked(inPlan);
        m_syncingReciteUi = false;
    }
}

void MainWindow::onLookupReciteToggled(bool checked) {
    if (m_syncingReciteUi) return;
    const QString word = currentLookupWord();
    if (word.isEmpty()) {
        m_syncingReciteUi = true;
        checkBox_recite->setChecked(false);
        m_syncingReciteUi = false;
        statusBar()->showMessage(tr("请先查询单词"));
        return;
    }
    for (int i = 0; i < m_cachedWords.size(); ++i) {
        if (m_cachedWords[i].compare(word, Qt::CaseInsensitive) == 0) {
            m_cachedInPlans[i] = checked;
            if (m_reviewModel) {
                if (auto* item = m_reviewModel->item(i)) {
                    m_syncingReciteUi = true;
                    item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
                    m_syncingReciteUi = false;
                }
            }
            break;
        }
    }
    m_adapter->setRecitePlan(word, checked);
}

void MainWindow::onSaveSettings() {
    QStringList enabled;
    if (radioType1->isChecked()) enabled << QStringLiteral("1");
    else if (radioType2->isChecked()) enabled << QStringLiteral("2");
    else if (radioType3->isChecked()) enabled << QStringLiteral("3");
    else if (radioType4->isChecked()) enabled << QStringLiteral("4");
    else enabled << QStringLiteral("1");
    const QString language = comboLanguage->currentIndex() == 1 ? QStringLiteral("English") : QStringLiteral("Chinese");
    m_adapter->saveQuizSettings(enabled, language, /*spinOptionCount->value()*/4);
    statusBar()->showMessage(tr("出题设置已保存"));
}

void MainWindow::onStrategyChangedByUser() {
    if (m_syncingSettingsUi) return;
    const QString target = radioRetention->isChecked() ? QStringLiteral("Retention") : QStringLiteral("Steps");
    const auto ret = QMessageBox::question(
        this, tr("切换复习策略"),
        tr("将按当前档位天数映射到新策略中不超过当前档位天数的最高档，可能改变后续复习间隔与到期时间。\n\n确认切换到 %1 吗？")
            .arg(target),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (ret != QMessageBox::Yes) {
        refreshSettingsUi();
        return;
    }
    m_adapter->switchReviewStrategy(target);
}

void MainWindow::setQuizButtons(bool showSubmit, bool showNext, bool finished) {
    m_quizSubmitButton->setVisible(showSubmit);
    m_quizSubmitButton->setEnabled(showSubmit);
    m_quizNextButton->setVisible(showNext);
    m_quizNextButton->setEnabled(showNext && !finished);
    m_quizNextButton->setText(tr("下一题"));
    if (startQuizButton) startQuizButton->setVisible(finished);
}

void MainWindow::showQuizFinished(const QString& message) {
    m_quizAudioPlayer.stop();
    m_quizHasQuestion = false;
    m_quizSubmitted = false;
    m_quizAudioSource.clear();
    m_quizSpellingEdit->setVisible(false);
    m_quizOptionsWidget->setVisible(false);
    m_quizPlayAudioButton->setVisible(false);
    m_quizTypeLabel->setText(tr("题型：-"));
    const QString text = message.isEmpty() ? tr("已完成今天的复习") : message;
    m_quizPromptLabel->setText(text);
    setQuizButtons(false, false, true);
    if (startQuizButton) startQuizButton->setText(tr("开始复习"));
    statusBar()->showMessage(text);
}

void MainWindow::onNextQuiz() {
    if (m_quizNextButton && !m_quizNextButton->isVisible()) return;
    m_quizAudioPlayer.stop();
    m_quizResultLabel->clear();
    m_quizSpellingEdit->clear();
    if (m_quizOptionGroup) {
        auto* checked = m_quizOptionGroup->checkedButton();
        if (checked) {
            m_quizOptionGroup->setExclusive(false);
            checked->setChecked(false);
            m_quizOptionGroup->setExclusive(true);
        }
    }
    setQuizButtons(false, false, false);
    m_adapter->nextQuizQuestion();
    statusBar()->showMessage(tr("正在出题..."));
}

void MainWindow::onSubmitQuiz() {
    if (!m_quizHasQuestion || m_quizSubmitted) return;
    int optionIndex = -1;
    if (m_quizRequireMeaningChoice && m_quizOptionGroup) {
        optionIndex = m_quizOptionGroup->checkedId();
    }
    const QString spelling = m_quizSpellingEdit ? m_quizSpellingEdit->text().trimmed() : QString();
    if (m_quizRequireSpelling && spelling.isEmpty()) {
        statusBar()->showMessage(tr("请先输入单词拼写"));
        return;
    }
    if (m_quizRequireMeaningChoice && optionIndex < 0) {
        statusBar()->showMessage(tr("请选择一个选项"));
        return;
    }
    // 每题只能提交一次：立即隐藏提交按钮并锁定作答区
    m_quizSubmitted = true;
    setQuizButtons(false, false, false);
    m_quizSpellingEdit->setEnabled(false);
    for (auto* rb : m_quizOptionButtons) rb->setEnabled(false);
    m_adapter->submitQuizAnswer(spelling, optionIndex);
}

void MainWindow::onQuizQuestionReady(int type, int language, const QString& word, const QString& prompt,
                                     const QString& audioFile, bool requireSpelling, bool requireMeaningChoice,
                                     const QStringList& options, const QList<bool>& optionCorrect,
                                     bool finished, const QString& error) {
    Q_UNUSED(word);
    Q_UNUSED(optionCorrect);
    m_quizAudioPlayer.stop();
    if (finished) {
        showQuizFinished(error.isEmpty() ? tr("已完成今天的复习") : error);
        return;
    }
    if (!error.isEmpty()) {
        m_quizHasQuestion = false;
        m_quizSubmitted = false;
        m_quizTypeLabel->setText(tr("题型：-"));
        m_quizPromptLabel->setText(tr("无法出题：%1").arg(error));
        m_quizPlayAudioButton->setVisible(false);
        m_quizSpellingEdit->setVisible(false);
        m_quizOptionsWidget->setVisible(false);
        setQuizButtons(false, false, false);
        statusBar()->showMessage(error);
        return;
    }

    m_quizHasQuestion = true;
    m_quizSubmitted = false;
    m_quizResultLabel->clear();
    m_quizRequireSpelling = requireSpelling;
    m_quizRequireMeaningChoice = requireMeaningChoice;
    m_quizAudioSource = audioFile;

    QString typeText;
    switch (type) {
        case 1: typeText = tr("看单词选释义"); break;
        case 2: typeText = tr("听发音：拼写 + 选释义"); break;
        case 3: typeText = tr("看释义拼写单词"); break;
        case 4: typeText = tr("看释义选单词"); break;
        default: typeText = tr("未知题型"); break;
    }
    const QString langText = (language == 1) ? tr("英文释义") : tr("中文释义");
    m_quizTypeLabel->setText(tr("题型：%1（%2）").arg(typeText, langText));
    m_quizPromptLabel->setText(type == 2 ? tr("请根据发音拼写单词，并选择正确释义。") : prompt);

    m_quizPlayAudioButton->setVisible(type == 2 && !audioFile.isEmpty());
    m_quizSpellingEdit->setVisible(requireSpelling);
    m_quizSpellingEdit->setEnabled(true);
    m_quizSpellingEdit->clear();

    const bool showOptions = requireMeaningChoice || type == 4;
    m_quizOptionsWidget->setVisible(showOptions);
    // 清除上一题选中状态：QButtonGroup 在 exclusive 模式下直接 setChecked(false)
    // 可能不生效（自动进入下一题时不会经过 onNextQuiz 的清理），因此先临时关闭 exclusive。
    if (m_quizOptionGroup) {
        const bool wasExclusive = m_quizOptionGroup->exclusive();
        m_quizOptionGroup->setExclusive(false);
        for (auto* rb : m_quizOptionButtons) rb->setChecked(false);
        m_quizOptionGroup->setExclusive(wasExclusive);
    }
    for (int i = 0; i < m_quizOptionButtons.size(); ++i) {
        auto* rb = m_quizOptionButtons[i];
        const bool visible = showOptions && i < options.size();
        rb->setVisible(visible);
        rb->setEnabled(visible);
        if (visible) rb->setText(options[i]);
        else rb->setText(QString());
    }
    setQuizButtons(true, false, false);
    statusBar()->showMessage(tr("题目已生成"));
    // 题型 2（听发音默写）：显示下一题后自动在程序内播放，无需手动点击
    if (type == 2 && !m_quizAudioSource.isEmpty()) {
        playQuizAudio();
    }
}

void MainWindow::playQuizAudio() {
    if (m_quizAudioSource.isEmpty()) return;
    QString error;
    if (m_quizAudioPlayer.play(m_quizAudioSource, &error)) {
        statusBar()->showMessage(tr("正在播放发音"));
    } else {
        statusBar()->showMessage(tr("音频播放失败：%1").arg(error));
    }
}

void MainWindow::onQuizAnswerResult(bool correct, bool spellingCorrect, bool meaningCorrect,
                                    const QString& correctSpelling, const QString& correctMeaning,
                                    bool finished, const QString& error) {
    QStringList parts;
    parts << (correct ? tr("通过") : tr("未通过"));
    if (m_quizRequireSpelling) parts << tr("拼写：%1").arg(spellingCorrect ? tr("正确") : tr("错误"));
    if (m_quizRequireMeaningChoice) parts << tr("释义：%1").arg(meaningCorrect ? tr("正确") : tr("错误"));
    parts << tr("正确单词：%1").arg(correctSpelling);
    if (!correctMeaning.isEmpty()) parts << tr("正确释义/答案：%1").arg(correctMeaning);
    if (!error.isEmpty()) parts << tr("记录复习结果失败：%1").arg(error);
    m_quizResultLabel->setText(parts.join(QStringLiteral("\n")));

    if (finished) {
        showQuizFinished(tr("已完成今天的复习"));
        return;
    }
    if (correct) {
        // 回答正确：立即进入下一题（不显示“下一题”按钮）
        statusBar()->showMessage(tr("回答正确，进入下一题"));
        setQuizButtons(false, false, false);
        m_adapter->nextQuizQuestion();
    } else {
        // 回答错误：由用户手动点击“下一题”；答错单词会在本轮结束后重测
        statusBar()->showMessage(tr("回答错误，完成本轮复习后将重新测试该单词"));
        setQuizButtons(false, true, false);
    }
}

namespace {
#ifdef Q_OS_WIN
HWND imeWindowHandleFor(QWidget* widget, bool preferCurrentFocus) {
    if (widget == nullptr) return nullptr;
    QWidget* window = widget->window();
    QWidget* target = window ? window : widget;
    target->winId();
    HWND hwnd = reinterpret_cast<HWND>(target->winId());
    if (!preferCurrentFocus) return hwnd;
    if (HWND focus = GetFocus()) {
        const DWORD focusPid = GetWindowThreadProcessId(focus, nullptr);
        const DWORD hwndPid = GetWindowThreadProcessId(hwnd, nullptr);
        if (focusPid == hwndPid) return focus;
    }
    return hwnd;
}

DWORD makeEnglishConversionMode(DWORD mode) {
    const DWORD cleared = mode & ~static_cast<DWORD>(
        IME_CMODE_NATIVE | IME_CMODE_CHINESE | IME_CMODE_KATAKANA | IME_CMODE_LANGUAGE |
        IME_CMODE_FULLSHAPE | IME_CMODE_SYMBOL | IME_CMODE_HANGUL | IME_CMODE_JAPANESE);
    return cleared | IME_CMODE_ALPHANUMERIC;
}

bool readImeConversionMode(HWND hwnd, DWORD& conversion) {
    conversion = 0;
    DWORD sentence = 0;
    if (HIMC himc = ImmGetContext(hwnd)) {
        const bool ok = ImmGetConversionStatus(himc, &conversion, &sentence) != FALSE;
        ImmReleaseContext(hwnd, himc);
        if (ok) return true;
    }
    if (HWND imeWnd = ImmGetDefaultIMEWnd(hwnd)) {
        const LRESULT mode = SendMessage(imeWnd, WM_IME_CONTROL, IMC_GETCONVERSIONMODE, 0);
        if (mode != 0) { conversion = static_cast<DWORD>(mode); return true; }
    }
    return false;
}

bool isChineseImeActive(HWND hwnd) {
    if (!hwnd) return false;
    const HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(hwnd, nullptr));
    const LANGID langId = static_cast<LANGID>(reinterpret_cast<UINT_PTR>(layout) & 0xFFFF);
    if (PRIMARYLANGID(langId) != LANG_CHINESE) return false;
    DWORD conversion = 0;
    if (!readImeConversionMode(hwnd, conversion)) return true;
    return (conversion & IME_CMODE_NATIVE) != 0;
}

void forceEnglishIme(HWND hwnd) {
    if (!hwnd) return;
    auto applyToContext = [](HWND contextHwnd) {
        if (!contextHwnd) return;
        HIMC himc = ImmGetContext(contextHwnd);
        if (!himc) return;
        DWORD conversion = 0;
        DWORD sentence = 0;
        if (ImmGetConversionStatus(himc, &conversion, &sentence)) {
            const DWORD next = makeEnglishConversionMode(conversion);
            if (next != conversion) ImmSetConversionStatus(himc, next, sentence);
        }
        ImmReleaseContext(contextHwnd, himc);
    };
    applyToContext(hwnd);
    if (HWND imeWnd = ImmGetDefaultIMEWnd(hwnd)) {
        applyToContext(imeWnd);
        const LRESULT mode = SendMessage(imeWnd, WM_IME_CONTROL, IMC_GETCONVERSIONMODE, 0);
        const DWORD next = makeEnglishConversionMode(static_cast<DWORD>(mode));
        SendMessage(imeWnd, WM_IME_CONTROL, IMC_SETCONVERSIONMODE, next);
    }
}
#endif
}  // namespace

void MainWindow::applyWordEditImePreference() {
#ifdef Q_OS_WIN
    if (m_wordEditImeSwitchedToChinese || !wordEdit->hasFocus()) return;
    forceEnglishIme(imeWindowHandleFor(wordEdit, true));
#else
    Q_UNUSED(this);
#endif
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == wordEdit) {
        if (event->type() == QEvent::FocusIn) {
            QTimer::singleShot(0, this, [this]() {
                applyWordEditImePreference();
                QTimer::singleShot(120, this, [this]() { applyWordEditImePreference(); });
            });
        }
#ifdef Q_OS_WIN
        if (event->type() == QEvent::FocusOut && !m_wordEditImeSwitchedToChinese) {
            if (isChineseImeActive(imeWindowHandleFor(wordEdit, false))) {
                m_wordEditImeSwitchedToChinese = true;
            }
        }
#endif
    }
    return QMainWindow::eventFilter(watched, event);
}

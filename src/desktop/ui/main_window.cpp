#include "main_window.h"

#include <QListWidgetItem>
#include <QMessageBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QUrl>
#include <QWebEngineSettings>

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setupUi(this);

    m_adapter = new WordAdapter(this);
    if (!m_adapter->isReady()) {
        QMessageBox::warning(this, tr("初始化失败"), m_adapter->initializationError());
    }

    // 内容仅用于显示，禁用脚本与远程图片自动加载；允许本地音频文件与远程音频回退。
    const auto configureView = [](QWebEngineView* view) {
        auto* settings = view->settings();
        settings->setAttribute(QWebEngineSettings::JavascriptEnabled, false);
        settings->setAttribute(QWebEngineSettings::AutoLoadImages, false);
        settings->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, true);
        settings->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);
    };
    configureView(lookupContentView);
    configureView(reviewContentView);
    reviewSplitter->setStretchFactor(0, 1);
    reviewSplitter->setStretchFactor(1, 3);

    connect(lookupButton, &QPushButton::clicked, this, &MainWindow::onLookup);
    connect(refreshButton, &QPushButton::clicked, this, &MainWindow::onRefresh);
    connect(saveLookupNoteButton, &QPushButton::clicked, this, &MainWindow::onSaveLookupNote);
    connect(saveReviewNoteButton, &QPushButton::clicked, this, &MainWindow::onSaveReviewNote);
    connect(refreshReviewButton, &QPushButton::clicked, m_adapter, &WordAdapter::refreshReviewList);
    connect(wordEdit, &QLineEdit::returnPressed, this, &MainWindow::onLookup);
    connect(reviewAgainButton, &QPushButton::clicked, this,
            [this]() { onReviewGrade(static_cast<int>(WordHelper::ReviewGrade::Again)); });
    connect(reviewHardButton, &QPushButton::clicked, this,
            [this]() { onReviewGrade(static_cast<int>(WordHelper::ReviewGrade::Hard)); });
    connect(reviewGoodButton, &QPushButton::clicked, this,
            [this]() { onReviewGrade(static_cast<int>(WordHelper::ReviewGrade::Good)); });
    connect(reviewEasyButton, &QPushButton::clicked, this,
            [this]() { onReviewGrade(static_cast<int>(WordHelper::ReviewGrade::Easy)); });

    connect(m_adapter, &WordAdapter::lookupFinished, this, &MainWindow::onLookupFinished);
    connect(m_adapter, &WordAdapter::reviewListReady, this, &MainWindow::onReviewListReady);
    connect(m_adapter, &WordAdapter::noteSaved, this, [this](const QString& word) {
        statusBar()->showMessage(tr("注解已保存：%1").arg(word));
        m_adapter->refreshReviewList();
    });
    connect(m_adapter, &WordAdapter::errorOccurred, this,
            [this](const QString& message) { statusBar()->showMessage(message); });
    connect(reviewListWidget, &QListWidget::itemClicked, this,
            &MainWindow::onReviewItemClicked);

    m_adapter->refreshReviewList();
}

QString MainWindow::currentLookupWord() const {
    return wordEdit->text().trimmed();
}

QString MainWindow::currentReviewWord() const {
    const int row = reviewListWidget->currentRow();
    if (row < 0 || row >= m_reviewWords.size()) {
        return {};
    }
    return m_reviewWords[row];
}

void MainWindow::onLookup() {
    const QString word = currentLookupWord();
    if (word.isEmpty()) {
        statusBar()->showMessage(tr("请输入单词"));
        return;
    }
    statusBar()->showMessage(tr("正在查询：%1").arg(word));
    m_adapter->lookup(word, false);
}

void MainWindow::onRefresh() {
    const QString word = currentLookupWord();
    if (word.isEmpty()) {
        statusBar()->showMessage(tr("请输入单词"));
        return;
    }
    statusBar()->showMessage(tr("正在刷新：%1").arg(word));
    m_adapter->lookup(word, true);
}

void MainWindow::onSaveLookupNote() {
    const QString word = currentLookupWord();
    if (word.isEmpty()) {
        statusBar()->showMessage(tr("请先查询单词"));
        return;
    }
    m_adapter->saveNote(word, lookupNoteEdit->toPlainText());
}

void MainWindow::onSaveReviewNote() {
    const QString word = currentReviewWord();
    if (word.isEmpty()) {
        statusBar()->showMessage(tr("请先选择一个待复习单词"));
        return;
    }
    m_adapter->saveNote(word, reviewNoteEdit->toPlainText());
}

void MainWindow::onReviewGrade(int grade) {
    const QString word = currentReviewWord();
    if (word.isEmpty()) {
        statusBar()->showMessage(tr("请选择一个待复习单词"));
        return;
    }
    m_adapter->submitReview(word, grade);
}

void MainWindow::onLookupFinished(const QString& word, const QString& html,
                                  const QString& note, const QString& error) {
    if (!word.isEmpty()) {
        wordEdit->setText(word);
    }
    lookupNoteEdit->setPlainText(note);
    if (!html.isEmpty()) {
        const QUrl baseUrl = QUrl::fromLocalFile(
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/"));
        lookupContentView->setHtml(html, baseUrl);
    }
    statusBar()->showMessage(error.isEmpty() ? tr("查询完成") : error);
}

void MainWindow::onReviewListReady(const QStringList& words, const QStringList& notes,
                                   const QStringList& htmls) {
    const QString previous = currentReviewWord();
    m_reviewWords = words;
    m_reviewNotes = notes;
    m_reviewHtmls = htmls;
    reviewListWidget->clear();
    for (int i = 0; i < words.size(); ++i) {
        const QString label =
            notes[i].isEmpty() ? words[i] : words[i] + QStringLiteral(" — ") + notes[i];
        reviewListWidget->addItem(label);
    }
    if (words.isEmpty()) {
        reviewWordLabel->setText(tr("当前没有待复习单词"));
        reviewNoteEdit->clear();
        reviewContentView->setHtml(QString());
        return;
    }
    int target = previous.isEmpty() ? 0 : words.indexOf(previous);
    if (target < 0) {
        target = 0;
    }
    reviewListWidget->setCurrentRow(target);
    showReviewRow(target);
}

void MainWindow::showReviewRow(int row) {
    if (row < 0 || row >= m_reviewWords.size()) {
        return;
    }
    reviewWordLabel->setText(tr("正在复习：%1").arg(m_reviewWords[row]));
    reviewNoteEdit->setPlainText(m_reviewNotes.value(row));
    const QUrl baseUrl = QUrl::fromLocalFile(
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/"));
    if (row < m_reviewHtmls.size() && !m_reviewHtmls[row].isEmpty()) {
        reviewContentView->setHtml(m_reviewHtmls[row], baseUrl);
    } else {
        reviewContentView->setHtml(QString(), baseUrl);
        statusBar()->showMessage(tr("该单词没有本地缓存"));
    }
}

void MainWindow::onReviewItemClicked(QListWidgetItem* item) {
    const int row = reviewListWidget->row(item);
    if (row < 0 || row >= m_reviewWords.size()) {
        return;
    }
    showReviewRow(row);
}

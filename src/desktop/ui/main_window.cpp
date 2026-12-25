#include "main_window.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QEvent>
#include <QDir>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QUrl>
#include <QTimer>
#include <QUrlQuery>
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

bool isAllowedLocalFile(const QString& path) {
    const QString root =
        QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)) +
        QStringLiteral("/");
    return path.startsWith(root, Qt::CaseInsensitive);
}

// 词典页面的基址。
//
// 必须显式设置：不设基址时 QWebEngineView 会以 data: URL 加载页面，页面属于不透明源，
// 浏览器会拦截 qrc 图标与 file:// 本地音标音频（图片不显示、发音无法播放）。
// qrc 基址下 qrc 图标、本地音标音频与必应在线音频都能正常加载，且不放开
// LocalContentCanAccessRemoteUrls（安全策略保持不变）。
const QUrl& contentBaseUrl() {
    static const QUrl base(QStringLiteral("qrc:///wordhelper/"));
    return base;
}

// 限制子资源加载：仅应用内资源、应用私有目录下的本地音频与受控必应音标音频。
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

// 拦截页面内导航：wordhelper://lookup?word=... 交给应用内查询，其它外链一律阻止。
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
    });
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
        lookupContentView->setHtml(html, contentBaseUrl());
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
        reviewContentView->setHtml(QString(), contentBaseUrl());
        return;
    }
    int target = previous.isEmpty() ? 0 : words.indexOf(previous);
    if (target < 0) {
        target = 0;
    }
    reviewListWidget->setCurrentRow(target);
    showReviewRow(target);
}


namespace {
#ifdef Q_OS_WIN
HWND imeWindowHandleFor(QWidget* widget, bool preferCurrentFocus) {
    if (widget == nullptr) {
        return nullptr;
    }
    QWidget* window = widget->window();
    QWidget* target = window ? window : widget;
    target->winId();
    HWND hwnd = reinterpret_cast<HWND>(target->winId());
    if (!preferCurrentFocus) {
        return hwnd;
    }
    if (HWND focus = GetFocus()) {
        const DWORD focusPid = GetWindowThreadProcessId(focus, nullptr);
        const DWORD hwndPid = GetWindowThreadProcessId(hwnd, nullptr);
        if (focusPid == hwndPid) {
            return focus;
        }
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
        if (ok) {
            return true;
        }
    }
    if (HWND imeWnd = ImmGetDefaultIMEWnd(hwnd)) {
        const LRESULT mode = SendMessage(imeWnd, WM_IME_CONTROL, IMC_GETCONVERSIONMODE, 0);
        if (mode != 0) {
            conversion = static_cast<DWORD>(mode);
            return true;
        }
    }
    return false;
}

bool isChineseImeActive(HWND hwnd) {
    if (!hwnd) {
        return false;
    }
    const HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(hwnd, nullptr));
    const LANGID langId = static_cast<LANGID>(reinterpret_cast<UINT_PTR>(layout) & 0xFFFF);
    if (PRIMARYLANGID(langId) != LANG_CHINESE) {
        return false;
    }

    DWORD conversion = 0;
    if (!readImeConversionMode(hwnd, conversion)) {
        return true;
    }
    return (conversion & IME_CMODE_NATIVE) != 0;
}

void forceEnglishIme(HWND hwnd) {
    if (!hwnd) {
        return;
    }

    auto applyToContext = [](HWND contextHwnd) {
        if (!contextHwnd) {
            return;
        }
        HIMC himc = ImmGetContext(contextHwnd);
        if (!himc) {
            return;
        }
        DWORD conversion = 0;
        DWORD sentence = 0;
        if (ImmGetConversionStatus(himc, &conversion, &sentence)) {
            const DWORD next = makeEnglishConversionMode(conversion);
            if (next != conversion) {
                ImmSetConversionStatus(himc, next, sentence);
            }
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
    if (m_wordEditImeSwitchedToChinese || !wordEdit->hasFocus()) {
        return;
    }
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

void MainWindow::showReviewRow(int row) {
    if (row < 0 || row >= m_reviewWords.size()) {
        return;
    }
    reviewWordLabel->setText(tr("正在复习：%1").arg(m_reviewWords[row]));
    reviewNoteEdit->setPlainText(m_reviewNotes.value(row));
    if (row < m_reviewHtmls.size() && !m_reviewHtmls[row].isEmpty()) {
        reviewContentView->setHtml(m_reviewHtmls[row], contentBaseUrl());
    } else {
        reviewContentView->setHtml(QString(), contentBaseUrl());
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

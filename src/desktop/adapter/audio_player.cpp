#include "audio_player.h"

#include <atomic>
#include <QDir>
#include <QObject>
#include <QString>
#include <QtDebug>
#include <string>

#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#elif defined(LWWB_HAVE_QT_MULTIMEDIA)
#include <QAudioOutput>
#include <QMediaPlayer>
#include <QUrl>
#else
#include <QUrl>
#include <QWebEnginePage>
#include <QWebEngineSettings>
#endif

class QuizAudioBackend : public QObject {
public:
    virtual ~QuizAudioBackend() = default;
    virtual bool play(const QString& filePath, QString* error) = 0;
    virtual void stop() = 0;
};

namespace {

#ifdef Q_OS_WIN

int mciCommand(const QString& command, QString* error = nullptr) {
    const std::wstring wide = command.toStdWString();
    const MCIERROR ret = mciSendStringW(wide.c_str(), nullptr, 0, nullptr);
    if (ret != 0 && error) {
        wchar_t buffer[256] = {0};
        mciGetErrorStringW(ret, buffer, 256);
        *error = QString::fromWCharArray(buffer);
    }
    return static_cast<int>(ret);
}

class MciAudioBackend : public QuizAudioBackend {
public:
    MciAudioBackend() {
        static std::atomic<int> counter{0};
        m_alias = QStringLiteral("lwwb_quiz_%1").arg(counter.fetch_add(1));
    }

    ~MciAudioBackend() override { closeCurrent(); }

    bool play(const QString& filePath, QString* error) override {
        closeCurrent();
        if (filePath.isEmpty()) {
            if (error) *error = QStringLiteral("没有可播放的音频");
            return false;
        }
        const QString nativePath = QDir::toNativeSeparators(filePath);
        const QString openCmd = QStringLiteral("open \"%1\" type mpegvideo alias %2")
                                    .arg(nativePath, m_alias);
        QString openError;
        if (mciCommand(openCmd, &openError) != 0) {
            // 某些系统/编码下需由 MCI 自动识别设备类型
            const QString fallbackCmd = QStringLiteral("open \"%1\" alias %2")
                                            .arg(nativePath, m_alias);
            if (mciCommand(fallbackCmd, &openError) != 0) {
                if (error) *error = openError;
                return false;
            }
        }
        m_opened = true;
        mciCommand(QStringLiteral("seek %1 to start").arg(m_alias));
        QString playError;
        if (mciCommand(QStringLiteral("play %1").arg(m_alias), &playError) != 0) {
            closeCurrent();
            if (error) *error = playError;
            return false;
        }
        return true;
    }

    void stop() override { closeCurrent(); }

private:
    void closeCurrent() {
        if (m_opened) {
            mciCommand(QStringLiteral("close %1").arg(m_alias));
            m_opened = false;
        }
    }

    QString m_alias;
    bool m_opened = false;
};

std::unique_ptr<QuizAudioBackend> createAudioBackend() {
    return std::make_unique<MciAudioBackend>();
}

#elif defined(LWWB_HAVE_QT_MULTIMEDIA)

// Linux 首选：Qt Multimedia（底层使用系统 GStreamer/PulseAudio/ALSA，应用内播放）。
class MultimediaAudioBackend : public QuizAudioBackend {
public:
    MultimediaAudioBackend() {
        m_audioOutput = new QAudioOutput(this);
        m_player = new QMediaPlayer(this);
        m_player->setAudioOutput(m_audioOutput);
        m_audioOutput->setVolume(1.0);
        connect(m_player, &QMediaPlayer::errorOccurred, this,
                [](QMediaPlayer::Error, const QString& message) {
                    qWarning() << "音频播放失败:" << message;
                });
    }

    ~MultimediaAudioBackend() override { stop(); }

    bool play(const QString& filePath, QString* error) override {
        stop();
        if (filePath.isEmpty()) {
            if (error) *error = QStringLiteral("没有可播放的音频");
            return false;
        }
        m_player->setSource(QUrl::fromLocalFile(filePath));
        m_player->play();
        return true;
    }

    void stop() override {
        if (m_player) m_player->stop();
    }

private:
    QMediaPlayer* m_player = nullptr;
    QAudioOutput* m_audioOutput = nullptr;
};

std::unique_ptr<QuizAudioBackend> createAudioBackend() {
    return std::make_unique<MultimediaAudioBackend>();
}

#else

// 其它 PC 系统 / 无 Qt Multimedia 的 Linux：使用内置 QWebEnginePage 的 <audio> 播放。
// 通过应用自有源 qrc:///wordhelper/ 加载本地 file:// 音频，禁用手势限制以支持自动播放。
class WebViewAudioBackend : public QuizAudioBackend {
public:
    WebViewAudioBackend() {
        m_page = new QWebEnginePage(this);
        m_page->settings()->setAttribute(QWebEngineSettings::PlaybackRequiresUserGesture, false);
        m_page->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, true);
    }

    ~WebViewAudioBackend() override { stop(); }

    bool play(const QString& filePath, QString* error) override {
        stop();
        if (filePath.isEmpty()) {
            if (error) *error = QStringLiteral("没有可播放的音频");
            return false;
        }
        const QString audioUrl = QUrl::fromLocalFile(filePath).toString();
        const QString html = QStringLiteral(
            "<!DOCTYPE html><html><body>"
            "<audio id=\"lwwb-audio\" preload=\"auto\" src=\"%1\"></audio>"
            "</body></html>").arg(audioUrl.toHtmlEscaped());
        m_loadConnection = connect(
            m_page, &QWebEnginePage::loadFinished, this, [this](bool ok) {
                if (!ok) {
                    qWarning() << "WebView 音频页面加载失败";
                    return;
                }
                m_page->runJavaScript(QStringLiteral(
                    "var a=document.getElementById('lwwb-audio');"
                    "if(a) { a.currentTime=0; a.play().catch(function(e){ console.error(e); }); }"));
            });
        m_page->setHtml(html, QUrl(QStringLiteral("qrc:///wordhelper/")));
        return true;
    }

    void stop() override {
        if (m_loadConnection) {
            disconnect(m_loadConnection);
            m_loadConnection = {};
        }
        if (m_page) {
            m_page->runJavaScript(QStringLiteral(
                "var a=document.getElementById('lwwb-audio'); if(a) a.pause();"));
        }
    }

private:
    QWebEnginePage* m_page = nullptr;
    QMetaObject::Connection m_loadConnection;
};

std::unique_ptr<QuizAudioBackend> createAudioBackend() {
    return std::make_unique<WebViewAudioBackend>();
}

#endif

}  // namespace

QuizAudioPlayer::QuizAudioPlayer() : m_backend(createAudioBackend()) {}

QuizAudioPlayer::~QuizAudioPlayer() = default;

bool QuizAudioPlayer::play(const QString& filePath, QString* error) {
    return m_backend->play(filePath, error);
}

void QuizAudioPlayer::stop() {
    m_backend->stop();
}

#include "qt_platform.h"

#include <QDir>
#include <QFile>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>
#include <QtDebug>

namespace {

QString fromUtf8(const std::string& value) {
    return QString::fromUtf8(value.data(), static_cast<int>(value.size()));
}

std::string toUtf8(const QString& value) {
    const QByteArray bytes = value.toUtf8();
    return std::string(bytes.constData(), static_cast<size_t>(bytes.size()));
}

}  // namespace

QtHttpClient::QtHttpClient(QObject* parent) : QObject(parent) {}

void QtHttpClient::get(const std::string& url,
                       const std::vector<std::pair<std::string, std::string>>& headers,
                       std::function<void(WordHelper::HttpResult)> callback) {
    QNetworkRequest request(QUrl(fromUtf8(url)));
    for (const auto& header : headers) {
        request.setRawHeader(QByteArray::fromStdString(header.first),
                             QByteArray::fromStdString(header.second));
    }
    QNetworkReply* reply = m_manager.get(request);
    QObject::connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        WordHelper::HttpResult result;
        const QByteArray body = reply->readAll();
        result.body = std::string(body.constData(), static_cast<size_t>(body.size()));
        const QVariant status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        result.statusCode = status.isValid() ? status.toInt() : 0;
        if (reply->error() != QNetworkReply::NoError) {
            result.error = toUtf8(reply->errorString());
        }
        reply->deleteLater();
        callback(result);
    });
}

void QtHttpClient::download(const std::string& url, const std::string& targetPath,
                            std::function<void(bool, std::string)> callback) {
    const QString path = fromUtf8(targetPath);  // core 已保证目标目录存在
    QNetworkReply* reply = m_manager.get(QNetworkRequest(QUrl(fromUtf8(url))));
    QObject::connect(reply, &QNetworkReply::finished, this, [reply, path, callback]() {
        bool ok = reply->error() == QNetworkReply::NoError;
        std::string error = ok ? std::string() : toUtf8(reply->errorString());
        if (ok) {
            QFile file(path);
            if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
                file.write(reply->readAll()) < 0) {
                ok = false;
                error = toUtf8(file.errorString());
            }
        }
        reply->deleteLater();
        callback(ok, error);
    });
}

QtPlatformContext::QtPlatformContext(QObject* parent)
    : QObject(parent),
      m_appDataDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)),
      m_httpClient(this) {
    QDir().mkpath(m_appDataDir);
}

std::string QtPlatformContext::cacheDbPath() const {
    return toUtf8(m_appDataDir + QStringLiteral("/cache.db"));
}

std::string QtPlatformContext::userDataDbPath() const {
    return toUtf8(m_appDataDir + QStringLiteral("/userdata.db"));
}

std::string QtPlatformContext::phoneticsDir() const {
    const QString dir = m_appDataDir + QStringLiteral("/phonetics");
    QDir().mkpath(dir);
    return toUtf8(dir);
}

std::string QtPlatformContext::audioCacheDir() const {
    const QString dir = m_appDataDir + QStringLiteral("/audio");
    QDir().mkpath(dir);
    return toUtf8(dir);
}

std::string QtPlatformContext::audioUrl(const std::string& file) const {
    if (file.rfind("http://", 0) == 0 || file.rfind("https://", 0) == 0) {
        return file;
    }
    return std::string("https://www.bing.com") +
           (file.empty() || file[0] != '/' ? "/" : "") + file;
}

std::string QtPlatformContext::audioPlaybackUrl(const std::string& localPath) const {
    return toUtf8(QUrl::fromLocalFile(fromUtf8(localPath)).toString());
}

void QtPlatformContext::log(WordHelper::LogLevel level, const std::string& message) const {
    const QString text = fromUtf8(message);
    switch (level) {
        case WordHelper::LogLevel::Debug: qDebug().noquote() << text; break;
        case WordHelper::LogLevel::Info: qInfo().noquote() << text; break;
        case WordHelper::LogLevel::Warning: qWarning().noquote() << text; break;
        case WordHelper::LogLevel::Error: qCritical().noquote() << text; break;
    }
}

WordHelper::HttpClient& QtPlatformContext::httpClient() const {
    return m_httpClient;
}

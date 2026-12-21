#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "core/platform.h"

// 桌面端平台实现：HTTP 用 QNetworkAccessManager，路径用 AppDataLocation，
// 日志走 qDebug/qWarning/qCritical。core 不感知这些类型。
class QtHttpClient : public QObject, public WordHelper::HttpClient {
public:
    explicit QtHttpClient(QObject* parent = nullptr);

    void get(const std::string& url,
             const std::vector<std::pair<std::string, std::string>>& headers,
             std::function<void(WordHelper::HttpResult)> callback) override;
    void download(const std::string& url, const std::string& targetPath,
                  std::function<void(bool, std::string)> callback) override;

private:
    QNetworkAccessManager m_manager;
};

class QtPlatformContext : public QObject, public WordHelper::PlatformContext {
public:
    explicit QtPlatformContext(QObject* parent = nullptr);

    std::string cacheDbPath() const override;
    std::string userDataDbPath() const override;
    std::string phoneticsDir() const override;
    std::string audioCacheDir() const override;
    std::string audioUrl(const std::string& file) const override;
    std::string audioPlaybackUrl(const std::string& localPath) const override;
    void log(WordHelper::LogLevel level, const std::string& message) const override;
    WordHelper::HttpClient& httpClient() const override;

private:
    QString m_appDataDir;
    mutable QtHttpClient m_httpClient;
};

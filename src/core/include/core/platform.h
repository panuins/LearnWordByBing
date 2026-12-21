#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "core/model.h"

namespace WordHelper {

struct HttpResult {
    int statusCode = 0;
    std::string body;
    std::string error;  // 非空表示传输层错误
};

// HTTP 传输由平台注入实现；core 不依赖具体网络库。回调可能发生在工作线程，
// 桌面适配层 / Kotlin 层负责切回 UI 线程。
class HttpClient {
public:
    virtual ~HttpClient() = default;

    virtual void get(const std::string& url,
                     const std::vector<std::pair<std::string, std::string>>& headers,
                     std::function<void(HttpResult)> callback) = 0;

    // 二进制下载：由平台实现写入 targetPath，core 保证目标目录存在。
    virtual void download(const std::string& url, const std::string& targetPath,
                          std::function<void(bool ok, std::string error)> callback) = 0;
};

// 路径、日志、HTTP 与音频 URL 均由两端实现并注入，core 不硬编码任何平台路径。
class PlatformContext {
public:
    virtual ~PlatformContext() = default;

    virtual std::string cacheDbPath() const = 0;
    virtual std::string userDataDbPath() const = 0;
    virtual std::string phoneticsDir() const = 0;
    virtual std::string audioCacheDir() const = 0;

    // 必应在线播放地址，仅供本地无缓存时回退。
    virtual std::string audioUrl(const std::string& file) const = 0;
    // Web 视图可访问的本地音频地址（如 file:///... 或 Android asset URL）。
    virtual std::string audioPlaybackUrl(const std::string& localPath) const = 0;

    virtual void log(LogLevel level, const std::string& message) const = 0;
    virtual HttpClient& httpClient() const = 0;
};

}  // namespace WordHelper

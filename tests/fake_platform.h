#pragma once

#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "core/platform.h"
#include "core/util.h"
#include "temp_dir.h"

namespace WordHelper::test {

class FakeHttpClient : public HttpClient {
public:
    int getCount = 0;
    std::string lastUrl;
    std::vector<std::string> urls;
    HttpResult result;
    std::vector<std::string> downloads;

    void get(const std::string& url,
             const std::vector<std::pair<std::string, std::string>>&,
             std::function<void(HttpResult)> callback) override {
        ++getCount;
        lastUrl = url;
        urls.push_back(url);
        callback(result);
    }

    void download(const std::string& url, const std::string& targetPath,
                  std::function<void(bool, std::string)> callback) override {
        downloads.push_back(url);
        std::string error;
        writeFile(targetPath, "fake-mp3", &error);
        callback(error.empty(), error);
    }
};

class FakePlatform : public PlatformContext {
public:
    explicit FakePlatform(const TempDir& dir) : dir_(dir) {}

    std::string cacheDbPath() const override { return dir_.file("cache.db"); }
    std::string userDataDbPath() const override { return dir_.file("userdata.db"); }
    std::string phoneticsDir() const override { return dir_.file("phonetics"); }
    std::string audioCacheDir() const override { return dir_.file("audio"); }

    std::string audioUrl(const std::string& file) const override {
        return std::string("https://www.bing.com") +
               (file.empty() || file[0] != '/' ? "/" : "") + file;
    }
    std::string audioPlaybackUrl(const std::string& localPath) const override {
        std::string path = localPath;
        for (char& c : path) {
            if (c == '\\') {
                c = '/';
            }
        }
        return "file:///" + path;
    }
    void log(LogLevel, const std::string& message) const override {
        // 测试运行时把 core 输出打印到 stdout，便于人工核对出题内容
        std::cout << message << std::flush;
    }
    HttpClient& httpClient() const override { return client_; }

    mutable FakeHttpClient client_;

private:
    const TempDir& dir_;
};

}  // namespace WordHelper::test

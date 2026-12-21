#pragma once

#include <chrono>
#include <filesystem>
#include <string>

namespace WordHelper::test {

class TempDir {
public:
    TempDir() {
        const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("test_" + std::to_string(tick));
        std::filesystem::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }
    const std::filesystem::path& path() const { return path_; }
    std::string file(const std::string& name) const {
        return (path_ / name).u8string();
    }

private:
    std::filesystem::path path_;
};

}  // namespace WordHelper::test

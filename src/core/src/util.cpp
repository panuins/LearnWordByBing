#include "core/util.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace fs = std::filesystem;

namespace WordHelper {
namespace {

const char kHex[] = "0123456789abcdef";

std::string toHex(const unsigned char* data, size_t size) {
    std::string out;
    out.reserve(size * 2);
    for (size_t i = 0; i < size; ++i) {
        out.push_back(kHex[data[i] >> 4]);
        out.push_back(kHex[data[i] & 0x0f]);
    }
    return out;
}

uint32_t rotr(uint32_t value, uint32_t bits) {
    return (value >> bits) | (value << (32 - bits));
}

}  // namespace

std::string trim(const std::string& value) {
    size_t begin = 0;
    while (begin < value.size() &&
           std::isspace(static_cast<unsigned char>(value[begin]))) {
        ++begin;
    }
    size_t end = value.size();
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(value[end - 1]))) {
        --end;
    }
    return value.substr(begin, end - begin);
}

std::string toLowerAscii(const std::string& value) {
    std::string out(value);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

std::string normalizeWord(const std::string& word) {
    return toLowerAscii(trim(word));
}

std::string formatUtc(std::chrono::system_clock::time_point tp) {
    const std::time_t t = std::chrono::system_clock::to_time_t(tp);
    std::tm part{};
#ifdef _WIN32
    gmtime_s(&part, &t);
#else
    gmtime_r(&t, &part);
#endif
    char buffer[32] = {};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &part);
    return buffer;
}

std::string nowUtcIso() {
    return formatUtc(std::chrono::system_clock::now());
}

std::string todayUtc() {
    const std::string iso = nowUtcIso();
    return iso.substr(0, 10);
}

bool parseUtc(const std::string& text, std::chrono::system_clock::time_point* out) {
    if (text.size() < 19 || out == nullptr) {
        return false;
    }
    std::tm part{};
    std::istringstream stream(text);
    stream >> std::get_time(&part, "%Y-%m-%dT%H:%M:%S");
    if (stream.fail()) {
        return false;
    }
    std::time_t t;
#ifdef _WIN32
    t = _mkgmtime(&part);
#else
    t = timegm(&part);
#endif
    if (t < 0) {
        return false;
    }
    *out = std::chrono::system_clock::from_time_t(t);
    return true;
}

bool isDue(const std::string& dueAt, const std::string& nowUtc) {
    std::chrono::system_clock::time_point due;
    std::chrono::system_clock::time_point now;
    if (!parseUtc(dueAt, &due) || !parseUtc(nowUtc, &now)) {
        return false;
    }
    return due <= now;
}

std::string addSeconds(const std::string& iso, double seconds) {
    std::chrono::system_clock::time_point tp;
    if (!parseUtc(iso, &tp)) {
        return iso;
    }
    tp += std::chrono::duration_cast<std::chrono::system_clock::duration>(
        std::chrono::duration<double>(seconds));
    return formatUtc(tp);
}

// SHA-256 用于音标 JSON 文件名，避免非法文件名与大小写冲突；纯标准库实现。
std::string sha256Hex(const std::string& input) {
    static const uint32_t k[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu,
        0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u,
        0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u,
        0xc19bf174u, 0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
        0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau, 0x983e5152u,
        0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
        0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu,
        0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u,
        0xd6990624u, 0xf40e3585u, 0x106aa070u, 0x19a4c116u, 0x1e376c08u,
        0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu,
        0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
        0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

    uint32_t h[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                     0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};

    std::string message(input);
    const uint64_t bitLength = static_cast<uint64_t>(message.size()) * 8u;
    message.push_back(static_cast<char>(0x80));
    while (message.size() % 64 != 56) {
        message.push_back('\0');
    }
    for (int shift = 56; shift >= 0; shift -= 8) {
        message.push_back(static_cast<char>((bitLength >> shift) & 0xffu));
    }

    for (size_t offset = 0; offset < message.size(); offset += 64) {
        uint32_t w[64] = {};
        for (int i = 0; i < 16; ++i) {
            const size_t p = offset + static_cast<size_t>(i) * 4;
            w[i] = (static_cast<uint32_t>(static_cast<unsigned char>(message[p])) << 24) |
                   (static_cast<uint32_t>(static_cast<unsigned char>(message[p + 1])) << 16) |
                   (static_cast<uint32_t>(static_cast<unsigned char>(message[p + 2])) << 8) |
                   static_cast<uint32_t>(static_cast<unsigned char>(message[p + 3]));
        }
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const uint32_t ch = (e & f) ^ ((~e) & g);
            const uint32_t temp1 = hh + s1 + ch + k[i] + w[i];
            const uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t temp2 = s0 + maj;
            hh = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
        h[4] += e;
        h[5] += f;
        h[6] += g;
        h[7] += hh;
    }

    unsigned char digest[32] = {};
    for (int i = 0; i < 8; ++i) {
        digest[i * 4] = static_cast<unsigned char>(h[i] >> 24);
        digest[i * 4 + 1] = static_cast<unsigned char>(h[i] >> 16);
        digest[i * 4 + 2] = static_cast<unsigned char>(h[i] >> 8);
        digest[i * 4 + 3] = static_cast<unsigned char>(h[i]);
    }
    return toHex(digest, sizeof(digest));
}

std::string urlEncode(const std::string& value) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size() * 3);
    for (unsigned char c : value) {
        const bool unreserved =
            (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
        if (unreserved) {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0x0f]);
        }
    }
    return out;
}

bool fileExists(const std::string& path) {
    std::error_code ec;
    return fs::exists(fs::u8path(path), ec) && !ec;
}

bool ensureParentDir(const std::string& path) {
    std::error_code ec;
    fs::path parent = fs::u8path(path).parent_path();
    if (parent.empty()) {
        return true;
    }
    fs::create_directories(parent, ec);
    return !ec;
}

bool writeFile(const std::string& path, const std::string& content, std::string* error) {
    if (!ensureParentDir(path)) {
        if (error) {
            *error = "无法创建目录：" + path;
        }
        return false;
    }
    std::ofstream out(fs::u8path(path), std::ios::binary | std::ios::trunc);
    if (!out) {
        if (error) {
            *error = "无法写入文件：" + path;
        }
        return false;
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    if (!out) {
        if (error) {
            *error = "文件写入失败：" + path;
        }
        return false;
    }
    return true;
}

bool readFile(const std::string& path, std::string* content, std::string* error) {
    if (content == nullptr) {
        return false;
    }
    content->clear();
    std::ifstream in(fs::u8path(path), std::ios::binary);
    if (!in) {
        if (error) {
            *error = "无法读取文件：" + path;
        }
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    *content = buffer.str();
    return true;
}

std::string joinPath(const std::string& dir, const std::string& name) {
    if (dir.empty()) {
        return name;
    }
    if (dir.back() == '/' || dir.back() == '\\') {
        return dir + name;
    }
    return dir + "/" + name;
}

}  // namespace WordHelper

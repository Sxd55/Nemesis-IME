#pragma once
// Mnemosyne 自动更新核心服务（GitHub Releases 检查 + 安全 HTTPS 下载 + 流式 SHA256 与 MMFREE03 安装包校验）。
// 仅访问经过白名单校验的 GitHub HTTPS 域名，绝不上传任何用户输入、个人记忆或设备标识。
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")

namespace mnemosyne::updates {
constexpr size_t MaxResponseBytes = 1024 * 1024;
constexpr uint64_t MaxInstallerBytes = 160ull * 1024 * 1024;

struct Options {
    bool automatic = false;
    std::string repository;
    uint64_t lastAttemptUnix = 0;
    std::string skippedVersion;
};

struct Repository {
    std::string owner, name;
    std::string Url() const { return "https://github.com/" + owner + "/" + name; }
};

inline bool AlphaNum(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }
inline bool Digits(const std::string& s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; }); }
inline bool HexLower(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}
inline std::string ToLowerAscii(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    return s;
}

inline bool ParseRepository(std::string value, Repository& repo) {
    repo = {};
    const std::string prefix = "https://github.com/";
    if (value.size() > 256 || value.compare(0, prefix.size(), prefix) != 0) return false;
    value.erase(0, prefix.size());
    if (!value.empty() && value.back() == '/') value.pop_back();
    if (value.size() > 4 && value.compare(value.size() - 4, 4, ".git") == 0) value.resize(value.size() - 4);
    const auto slash = value.find('/');
    if (slash == std::string::npos || value.find('/', slash + 1) != std::string::npos) return false;
    auto owner = value.substr(0, slash), name = value.substr(slash + 1);
    if (owner.empty() || owner.size() > 39 || owner.front() == '-' || owner.back() == '-' || owner.find("--") != std::string::npos ||
        !std::all_of(owner.begin(), owner.end(), [](char c) { return AlphaNum(c) || c == '-'; }) ||
        name.empty() || name.size() > 100 || name.front() == '.' || name.back() == '.' || name.find("..") != std::string::npos ||
        !std::all_of(name.begin(), name.end(), [](char c) { return AlphaNum(c) || c == '-' || c == '_' || c == '.'; })) return false;
    repo = { owner, name };
    return true;
}

inline bool RepositoryUrl(const std::string& actual, const Repository& repo, const std::string& suffix) {
    const auto prefix = repo.Url();
    if (actual.size() != prefix.size() + suffix.size() || actual.compare(prefix.size(), suffix.size(), suffix) != 0) return false;
    // GitHub owner/repository names are case insensitive; the tag and asset path are not.
    for (size_t i = 0; i < prefix.size(); ++i) {
        char a = actual[i], b = prefix[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
        if (a != b) return false;
    }
    return true;
}

struct Version {
    uint32_t major = 0, minor = 0, patch = 0, revision = 0;
    std::vector<std::string> prerelease;
};

// 支持标准三段 SemVer（1.2.3）及可选第四段修订号（2026.12.18.3），兼容单日多次发版。
inline bool ParseVersion(std::string value, Version& result) {
    result = {};
    if (value.empty() || value.size() > 128) return false;
    if (value.front() == 'v' || value.front() == 'V') value.erase(0, 1);
    const auto plus = value.find('+');
    if (plus != std::string::npos) {
        const auto build = value.substr(plus + 1);
        if (build.empty() || build.front() == '.' || build.back() == '.' || build.find("..") != std::string::npos ||
            !std::all_of(build.begin(), build.end(), [](char c) { return AlphaNum(c) || c == '-' || c == '.'; })) return false;
        value.resize(plus);
    }
    const auto dash = value.find('-');
    std::string pre;
    if (dash != std::string::npos) {
        pre = value.substr(dash + 1);
        value.resize(dash);
        if (pre.empty()) return false;
    }
    uint32_t* parts[] = { &result.major, &result.minor, &result.patch, &result.revision };
    size_t start = 0;
    int count = 0;
    for (;;) {
        if (count >= 4) return false;
        const auto stop = value.find('.', start);
        const auto token = value.substr(start, stop == std::string::npos ? stop : stop - start);
        if (!Digits(token) || (token.size() > 1 && token[0] == '0') || token.size() > 10) return false;
        uint64_t n = 0;
        for (char c : token) {
            n = n * 10 + (uint64_t)(c - '0');
            if (n > UINT32_MAX) return false;
        }
        *parts[count++] = (uint32_t)n;
        if (stop == std::string::npos) break;
        start = stop + 1;
    }
    if (count < 3) return false;
    start = 0;
    while (!pre.empty()) {
        const auto stop = pre.find('.', start);
        auto token = pre.substr(start, stop == std::string::npos ? stop : stop - start);
        if (token.empty() || !std::all_of(token.begin(), token.end(), [](char c) { return AlphaNum(c) || c == '-'; }) ||
            (Digits(token) && token.size() > 1 && token[0] == '0')) return false;
        result.prerelease.push_back(token);
        if (stop == std::string::npos) break;
        start = stop + 1;
    }
    return true;
}

inline int Compare(const Version& a, const Version& b) {
    const std::pair<uint32_t, uint32_t> nums[] = {
        { a.major, b.major }, { a.minor, b.minor }, { a.patch, b.patch }, { a.revision, b.revision }
    };
    for (const auto& pair : nums) {
        if (pair.first != pair.second) return pair.first < pair.second ? -1 : 1;
    }
    if (a.prerelease.empty() != b.prerelease.empty()) return a.prerelease.empty() ? 1 : -1;
    for (size_t i = 0; i < (std::min)(a.prerelease.size(), b.prerelease.size()); ++i) {
        const auto& x = a.prerelease[i];
        const auto& y = b.prerelease[i];
        if (x == y) continue;
        const bool nx = Digits(x), ny = Digits(y);
        if (nx != ny) return nx ? -1 : 1;
        if (nx && x.size() != y.size()) return x.size() < y.size() ? -1 : 1;
        return x < y ? -1 : 1;
    }
    return a.prerelease.size() == b.prerelease.size() ? 0 : (a.prerelease.size() < b.prerelease.size() ? -1 : 1);
}

struct ParsedUrl {
    std::string host;
    INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
    std::string path;
};

// 严格解析 HTTPS URL（禁止 HTTP 降级、禁止 userinfo、禁止空白/控制字符）
inline bool ParseHttpsUrl(const std::string& url, ParsedUrl& out) {
    out = {};
    const std::string prefix = "https://";
    if (url.size() <= prefix.size() || url.size() > 2048 || url.compare(0, prefix.size(), prefix) != 0) return false;
    for (unsigned char c : url) if (c <= 0x20 || c >= 0x7F) return false;
    const size_t hostStart = prefix.size();
    const size_t slash = url.find('/', hostStart);
    const std::string authority = slash == std::string::npos ? url.substr(hostStart) : url.substr(hostStart, slash - hostStart);
    if (authority.empty() || authority.find('@') != std::string::npos || authority.find('\\') != std::string::npos) return false;
    const size_t colon = authority.find(':');
    if (colon != std::string::npos) {
        out.host = authority.substr(0, colon);
        const std::string portStr = authority.substr(colon + 1);
        if (!Digits(portStr) || portStr.size() > 5) return false;
        unsigned long p = std::strtoul(portStr.c_str(), nullptr, 10);
        if (p == 0 || p > 65535) return false;
        out.port = (INTERNET_PORT)p;
    } else {
        out.host = authority;
        out.port = INTERNET_DEFAULT_HTTPS_PORT;
    }
    out.host = ToLowerAscii(out.host);
    if (out.host.empty() || out.host.size() > 253 || out.host.front() == '.' || out.host.back() == '.' ||
        out.host.find("..") != std::string::npos ||
        !std::all_of(out.host.begin(), out.host.end(), [](char c) { return AlphaNum(c) || c == '-' || c == '.'; })) return false;
    out.path = slash == std::string::npos ? "/" : url.substr(slash);
    return true;
}

// 下载重定向域名白名单：仅允许 GitHub 及其官方 Releases 对象存储域名
inline bool IsTrustedDownloadHost(const std::string& rawHost) {
    const std::string host = ToLowerAscii(rawHost);
    if (host == "github.com" || host == "api.github.com" ||
        host == "objects.githubusercontent.com" || host == "release-assets.githubusercontent.com") return true;
    const std::string suffix1 = ".githubusercontent.com";
    if (host.size() > suffix1.size() && host.compare(host.size() - suffix1.size(), suffix1.size(), suffix1) == 0) {
        const char prev = host[host.size() - suffix1.size() - 1];
        return AlphaNum(prev);
    }
    const std::string suffix2 = ".github.com";
    if (host.size() > suffix2.size() && host.compare(host.size() - suffix2.size(), suffix2.size(), suffix2) == 0) {
        const char prev = host[host.size() - suffix2.size() - 1];
        return AlphaNum(prev);
    }
    return false;
}

namespace detail {
struct Json {
    enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
    bool boolean = false;
    std::string text;
    std::vector<Json> array;
    std::map<std::string, Json> object;
    const Json* Get(const char* key, Kind expected) const {
        auto it = object.find(key);
        return kind == Object && it != object.end() && it->second.kind == expected ? &it->second : nullptr;
    }
};

class Parser {
    const std::string& s;
    size_t p = 0, nodes = 0;
    void Space() { while (p < s.size() && (s[p] == ' ' || s[p] == '\r' || s[p] == '\n' || s[p] == '\t')) ++p; }
    bool Take(char c) { Space(); if (p < s.size() && s[p] == c) { ++p; return true; } return false; }
    static void Utf8(uint32_t c, std::string& out) {
        if (c < 128) out += (char)c;
        else if (c < 2048) { out += (char)(192 | (c >> 6)); out += (char)(128 | (c & 63)); }
        else if (c < 65536) { out += (char)(224 | (c >> 12)); out += (char)(128 | ((c >> 6) & 63)); out += (char)(128 | (c & 63)); }
        else { out += (char)(240 | (c >> 18)); out += (char)(128 | ((c >> 12) & 63)); out += (char)(128 | ((c >> 6) & 63)); out += (char)(128 | (c & 63)); }
    }
    bool Hex4(uint32_t& v) {
        v = 0;
        for (int i = 0; i < 4; ++i) {
            if (p >= s.size()) return false;
            char c = s[p++];
            int n = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (n < 0) return false;
            v = (v << 4) | (uint32_t)n;
        }
        return true;
    }
    bool Str(std::string& out) {
        if (!Take('"')) return false;
        out.clear();
        while (p < s.size()) {
            unsigned char c = (unsigned char)s[p++];
            if (c == '"') return true;
            if (c < 32) return false;
            if (c != '\\') { out += (char)c; continue; }
            if (p >= s.size()) return false;
            char e = s[p++];
            switch (e) {
            case '"': case '\\': case '/': out += e; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                uint32_t a;
                if (!Hex4(a)) return false;
                if (a >= 0xD800 && a <= 0xDBFF) {
                    if (p + 2 > s.size() || s[p++] != '\\' || s[p++] != 'u') return false;
                    uint32_t b;
                    if (!Hex4(b) || b < 0xDC00 || b > 0xDFFF) return false;
                    a = 0x10000 + ((a - 0xD800) << 10) + (b - 0xDC00);
                } else if (a >= 0xDC00 && a <= 0xDFFF) return false;
                Utf8(a, out);
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    bool Value(Json& out, unsigned depth) {
        Space();
        if (depth > 24 || ++nodes > 50000 || p >= s.size()) return false;
        if (s[p] == '"') { out.kind = Json::String; return Str(out.text); }
        if (Take('{')) {
            out.kind = Json::Object;
            if (Take('}')) return true;
            do {
                std::string key;
                Json value;
                if (!Str(key) || !Take(':') || !Value(value, depth + 1) || !out.object.emplace(key, std::move(value)).second) return false;
                if (Take('}')) return true;
            } while (Take(','));
            return false;
        }
        if (Take('[')) {
            out.kind = Json::Array;
            if (Take(']')) return true;
            do {
                Json value;
                if (!Value(value, depth + 1)) return false;
                out.array.push_back(std::move(value));
                if (Take(']')) return true;
            } while (Take(','));
            return false;
        }
        for (auto literal : { "true", "false", "null" }) {
            size_t n = strlen(literal);
            if (s.compare(p, n, literal) == 0) {
                p += n;
                out.kind = literal[0] == 'n' ? Json::Null : Json::Bool;
                out.boolean = literal[0] == 't';
                return true;
            }
        }
        size_t begin = p;
        if (s[p] == '-') ++p;
        if (p >= s.size()) return false;
        if (s[p] == '0') ++p;
        else { if (s[p] < '1' || s[p] > '9') return false; while (p < s.size() && s[p] >= '0' && s[p] <= '9') ++p; }
        if (p < s.size() && s[p] == '.') { ++p; size_t digits = p; while (p < s.size() && s[p] >= '0' && s[p] <= '9') ++p; if (p == digits) return false; }
        if (p < s.size() && (s[p] == 'e' || s[p] == 'E')) { ++p; if (p < s.size() && (s[p] == '+' || s[p] == '-')) ++p; size_t digits = p; while (p < s.size() && s[p] >= '0' && s[p] <= '9') ++p; if (p == digits) return false; }
        out.kind = Json::Number;
        out.text = s.substr(begin, p - begin);
        return true;
    }
public:
    explicit Parser(const std::string& source) : s(source) {}
    bool Parse(Json& out) {
        if (s.empty() || s.size() > MaxResponseBytes || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0)) return false;
        bool ok = Value(out, 0);
        Space();
        return ok && p == s.size();
    }
};

inline std::wstring Wide(const std::string& value) { return std::wstring(value.begin(), value.end()); }

inline std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), out.data(), n);
    return out;
}

inline std::string CleanMarkdownNotes(const std::string& raw, size_t maxBytes = 1200) {
    std::string out;
    out.reserve((std::min)(raw.size(), maxBytes));
    bool lineStart = true;
    for (size_t i = 0; i < raw.size() && out.size() < maxBytes; ++i) {
        char c = raw[i];
        if (c == '\r') continue;
        if (c == '\n') {
            if (!out.empty() && out.back() != '\n') out.push_back('\n');
            lineStart = true;
            continue;
        }
        if (lineStart && (c == '#' || c == '>')) {
            while (i < raw.size() && (raw[i] == '#' || raw[i] == '>' || raw[i] == ' ')) ++i;
            --i;
            lineStart = false;
            continue;
        }
        if (lineStart && (c == '-' || c == '*') && i + 1 < raw.size() && raw[i + 1] == ' ') {
            out += "\xE2\x80\xA2 "; // •
            ++i;
            lineStart = false;
            continue;
        }
        if (c == '*' && i + 1 < raw.size() && raw[i + 1] == '*') { ++i; continue; }
        if (c == '`') continue;
        out.push_back(c);
        lineStart = false;
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
    return out;
}

struct HttpHandle {
    HINTERNET value = nullptr;
    explicit HttpHandle(HINTERNET v = nullptr) : value(v) {}
    ~HttpHandle() { if (value) WinHttpCloseHandle(value); }
    HttpHandle(const HttpHandle&) = delete;
    HttpHandle& operator=(const HttpHandle&) = delete;
    HttpHandle(HttpHandle&& other) noexcept : value(other.value) { other.value = nullptr; }
    HttpHandle& operator=(HttpHandle&& other) noexcept {
        if (this != &other) {
            if (value) WinHttpCloseHandle(value);
            value = other.value;
            other.value = nullptr;
        }
        return *this;
    }
    operator HINTERNET() const { return value; }
};

class Sha256Hasher {
    BCRYPT_ALG_HANDLE alg_ = nullptr;
    BCRYPT_HASH_HANDLE hash_ = nullptr;
    std::vector<BYTE> obj_;
    bool ok_ = false;
public:
    Sha256Hasher() {
        if (BCryptOpenAlgorithmProvider(&alg_, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return;
        DWORD objLen = 0, cb = 0;
        if (BCryptGetProperty(alg_, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen, sizeof(objLen), &cb, 0) != 0 || objLen == 0) return;
        obj_.resize(objLen);
        if (BCryptCreateHash(alg_, &hash_, obj_.data(), objLen, nullptr, 0, 0) != 0) return;
        ok_ = true;
    }
    ~Sha256Hasher() {
        if (hash_) BCryptDestroyHash(hash_);
        if (alg_) BCryptCloseAlgorithmProvider(alg_, 0);
    }
    bool Ok() const { return ok_; }
    bool Update(const void* data, size_t len) {
        if (!ok_) return false;
        if (len == 0) return true;
        return BCryptHashData(hash_, (PUCHAR)const_cast<void*>(data), (ULONG)len, 0) == 0;
    }
    bool FinishHex(std::string& outHex) {
        outHex.clear();
        if (!ok_) return false;
        BYTE digest[32]{};
        if (BCryptFinishHash(hash_, digest, sizeof(digest), 0) != 0) return false;
        static const char kHex[] = "0123456789abcdef";
        outHex.resize(64);
        for (int i = 0; i < 32; ++i) {
            outHex[(size_t)i * 2] = kHex[(digest[i] >> 4) & 0xF];
            outHex[(size_t)i * 2 + 1] = kHex[digest[i] & 0xF];
        }
        return true;
    }
};
} // namespace detail

enum class Status {
    NotConfigured, Disabled, NotDue, InvalidRepository, InvalidVersion,
    SourceUnavailable, RateLimited, NetworkError, InvalidResponse,
    UnsafeRelease, NoStableRelease, Current, UpdateAvailable
};

struct Response { DWORD httpStatus = 0, error = 0; std::string body; };

struct Result {
    Status status = Status::NotConfigured;
    bool attempted = false;
    DWORD systemError = 0;
    std::string version, releaseName, releaseNotes, pageUrl, downloadUrl, manifestUrl, sha256;
    uint64_t assetSize = 0;
};

struct DownloadOutcome {
    bool ok = false;
    bool cancelled = false;
    DWORD systemError = 0;
    uint64_t bytesWritten = 0;
    std::string computedSha256;
    std::wstring localPath;
    std::wstring errorMessage;
};

using Transport = std::function<Response(const Repository&)>;
using DownloadProgressFn = std::function<void(uint64_t downloaded, uint64_t total, uint64_t speedBps)>;
using DownloadTransport = std::function<DownloadOutcome(
    const std::string& downloadUrl,
    const std::string& manifestUrl,
    const std::string& expectedSha256,
    uint64_t expectedSize,
    const std::wstring& destPath,
    const std::atomic<bool>* cancelFlag,
    const DownloadProgressFn& onProgress)>;

// 校验已下载安装包为有效 Windows PE 且尾部包含完整 10 文件 MMFREE03 封包
inline bool VerifyNemesisInstallerStructure(const std::wstring& path, std::wstring& reason) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { reason = L"无法读取已下载的安装包文件。"; return false; }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(f, &size) || size.QuadPart < 256 || (uint64_t)size.QuadPart > MaxInstallerBytes) {
        CloseHandle(f);
        reason = L"安装包文件大小异常，下载可能已中断。";
        return false;
    }
    char mz[2]{};
    DWORD rd = 0;
    if (!ReadFile(f, mz, 2, &rd, nullptr) || rd != 2 || mz[0] != 'M' || mz[1] != 'Z') {
        CloseHandle(f);
        reason = L"下载文件不是有效的 Windows 安装程序。";
        return false;
    }
    constexpr size_t kFooterBytes = 8 + 10 * 8;
    LARGE_INTEGER pos{};
    pos.QuadPart = size.QuadPart - (LONGLONG)kFooterBytes;
    if (!SetFilePointerEx(f, pos, nullptr, FILE_BEGIN)) { CloseHandle(f); reason = L"无法定位安装包校验尾。"; return false; }
    char footer[kFooterBytes]{};
    if (!ReadFile(f, footer, (DWORD)kFooterBytes, &rd, nullptr) || rd != kFooterBytes || memcmp(footer, "MMFREE03", 8) != 0) {
        CloseHandle(f);
        reason = L"安装包封包签名（MMFREE03）校验未通过，已阻止安装。";
        return false;
    }
    uint64_t embeddedTotal = 0;
    for (int i = 0; i < 10; ++i) {
        uint64_t len = 0;
        memcpy(&len, footer + 8 + i * 8, sizeof(uint64_t));
        if (len == 0 || len > MaxInstallerBytes || embeddedTotal > MaxInstallerBytes - len) {
            CloseHandle(f);
            reason = L"安装包内嵌文件长度异常，已阻止安装。";
            return false;
        }
        embeddedTotal += len;
    }
    CloseHandle(f);
    if (embeddedTotal + kFooterBytes >= (uint64_t)size.QuadPart) {
        reason = L"安装包内容不完整，请重新下载。";
        return false;
    }
    return true;
}

namespace detail {
// 通过白名单 HTTPS 跳转（最多 6 次）打开最终流，供下载安装包与校验清单复用
inline bool OpenTrustedHttpsStream(
    HINTERNET session,
    std::string url,
    const std::atomic<bool>* cancelFlag,
    HttpHandle& outConn,
    HttpHandle& outReq,
    uint64_t& outContentLength,
    DWORD& outHttpStatus,
    DWORD& outError,
    std::wstring& outErrMsg)
{
    outContentLength = 0;
    outHttpStatus = 0;
    outError = 0;
    for (int hop = 0; hop < 6; ++hop) {
        if (cancelFlag && cancelFlag->load()) { outErrMsg = L"已取消下载。"; return false; }
        ParsedUrl parsed;
        if (!ParseHttpsUrl(url, parsed) || !IsTrustedDownloadHost(parsed.host)) {
            outError = ERROR_ACCESS_DENIED;
            outErrMsg = L"下载地址跳转到非 GitHub 可信域名，已拦截。";
            return false;
        }
        std::wstring whost = Wide(parsed.host);
        std::wstring wpath = Wide(parsed.path);
        HttpHandle conn(WinHttpConnect(session, whost.c_str(), parsed.port, 0));
        if (!conn) { outError = GetLastError(); outErrMsg = L"无法连接 GitHub 下载服务器，请检查网络或代理设置。"; return false; }
        HttpHandle req(WinHttpOpenRequest(conn, L"GET", wpath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
        if (!req) { outError = GetLastError(); outErrMsg = L"创建 HTTPS 下载请求失败。"; return false; }
        DWORD noRedir = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        DWORD disable = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
        WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &noRedir, sizeof(noRedir));
        WinHttpSetOption(req, WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable));
        if (!WinHttpSendRequest(req, L"Accept: application/octet-stream\r\n", (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(req, nullptr)) {
            outError = GetLastError();
            outErrMsg = L"连接 GitHub 下载服务器超时，请稍后重试。";
            return false;
        }
        DWORD st = 0, stSz = sizeof(st);
        if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &st, &stSz, WINHTTP_NO_HEADER_INDEX)) {
            outError = GetLastError();
            outErrMsg = L"无法读取下载服务器响应状态。";
            return false;
        }
        outHttpStatus = st;
        if (st == 301 || st == 302 || st == 303 || st == 307 || st == 308) {
            DWORD locLen = 0;
            WinHttpQueryHeaders(req, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, nullptr, &locLen, WINHTTP_NO_HEADER_INDEX);
            if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || locLen == 0 || locLen > 4096) {
                outError = ERROR_INVALID_DATA;
                outErrMsg = L"下载服务器返回了无效的重定向地址。";
                return false;
            }
            std::wstring wloc(locLen / sizeof(wchar_t), L'\0');
            if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, wloc.data(), &locLen, WINHTTP_NO_HEADER_INDEX)) {
                outError = GetLastError();
                outErrMsg = L"读取重定向地址失败。";
                return false;
            }
            while (!wloc.empty() && wloc.back() == L'\0') wloc.pop_back();
            std::string nextUrl;
            for (wchar_t c : wloc) {
                if (c > 127) { outError = ERROR_INVALID_DATA; outErrMsg = L"重定向地址包含非法字符。"; return false; }
                nextUrl.push_back((char)c);
            }
            if (!nextUrl.empty() && nextUrl.front() == '/') {
                nextUrl = "https://" + parsed.host + nextUrl;
            }
            url = nextUrl;
            continue;
        }
        if (st != 200) {
            outErrMsg = L"下载安装包失败（HTTP " + std::to_wstring(st) + L"），请稍后重试。";
            return false;
        }
        wchar_t lenBuf[64]{};
        DWORD lenSz = sizeof(lenBuf);
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, lenBuf, &lenSz, WINHTTP_NO_HEADER_INDEX)) {
            outContentLength = _wcstoui64(lenBuf, nullptr, 10);
        }
        outConn = std::move(conn);
        outReq = std::move(req);
        return true;
    }
    outError = ERROR_TOO_MANY_LINKS;
    outErrMsg = L"下载跳转次数过多，已停止。";
    return false;
}

inline bool ReadTrustedSmallText(HINTERNET session, const std::string& url, const std::atomic<bool>* cancelFlag, std::string& outBody) {
    outBody.clear();
    if (url.empty()) return false;
    HttpHandle conn(nullptr), req(nullptr);
    uint64_t len = 0;
    DWORD httpSt = 0, err = 0;
    std::wstring msg;
    if (!OpenTrustedHttpsStream(session, url, cancelFlag, conn, req, len, httpSt, err, msg)) return false;
    char buf[4096];
    for (;;) {
        if (cancelFlag && cancelFlag->load()) { outBody.clear(); return false; }
        DWORD rd = 0;
        if (!WinHttpReadData(req, buf, sizeof(buf), &rd)) { outBody.clear(); return false; }
        if (rd == 0) break;
        if (outBody.size() + rd > 65536) { outBody.clear(); return false; }
        outBody.append(buf, rd);
    }
    if (outBody.size() >= 3 && outBody.compare(0, 3, "\xEF\xBB\xBF") == 0) outBody.erase(0, 3);
    return !outBody.empty();
}

inline std::string FetchManifestSha256(HINTERNET session, const std::string& manifestUrl, const std::atomic<bool>* cancelFlag) {
    std::string body;
    if (!ReadTrustedSmallText(session, manifestUrl, cancelFlag, body)) return {};
    Json root;
    if (!Parser(body).Parse(root)) return {};
    auto sha = root.Get("sha256", Json::String);
    if (!sha || sha->text.size() != 64) return {};
    const std::string lower = ToLowerAscii(sha->text);
    return HexLower(lower) ? lower : std::string{};
}

inline std::string JsonEscape(const std::string& raw) {
    std::string out;
    out.reserve(raw.size() + 16);
    for (unsigned char c : raw) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", (unsigned)c);
                out += buf;
            } else {
                out.push_back((char)c);
            }
            break;
        }
    }
    return out;
}

// 从 https://github.com/{owner}/{name}/releases/latest 的 302 Location 中安全解析最新版本号标签（不受 api.github.com 限流影响）
inline bool ExtractTagFromLatestRedirect(const Repository& repo, const std::string& rawLocation, std::string& outTag, bool& outNoReleases) {
    outTag.clear();
    outNoReleases = false;
    if (rawLocation.empty() || rawLocation.size() > 1024) return false;
    std::string loc = rawLocation;
    if (loc.front() == '/') loc = "https://github.com" + loc;
    if (RepositoryUrl(loc, repo, "/releases")) {
        outNoReleases = true;
        return false;
    }
    const std::string base = repo.Url();
    const std::string tagSegment = "/releases/tag/";
    if (loc.size() <= base.size() + tagSegment.size()) return false;
    for (size_t i = 0; i < base.size(); ++i) {
        char a = loc[i], b = base[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
        if (a != b) return false;
    }
    if (loc.compare(base.size(), tagSegment.size(), tagSegment) != 0) return false;
    std::string tag = loc.substr(base.size() + tagSegment.size());
    if (tag.empty() || tag.size() > 128) return false;
    for (unsigned char c : tag) {
        if (c <= 0x20 || c >= 0x7F || c == '/' || c == '\\' || c == '?' || c == '#' || c == '"') return false;
    }
    Version ver;
    if (!ParseVersion(tag, ver)) return false;
    outTag = tag;
    return true;
}

// 依据已验证的 tag 与伴随 manifest JSON 拼装与 GitHub Releases API 同构的 JSON 供 Interpret 统一校验
inline std::string BuildSyntheticReleaseJson(const Repository& repo, const std::string& tag, const std::string& manifestJsonBody) {
    std::string exeName = "Mnemosyne-Setup.exe";
    std::string sha256;
    std::string sizeDigits;
    std::string notes = "已从 GitHub Releases 检测到新版本，点击「立即更新」即可一键下载并升级安装。";
    bool hasManifest = false;

    if (!manifestJsonBody.empty()) {
        std::string trimmed = manifestJsonBody;
        if (trimmed.size() >= 3 && trimmed.compare(0, 3, "\xEF\xBB\xBF") == 0) trimmed.erase(0, 3);
        Json root;
        if (Parser(trimmed).Parse(root)) {
            hasManifest = true;
            if (auto n = root.Get("name", Json::String)) {
                if (n->text == "Mnemosyne-Setup.exe" || n->text == "Nemesis-Setup.exe" || n->text == "MMfreeIME-Setup.exe") {
                    exeName = n->text;
                }
            }
            if (auto s = root.Get("sha256", Json::String); s && s->text.size() == 64) {
                std::string lower = ToLowerAscii(s->text);
                if (HexLower(lower)) sha256 = lower;
            }
            if (auto b = root.Get("bytes", Json::Number); b && Digits(b->text)) {
                sizeDigits = b->text;
            }
            if (auto nt = root.Get("notes", Json::String); nt && !nt->text.empty()) {
                notes = nt->text;
            } else if (auto bd = root.Get("body", Json::String); bd && !bd->text.empty()) {
                notes = bd->text;
            }
        }
    }

    const std::string jsonName = (exeName == "Nemesis-Setup.exe") ? "Nemesis-Setup.json" : "Mnemosyne-Setup.json";
    const std::string pageUrl = repo.Url() + "/releases/tag/" + tag;
    const std::string exeUrl = repo.Url() + "/releases/download/" + tag + "/" + exeName;
    const std::string jsonUrl = repo.Url() + "/releases/download/" + tag + "/" + jsonName;

    std::string out = "{";
    out += "\"tag_name\":\"" + JsonEscape(tag) + "\",";
    out += "\"name\":\"Mnemosyne " + JsonEscape(tag) + "\",";
    out += "\"draft\":false,";
    out += "\"prerelease\":false,";
    out += "\"html_url\":\"" + JsonEscape(pageUrl) + "\",";
    out += "\"body\":\"" + JsonEscape(notes) + "\",";
    out += "\"assets\":[{";
    out += "\"name\":\"" + JsonEscape(exeName) + "\",";
    out += "\"browser_download_url\":\"" + JsonEscape(exeUrl) + "\"";
    if (!sizeDigits.empty()) out += ",\"size\":" + sizeDigits;
    if (!sha256.empty()) out += ",\"digest\":\"sha256:" + sha256 + "\"";
    out += "}";
    if (hasManifest) {
        out += ",{\"name\":\"" + jsonName + "\",\"browser_download_url\":\"" + JsonEscape(jsonUrl) + "\"}";
    }
    out += "]}";
    return out;
}

// 零限流回退通道：当 api.github.com 触发共享 IP 匿名限流（403/429）时，
// 改走 https://github.com/{owner}/{name}/releases/latest 的 302 跳转 + Nemesis-Setup.json 伴随清单。
inline Response FetchGitHubWebFallback(HINTERNET session, const Repository& repo) {
    Response out;
    HttpHandle conn(WinHttpConnect(session, L"github.com", INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!conn) { out.error = GetLastError(); return out; }
    const auto path = Wide("/" + repo.owner + "/" + repo.name + "/releases/latest");
    HttpHandle req(WinHttpOpenRequest(conn, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!req) { out.error = GetLastError(); return out; }
    DWORD noRedir = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    DWORD disable = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &noRedir, sizeof(noRedir)) ||
        !WinHttpSetOption(req, WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable))) {
        out.error = GetLastError();
        return out;
    }
    if (!WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(req, nullptr)) {
        out.error = GetLastError();
        return out;
    }
    DWORD st = 0, stSz = sizeof(st);
    if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &st, &stSz, WINHTTP_NO_HEADER_INDEX)) {
        out.error = GetLastError();
        return out;
    }
    if (st == 404) { out.httpStatus = 404; return out; }
    if (st != 301 && st != 302 && st != 303 && st != 307 && st != 308) {
        out.httpStatus = st;
        return out;
    }
    DWORD locLen = 0;
    WinHttpQueryHeaders(req, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, nullptr, &locLen, WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || locLen == 0 || locLen > 4096) {
        out.error = ERROR_INVALID_DATA;
        return out;
    }
    std::wstring wloc(locLen / sizeof(wchar_t), L'\0');
    if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, wloc.data(), &locLen, WINHTTP_NO_HEADER_INDEX)) {
        out.error = GetLastError();
        return out;
    }
    while (!wloc.empty() && wloc.back() == L'\0') wloc.pop_back();
    std::string loc;
    for (wchar_t c : wloc) {
        if (c > 127) { out.error = ERROR_INVALID_DATA; return out; }
        loc.push_back((char)c);
    }
    std::string tag;
    bool noReleases = false;
    if (!ExtractTagFromLatestRedirect(repo, loc, tag, noReleases)) {
        if (noReleases) { out.httpStatus = 404; return out; }
        out.error = ERROR_INVALID_DATA;
        return out;
    }
    std::string manifestBody;
    if (!ReadTrustedSmallText(session, repo.Url() + "/releases/download/" + tag + "/Mnemosyne-Setup.json", nullptr, manifestBody)) {
        ReadTrustedSmallText(session, repo.Url() + "/releases/download/" + tag + "/Nemesis-Setup.json", nullptr, manifestBody);
    }
    out.httpStatus = 200;
    out.body = BuildSyntheticReleaseJson(repo, tag, manifestBody);
    return out;
}
} // namespace detail

inline Response FetchGitHub(const Repository& repo) {
    const ULONGLONG deadline = GetTickCount64() + 20000;
    Response out;
    Repository valid;
    if (!ParseRepository(repo.Url(), valid)) { out.error = ERROR_INVALID_PARAMETER; return out; }
    detail::HttpHandle session(WinHttpOpen(L"Mnemosyne-Update/2", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) { out.error = GetLastError(); return out; }
    if (!WinHttpSetTimeouts(session, 8000, 8000, 8000, 12000)) { out.error = GetLastError(); return out; }
    detail::HttpHandle connection(WinHttpConnect(session, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!connection) { out.error = GetLastError(); return out; }
    const auto path = detail::Wide("/repos/" + repo.owner + "/" + repo.name + "/releases/latest");
    detail::HttpHandle request(WinHttpOpenRequest(connection, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!request) { out.error = GetLastError(); return out; }
    DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER, disable = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects)) ||
        !WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable))) {
        out.error = GetLastError();
        return out;
    }
    if (!WinHttpSendRequest(request, L"Accept: application/vnd.github+json\r\n", (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request, nullptr)) {
        out.error = GetLastError();
        // API 节点不可达时尝试直连 github.com 网页重定向通道
        Response fb = detail::FetchGitHubWebFallback(session, repo);
        if (fb.error == 0 && (fb.httpStatus == 200 || fb.httpStatus == 404)) return fb;
        return out;
    }
    DWORD size = sizeof(out.httpStatus);
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &out.httpStatus, &size, WINHTTP_NO_HEADER_INDEX)) {
        out.error = GetLastError();
        return out;
    }
    if (out.httpStatus == 403 || out.httpStatus == 429) {
        // 共享代理/VPN 常见 api.github.com 匿名限流，自动回退至零限流的 releases/latest 跳转 + manifest 通道
        Response fb = detail::FetchGitHubWebFallback(session, repo);
        if (fb.error == 0 && (fb.httpStatus == 200 || fb.httpStatus == 404)) return fb;
        return out;
    }
    if (out.httpStatus != 200) return out;
    char buffer[8192];
    for (;;) {
        if (GetTickCount64() > deadline) { out.error = ERROR_TIMEOUT; out.body.clear(); return out; }
        DWORD read = 0;
        if (!WinHttpReadData(request, buffer, sizeof(buffer), &read)) { out.error = GetLastError(); out.body.clear(); return out; }
        if (!read) break;
        if (out.body.size() + read > MaxResponseBytes) { out.error = ERROR_FILE_TOO_LARGE; out.body.clear(); return out; }
        out.body.append(buffer, read);
    }
    return out;
}

inline Result Interpret(const Repository& repo, const Version& installed, const Response& response) {
    Result result;
    result.attempted = true;
    result.systemError = response.error;
    if (response.error) { result.status = Status::NetworkError; return result; }
    if (response.httpStatus == 404) { result.status = Status::SourceUnavailable; return result; }
    if (response.httpStatus == 403 || response.httpStatus == 429) { result.status = Status::RateLimited; return result; }
    if (response.httpStatus != 200) { result.status = Status::NetworkError; return result; }
    detail::Json root;
    if (!detail::Parser(response.body).Parse(root)) { result.status = Status::InvalidResponse; return result; }
    auto tag = root.Get("tag_name", detail::Json::String),
         draft = root.Get("draft", detail::Json::Bool),
         pre = root.Get("prerelease", detail::Json::Bool),
         url = root.Get("html_url", detail::Json::String),
         assets = root.Get("assets", detail::Json::Array);
    Version candidate;
    if (!tag || !draft || !pre || !url || !assets || !ParseVersion(tag->text, candidate)) {
        result.status = Status::InvalidResponse;
        return result;
    }
    if (draft->boolean || pre->boolean || !candidate.prerelease.empty()) {
        result.status = Status::NoStableRelease;
        return result;
    }
    if (!RepositoryUrl(url->text, repo, "/releases/tag/" + tag->text)) {
        result.status = Status::UnsafeRelease;
        return result;
    }
    result.version = tag->text;
    result.pageUrl = url->text;
    if (auto rname = root.Get("name", detail::Json::String)) result.releaseName = rname->text;
    if (auto body = root.Get("body", detail::Json::String)) result.releaseNotes = detail::CleanMarkdownNotes(body->text);

    if (Compare(candidate, installed) <= 0) {
        result.status = Status::Current;
        return result;
    }

    int bestPriority = 0; // 3 = Mnemosyne-Setup.exe, 2 = Nemesis-Setup.exe, 1 = MMfreeIME-Setup.exe
    int bestManifestPriority = 0; // 2 = Mnemosyne-Setup.json, 1 = Nemesis-Setup.json
    for (const auto& asset : assets->array) {
        auto name = asset.Get("name", detail::Json::String);
        if (!name) continue;
        if (name->text == "Mnemosyne-Setup.json" || name->text == "Nemesis-Setup.json") {
            int mprio = (name->text == "Mnemosyne-Setup.json") ? 2 : 1;
            if (mprio > bestManifestPriority) {
                auto murl = asset.Get("browser_download_url", detail::Json::String);
                if (murl && RepositoryUrl(murl->text, repo, "/releases/download/" + tag->text + "/" + name->text)) {
                    bestManifestPriority = mprio;
                    result.manifestUrl = murl->text;
                }
            }
            continue;
        }
        int prio = 0;
        if (name->text == "Mnemosyne-Setup.exe") prio = 3;
        else if (name->text == "Nemesis-Setup.exe") prio = 2;
        else if (name->text == "MMfreeIME-Setup.exe") prio = 1;
        if (prio <= bestPriority) continue;

        auto download = asset.Get("browser_download_url", detail::Json::String);
        if (!download || !RepositoryUrl(download->text, repo, "/releases/download/" + tag->text + "/" + name->text)) {
            result.status = Status::UnsafeRelease;
            result.pageUrl.clear();
            result.downloadUrl.clear();
            return result;
        }
        std::string sha;
        if (auto digest = asset.Get("digest", detail::Json::String)) {
            const auto& hash = digest->text;
            if (hash.size() != 71 || hash.compare(0, 7, "sha256:") != 0 || !HexLower(hash.substr(7))) {
                result.status = Status::UnsafeRelease;
                result.pageUrl.clear();
                result.downloadUrl.clear();
                return result;
            }
            sha = hash.substr(7);
        }
        uint64_t assetBytes = 0;
        if (auto sz = asset.Get("size", detail::Json::Number); sz && Digits(sz->text)) {
            assetBytes = std::strtoull(sz->text.c_str(), nullptr, 10);
        }
        bestPriority = prio;
        result.downloadUrl = download->text;
        result.sha256 = sha;
        result.assetSize = assetBytes;
    }
    result.status = Status::UpdateAvailable;
    return result;
}

inline Result Check(const Options& options, const std::string& installedVersion, bool manual, uint64_t nowUnix, const Transport& transport = FetchGitHub) {
    if (options.repository.empty()) return { Status::NotConfigured };
    Repository repo;
    if (!ParseRepository(options.repository, repo)) return { Status::InvalidRepository };
    if (!manual && !options.automatic) return { Status::Disabled };
    if (!manual && options.lastAttemptUnix && (nowUnix < options.lastAttemptUnix || nowUnix - options.lastAttemptUnix < 86400)) return { Status::NotDue };
    Version installed;
    if (!ParseVersion(installedVersion, installed)) return { Status::InvalidVersion };
    try {
        return Interpret(repo, installed, transport(repo));
    } catch (...) {
        Result failure;
        failure.status = Status::NetworkError;
        failure.attempted = true;
        failure.systemError = ERROR_UNHANDLED_EXCEPTION;
        return failure;
    }
}

// 流式下载 GitHub Release 安装包并执行双重校验（SHA256 + Windows PE/MMFREE03 封包结构）
inline DownloadOutcome DownloadGitHubReleaseAsset(
    const std::string& downloadUrl,
    const std::string& manifestUrl,
    const std::string& expectedSha256In,
    uint64_t expectedSize,
    const std::wstring& destPath,
    const std::atomic<bool>* cancelFlag,
    const DownloadProgressFn& onProgress)
{
    DownloadOutcome out;
    out.localPath = destPath;
    if (downloadUrl.empty() || destPath.empty()) {
        out.errorMessage = L"缺少有效的安装包下载地址。";
        return out;
    }

    detail::HttpHandle session(WinHttpOpen(L"Mnemosyne-Update/2", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) {
        out.systemError = GetLastError();
        out.errorMessage = L"初始化 Windows 网络模块失败。";
        return out;
    }
    WinHttpSetTimeouts(session, 10000, 15000, 15000, 30000);

    std::string expectedSha256 = ToLowerAscii(expectedSha256In);
    if (expectedSha256.empty() && !manifestUrl.empty()) {
        expectedSha256 = detail::FetchManifestSha256(session, manifestUrl, cancelFlag);
    }

    detail::HttpHandle conn(nullptr), req(nullptr);
    uint64_t contentLen = 0;
    DWORD httpSt = 0;
    if (!detail::OpenTrustedHttpsStream(session, downloadUrl, cancelFlag, conn, req, contentLen, httpSt, out.systemError, out.errorMessage)) {
        out.cancelled = cancelFlag && cancelFlag->load();
        return out;
    }
    const uint64_t totalBytes = contentLen > 0 ? contentLen : expectedSize;
    if (totalBytes > MaxInstallerBytes) {
        out.errorMessage = L"远端安装包体积超出安全限制，已中止下载。";
        return out;
    }

    const std::wstring partPath = destPath + L".part";
    HANDLE file = CreateFileW(partPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        out.systemError = GetLastError();
        out.errorMessage = L"无法创建临时下载文件，请检查磁盘空间。";
        return out;
    }

    detail::Sha256Hasher hasher;
    std::vector<BYTE> buf(65536);
    uint64_t writtenTotal = 0;
    ULONGLONG lastTick = GetTickCount64();
    uint64_t lastBytes = 0;
    uint64_t speedBps = 0;
    bool ioFailed = false;

    for (;;) {
        if (cancelFlag && cancelFlag->load()) {
            out.cancelled = true;
            out.errorMessage = L"已取消下载。";
            break;
        }
        DWORD read = 0;
        if (!WinHttpReadData(req, buf.data(), (DWORD)buf.size(), &read)) {
            out.systemError = GetLastError();
            out.errorMessage = L"下载中断（网络连接异常），请点击重试。";
            ioFailed = true;
            break;
        }
        if (read == 0) break;
        if (writtenTotal + read > MaxInstallerBytes) {
            out.errorMessage = L"下载数据超出安全上限，已中止。";
            ioFailed = true;
            break;
        }
        DWORD wr = 0;
        if (!WriteFile(file, buf.data(), read, &wr, nullptr) || wr != read) {
            out.systemError = GetLastError();
            out.errorMessage = L"写入临时安装包失败，请检查磁盘可用空间。";
            ioFailed = true;
            break;
        }
        if (hasher.Ok()) hasher.Update(buf.data(), read);
        writtenTotal += read;

        ULONGLONG now = GetTickCount64();
        if (now - lastTick >= 200 || (totalBytes > 0 && writtenTotal >= totalBytes)) {
            ULONGLONG dt = now > lastTick ? (now - lastTick) : 1;
            speedBps = ((writtenTotal - lastBytes) * 1000ull) / dt;
            lastTick = now;
            lastBytes = writtenTotal;
            if (onProgress) onProgress(writtenTotal, totalBytes, speedBps);
        }
    }

    if (!ioFailed && !out.cancelled) FlushFileBuffers(file);
    CloseHandle(file);

    if (out.cancelled || ioFailed) {
        DeleteFileW(partPath.c_str());
        return out;
    }

    if (contentLen > 0 && writtenTotal != contentLen) {
        DeleteFileW(partPath.c_str());
        out.errorMessage = L"安装包未完整下载，请重试。";
        return out;
    }

    if (!hasher.FinishHex(out.computedSha256)) {
        DeleteFileW(partPath.c_str());
        out.errorMessage = L"计算安装包 SHA256 校验值失败。";
        return out;
    }

    if (!expectedSha256.empty() && out.computedSha256 != expectedSha256) {
        DeleteFileW(partPath.c_str());
        out.errorMessage = L"安装包 SHA256 校验不一致，已自动删除以保护系统安全。";
        return out;
    }

    std::wstring structErr;
    if (!VerifyNemesisInstallerStructure(partPath, structErr)) {
        DeleteFileW(partPath.c_str());
        out.errorMessage = structErr;
        return out;
    }

    if (!MoveFileExW(partPath.c_str(), destPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        out.systemError = GetLastError();
        DeleteFileW(partPath.c_str());
        out.errorMessage = L"无法保存已校验的安装包文件。";
        return out;
    }

    out.bytesWritten = writtenTotal;
    out.ok = true;
    return out;
}

inline const wchar_t* Message(Status status) {
    switch (status) {
    case Status::NotConfigured: return L"尚未配置公开仓库，更新检查已暂停。";
    case Status::Disabled: return L"自动检查已关闭，可随时手动检查更新。";
    case Status::NotDue: return L"今天已检查过更新，暂不重复请求。";
    case Status::InvalidRepository: return L"请填写 https://github.com/所有者/仓库。";
    case Status::InvalidVersion: return L"当前版本号尚未配置，无法比较更新。";
    case Status::SourceUnavailable: return L"仓库不存在、未公开，或尚无正式发布版。";
    case Status::RateLimited: return L"GitHub 请求频率受限，请稍后再试。";
    case Status::NetworkError: return L"暂时无法连接更新源，未判断是否为最新版。";
    case Status::InvalidResponse: return L"发布信息格式不受支持，未判断是否为最新版。";
    case Status::UnsafeRelease: return L"发布地址或安装资源不属于配置的仓库，已忽略。";
    case Status::NoStableRelease: return L"没有可用的正式发布版。";
    case Status::Current: return L"当前已是最新版本。";
    case Status::UpdateAvailable: return L"发现新版本，点击「立即更新」即可一键下载并升级安装。";
    }
    return L"更新状态未知。";
}
} // namespace mnemosyne::updates

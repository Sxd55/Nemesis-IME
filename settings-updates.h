#pragma once
// 设置与弹窗进程专用：异步检查更新 + 一键流式下载校验 + 唤醒 /update 无缝升级控制器。
// 绝不在 TSF DLL 进程内引入，所有网络与文件 I/O 均在独立后台线程完成，不阻塞界面。
#include "update-service.h"
#include <shellapi.h>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <memory>
#include <mutex>
#include <ostream>
#include <sstream>
#include <thread>
#pragma comment(lib, "shell32.lib")

namespace imesettings {
constexpr UINT_PTR kUpdateRepaintTimer = 0x4D55;

enum class UpdateStage {
    Idle = 0,
    Checking,
    Current,
    Available,
    Downloading,
    Verifying,
    ReadyToInstall,
    Launching,
    Failed
};

struct UpdateSnapshot {
    bool automatic = false;
    bool busy = false;
    bool hasRelease = false;
    bool canOneClick = false;
    bool downloading = false;
    bool readyToLaunch = false;
    UpdateStage stage = UpdateStage::Idle;
    int downloadPercent = 0;
    uint64_t downloadedBytes = 0;
    uint64_t totalBytes = 0;
    uint64_t speedBps = 0;
    uint64_t assetSize = 0;
    std::wstring repository;
    std::wstring statusText;
    std::wstring releaseTitle;
    std::wstring releaseNotes;
    std::wstring progressText;
    std::string version;
    std::string pageUrl;
    std::string downloadUrl;
    std::string skippedVersion;
};

namespace update_detail {
using namespace mnemosyne::updates;

inline uint64_t Now() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER value;
    value.LowPart = ft.dwLowDateTime;
    value.HighPart = ft.dwHighDateTime;
    return value.QuadPart / 10000000ULL - 11644473600ULL;
}

inline std::string Trim(std::string value) {
    const auto begin = value.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    const auto end = value.find_last_not_of(" \t\r\n");
    return value.substr(begin, end - begin + 1);
}

inline std::wstring AbsolutePath(const std::wstring& path) {
    if (path.empty()) return {};
    const DWORD n = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (!n || n > 32768) return {};
    std::wstring out(n, 0);
    const DWORD got = GetFullPathNameW(path.c_str(), n, out.data(), nullptr);
    if (!got || got >= n) return {};
    out.resize(got);
    return out;
}

inline std::wstring FormatBytes(uint64_t bytes) {
    wchar_t buf[64]{};
    if (bytes >= 1024ull * 1024ull) {
        swprintf_s(buf, L"%.1f MB", (double)bytes / (1024.0 * 1024.0));
    } else if (bytes >= 1024ull) {
        swprintf_s(buf, L"%.0f KB", (double)bytes / 1024.0);
    } else {
        swprintf_s(buf, L"%llu B", (unsigned long long)bytes);
    }
    return buf;
}

inline std::wstring SanitizeFilenameToken(const std::string& raw) {
    std::wstring out;
    for (char c : raw) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_') {
            out.push_back((wchar_t)c);
        }
    }
    return out.empty() ? L"latest" : out;
}

inline std::wstring MakeTempInstallerPath(const std::string& versionTag) {
    wchar_t temp[MAX_PATH]{};
    DWORD n = GetTempPathW(MAX_PATH, temp);
    std::wstring dir = (n > 0 && n < MAX_PATH) ? std::wstring(temp, n) : L".\\";
    if (!dir.empty() && dir.back() != L'\\') dir.push_back(L'\\');
    dir += L"Mnemosyne-Updates";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\Mnemosyne-Setup-" + SanitizeFilenameToken(versionTag) + L".exe";
}

inline bool ReadBytes(const std::wstring& path, std::string& bytes, DWORD& error) {
    bytes.clear();
    error = 0;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND;
    }
    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 1024 * 1024) {
        error = ERROR_FILE_TOO_LARGE;
        CloseHandle(file);
        return false;
    }
    bytes.resize((size_t)size.QuadPart);
    size_t offset = 0;
    while (offset < bytes.size()) {
        DWORD read = 0;
        if (!ReadFile(file, bytes.data() + offset, (DWORD)(bytes.size() - offset), &read, nullptr) || !read) {
            error = GetLastError();
            if (!error) error = ERROR_READ_FAULT;
            CloseHandle(file);
            return false;
        }
        offset += read;
    }
    CloseHandle(file);
    return true;
}

inline bool UpdateKey(const std::string& line) {
    const auto equal = line.find('=');
    if (equal == std::string::npos) return false;
    const auto key = Trim(line.substr(0, equal));
    return key == "update_auto" || key == "update_repository" || key == "update_last_check" || key == "update_skipped_version";
}

inline void Fields(std::ostream& out, const Options& options) {
    out << "\n[updates]\nautomatic=" << (options.automatic ? 1 : 0)
        << "\nrepository=" << options.repository
        << "\nlast_attempt_unix=" << options.lastAttemptUnix;
    if (!options.skippedVersion.empty()) {
        out << "\nskipped_version=" << options.skippedVersion;
    }
    out << "\n";
}

struct LoadedOptions {
    Options options;
    bool hasRepoKey = false;
    bool hasAutoKey = false;
};

inline LoadedOptions LoadEx(const std::wstring& path, DWORD& error) {
    LoadedOptions loaded;
    std::string bytes;
    if (!ReadBytes(path, bytes, error)) return loaded;
    size_t start = 0;
    bool section = false;
    while (start < bytes.size()) {
        size_t end = bytes.find('\n', start);
        if (end == std::string::npos) end = bytes.size();
        auto line = Trim(bytes.substr(start, end - start));
        if (start == 0 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);
        start = end + 1;
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') { section = line == "[updates]"; continue; }
        auto equal = line.find('=');
        if (equal == std::string::npos) continue;
        const auto key = Trim(line.substr(0, equal)), value = Trim(line.substr(equal + 1));
        if ((section && key == "automatic") || key == "update_auto") {
            loaded.hasAutoKey = true;
            loaded.options.automatic = value == "1" || value == "true" || value == "on";
        } else if ((section && key == "repository") || key == "update_repository") {
            loaded.hasRepoKey = true;
            Repository repo;
            loaded.options.repository = ParseRepository(value, repo) ? repo.Url() : value;
        } else if ((section && key == "last_attempt_unix") || key == "update_last_check") {
            uint64_t n = 0;
            bool valid = !value.empty() && value.size() <= 20;
            for (char c : value) {
                if (c < '0' || c > '9' || n > (UINT64_MAX - (uint64_t)(c - '0')) / 10) { valid = false; break; }
                n = n * 10 + (uint64_t)(c - '0');
            }
            loaded.options.lastAttemptUnix = valid ? n : 0;
        } else if ((section && key == "skipped_version") || key == "update_skipped_version") {
            loaded.options.skippedVersion = value;
        }
    }
    return loaded;
}

inline Options Load(const std::wstring& path, DWORD& error) {
    return LoadEx(path, error).options;
}

inline uint64_t PathHash(const std::wstring& path) {
    uint64_t hash = 1469598103934665603ULL;
    for (wchar_t c : path) {
        if (c >= L'A' && c <= L'Z') c = (wchar_t)(c + 32);
        hash ^= (uint64_t)c;
        hash *= 1099511628211ULL;
    }
    return hash;
}

inline bool Save(const std::wstring& path, const Options& options, DWORD& error) {
    error = 0;
    if (path.empty()) { error = ERROR_INVALID_NAME; return false; }
    Repository repo;
    if (!options.repository.empty() && !ParseRepository(options.repository, repo)) { error = ERROR_INVALID_DATA; return false; }
    const std::wstring mutexName = L"Local\\Mnemosyne.UpdateSettings." + std::to_wstring(PathHash(path));
    HANDLE mutex = CreateMutexW(nullptr, FALSE, mutexName.c_str());
    if (!mutex) { error = GetLastError(); return false; }
    const DWORD wait = WaitForSingleObject(mutex, 250);
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) { error = ERROR_BUSY; CloseHandle(mutex); return false; }
    std::string old;
    if (!ReadBytes(path, old, error)) { ReleaseMutex(mutex); CloseHandle(mutex); return false; }
    std::string preserved;
    size_t start = 0;
    bool section = false;
    while (start < old.size()) {
        auto end = old.find('\n', start);
        if (end == std::string::npos) end = old.size();
        auto line = old.substr(start, end - start), trimmed = Trim(line);
        if (trimmed.size() > 1 && trimmed.front() == '[' && trimmed.back() == ']') section = trimmed == "[updates]";
        if (!section && !UpdateKey(line)) { preserved += line; preserved += '\n'; }
        start = end + 1;
    }
    std::ostringstream output;
    output << preserved;
    Fields(output, options);
    const auto bytes = output.str();
    const std::wstring temporary = path + L".update-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetCurrentThreadId()) + L".tmp";
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    bool okay = file != INVALID_HANDLE_VALUE;
    if (okay) {
        size_t offset = 0;
        while (offset < bytes.size()) {
            DWORD written = 0;
            if (!WriteFile(file, bytes.data() + offset, (DWORD)(bytes.size() - offset), &written, nullptr) || !written) { okay = false; break; }
            offset += written;
        }
        if (okay) okay = FlushFileBuffers(file) != FALSE;
        if (!okay) error = GetLastError();
        CloseHandle(file);
    } else error = GetLastError();
    if (okay && !MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { error = GetLastError(); okay = false; }
    if (!okay) DeleteFileW(temporary.c_str());
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return okay;
}
} // namespace update_detail

class UpdateController {
    using Options = mnemosyne::updates::Options;
    using Status = mnemosyne::updates::Status;
    using Result = mnemosyne::updates::Result;

    struct Shared {
        mutable std::mutex mutex;
        Options options;
        Result result;
        std::wstring message;
        std::wstring progressText;
        std::wstring readyInstallerPath;
        UpdateStage stage = UpdateStage::Idle;
        int downloadPercent = 0;
        uint64_t downloadedBytes = 0;
        uint64_t totalBytes = 0;
        uint64_t speedBps = 0;
        bool readyToLaunch = false;
        uint64_t generation = 1, request = 0;
        bool busy = false, completion = false, closed = false;
        std::shared_ptr<std::atomic<bool>> cancelDownload;
    };

    std::shared_ptr<Shared> state_ = std::make_shared<Shared>();
    std::wstring path_;
    std::string installedVersion_;
    mnemosyne::updates::Transport transport_;
    mnemosyne::updates::DownloadTransport downloader_;

    void ShowFailure(const wchar_t* message) {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->message = message;
    }

    bool Begin(bool manual) {
        using namespace mnemosyne::updates;
        Options options;
        uint64_t generation = 0, request = 0, now = update_detail::Now();
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            if (state_->closed || state_->busy) return false;
            options = state_->options;
            Status stop = Status::UpdateAvailable;
            Repository repo;
            Version version;
            if (options.repository.empty()) stop = Status::NotConfigured;
            else if (!ParseRepository(options.repository, repo)) stop = Status::InvalidRepository;
            else if (!manual && !options.automatic) stop = Status::Disabled;
            else if (!manual && options.lastAttemptUnix && (now < options.lastAttemptUnix || now - options.lastAttemptUnix < 86400)) stop = Status::NotDue;
            else if (!ParseVersion(installedVersion_, version)) stop = Status::InvalidVersion;
            if (stop != Status::UpdateAvailable) {
                state_->result = { stop };
                state_->message = Message(stop);
                state_->stage = UpdateStage::Idle;
                return false;
            }
            state_->busy = true;
            state_->completion = false;
            state_->readyToLaunch = false;
            state_->readyInstallerPath.clear();
            state_->stage = UpdateStage::Checking;
            state_->message = L"正在检查 GitHub 最新正式版本…";
            state_->progressText.clear();
            state_->result = {};
            generation = state_->generation;
            request = ++state_->request;
        }
        const auto checkOptions = options;
        options.lastAttemptUnix = now;
        DWORD saveError = 0;
        if (!update_detail::Save(path_, options, saveError)) {
            std::lock_guard<std::mutex> lock(state_->mutex);
            state_->busy = false;
            state_->stage = UpdateStage::Failed;
            state_->message = L"无法保存检查时间，未开始网络请求。";
            return false;
        }
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            state_->options.lastAttemptUnix = now;
        }
        auto state = state_;
        const auto version = installedVersion_;
        const auto transport = transport_;
        try {
            std::thread([state, checkOptions, version, manual, now, transport, generation, request] {
                auto result = mnemosyne::updates::Check(checkOptions, version, manual, now, transport);
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->request != request) return;
                state->busy = false;
                if (state->closed || state->generation != generation) return;
                state->result = std::move(result);
                if (state->result.status == Status::UpdateAvailable) {
                    state->stage = UpdateStage::Available;
                    state->message = L"发现新版本 " + detail::Utf8ToWide(state->result.version) +
                        (state->result.downloadUrl.empty() ? L"，可前往发布页下载。" : L"，点击「立即更新」即可一键升级。");
                } else if (state->result.status == Status::Current) {
                    state->stage = UpdateStage::Current;
                    state->message = L"当前已是最新版本（" + detail::Utf8ToWide(version) + L"）。";
                } else {
                    state->stage = UpdateStage::Failed;
                    state->message = mnemosyne::updates::Message(state->result.status);
                }
                state->completion = true;
                if (state->result.attempted) state->options.lastAttemptUnix = now;
            }).detach();
        } catch (...) {
            std::lock_guard<std::mutex> lock(state_->mutex);
            state_->busy = false;
            state_->stage = UpdateStage::Failed;
            state_->message = L"未能启动后台检查，请稍后重试。";
            state_->result = { Status::NetworkError };
            return false;
        }
        return true;
    }

public:
    explicit UpdateController(
        mnemosyne::updates::Transport transport = mnemosyne::updates::FetchGitHub,
        mnemosyne::updates::DownloadTransport downloader = mnemosyne::updates::DownloadGitHubReleaseAsset)
        : transport_(std::move(transport)), downloader_(std::move(downloader)) {}

    ~UpdateController() { Shutdown(); }
    UpdateController(const UpdateController&) = delete;
    UpdateController& operator=(const UpdateController&) = delete;

    // defaultRepo 仅在配置文件尚未写入 repository 字段时生效（既保证新装机零配置一键更新，也不破坏测试隔离与用户主动清空选择）
    void Initialize(const std::wstring& iniPath, const std::string& version,
                    const std::string& defaultRepo = "", bool defaultAuto = false) {
        Shutdown();
        path_ = update_detail::AbsolutePath(iniPath);
        installedVersion_ = version;
        state_ = std::make_shared<Shared>();
        DWORD error = 0;
        auto loaded = update_detail::LoadEx(path_, error);
        if (!loaded.hasRepoKey && !defaultRepo.empty()) {
            mnemosyne::updates::Repository r;
            if (mnemosyne::updates::ParseRepository(defaultRepo, r)) {
                loaded.options.repository = r.Url();
            }
        }
        if (!loaded.hasAutoKey && defaultAuto && !loaded.options.repository.empty()) {
            loaded.options.automatic = true;
        }
        state_->options = std::move(loaded.options);
        state_->result.status = state_->options.repository.empty() ? Status::NotConfigured : Status::Disabled;
        state_->stage = UpdateStage::Idle;
        if (error && error != ERROR_FILE_NOT_FOUND) {
            state_->message = L"无法读取更新配置；默认不检查网络。";
        } else if (state_->options.repository.empty()) {
            state_->message = mnemosyne::updates::Message(Status::NotConfigured);
        } else if (state_->options.automatic) {
            state_->message = L"已开启每日自动检查，也可随时点击「检查更新」。";
        } else {
            state_->message = mnemosyne::updates::Message(Status::Disabled);
        }
    }

    UpdateSnapshot GetSnapshot() const {
        std::lock_guard<std::mutex> lock(state_->mutex);
        UpdateSnapshot out;
        out.automatic = state_->options.automatic;
        out.busy = state_->busy;
        out.stage = state_->stage;
        out.downloading = state_->busy && (state_->stage == UpdateStage::Downloading || state_->stage == UpdateStage::Verifying);
        out.readyToLaunch = state_->readyToLaunch && !state_->readyInstallerPath.empty();
        out.repository = mnemosyne::updates::detail::Wide(state_->options.repository);
        out.statusText = state_->message;
        out.progressText = state_->progressText;
        out.downloadPercent = state_->downloadPercent;
        out.downloadedBytes = state_->downloadedBytes;
        out.totalBytes = state_->totalBytes;
        out.speedBps = state_->speedBps;
        out.assetSize = state_->result.assetSize;
        out.version = state_->result.version;
        out.pageUrl = state_->result.pageUrl;
        out.downloadUrl = state_->result.downloadUrl;
        out.skippedVersion = state_->options.skippedVersion;
        out.releaseTitle = mnemosyne::updates::detail::Utf8ToWide(
            state_->result.releaseName.empty() ? state_->result.version : state_->result.releaseName);
        out.releaseNotes = mnemosyne::updates::detail::Utf8ToWide(state_->result.releaseNotes);
        out.hasRelease = !out.busy && state_->result.status == Status::UpdateAvailable && !out.pageUrl.empty();
        out.canOneClick = out.hasRelease && !out.downloadUrl.empty();
        return out;
    }

    bool SetRepository(const std::wstring& value) {
        std::string ascii;
        for (wchar_t c : value) {
            if (c > 127) { ShowFailure(L"仓库地址应为 https://github.com/所有者/仓库。 "); return false; }
            ascii += (char)c;
        }
        ascii = update_detail::Trim(ascii);
        mnemosyne::updates::Repository repo;
        if (!ascii.empty() && !mnemosyne::updates::ParseRepository(ascii, repo)) {
            ShowFailure(mnemosyne::updates::Message(Status::InvalidRepository));
            return false;
        }
        if (!ascii.empty()) ascii = repo.Url();
        Options options;
        { std::lock_guard<std::mutex> lock(state_->mutex); options = state_->options; }
        if (options.repository == ascii) return true;
        options.repository = ascii;
        options.lastAttemptUnix = 0;
        DWORD error = 0;
        if (!update_detail::Save(path_, options, error)) {
            ShowFailure(L"仓库设置未能保存，原设置保持不变。 ");
            return false;
        }
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            if (state_->cancelDownload) state_->cancelDownload->store(true);
            state_->options = options;
            ++state_->generation;
            state_->completion = false;
            state_->readyToLaunch = false;
            state_->readyInstallerPath.clear();
            state_->result = {};
            state_->stage = UpdateStage::Idle;
            state_->message = ascii.empty() ? mnemosyne::updates::Message(Status::NotConfigured) : L"仓库已保存，可点击「检查更新」。";
        }
        return true;
    }

    bool SetAutomatic(bool automatic) {
        Options options;
        { std::lock_guard<std::mutex> lock(state_->mutex); options = state_->options; }
        options.automatic = automatic;
        DWORD error = 0;
        if (!update_detail::Save(path_, options, error)) {
            ShowFailure(L"自动检查设置未能保存，原设置保持不变。 ");
            return false;
        }
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            state_->options = options;
            ++state_->generation;
            state_->completion = false;
            state_->result = {};
            state_->stage = UpdateStage::Idle;
            state_->message = options.repository.empty()
                ? mnemosyne::updates::Message(Status::NotConfigured)
                : automatic ? L"自动检查已开启，每天静默检查一次新版本。" : mnemosyne::updates::Message(Status::Disabled);
        }
        return true;
    }

    bool SkipAvailableVersion() {
        Options options;
        std::string ver;
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            ver = state_->result.version;
            if (ver.empty()) return false;
            options = state_->options;
            options.skippedVersion = ver;
        }
        DWORD error = 0;
        if (!update_detail::Save(path_, options, error)) return false;
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            state_->options.skippedVersion = ver;
            state_->message = L"已跳过版本 " + mnemosyne::updates::detail::Utf8ToWide(ver) + L"，下个新版发布时再提醒您。";
        }
        return true;
    }

    bool CheckNow() { return Begin(true); }
    bool MaybeCheckAutomatic() { return Begin(false); }

    // 一键下载并校验新版安装包（完成后设置 readyToLaunch，由 UI 线程拉起 /update 无缝升级）
    bool StartOneClickUpdate(const std::wstring& overrideDestPath = L"") {
        std::string downloadUrl, manifestUrl, sha256, version;
        uint64_t expectedSize = 0, generation = 0, request = 0;
        std::shared_ptr<std::atomic<bool>> cancelFlag;
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            if (state_->closed || state_->busy) return false;
            if (state_->result.status != Status::UpdateAvailable || state_->result.downloadUrl.empty()) return false;
            downloadUrl = state_->result.downloadUrl;
            manifestUrl = state_->result.manifestUrl;
            sha256 = state_->result.sha256;
            version = state_->result.version;
            expectedSize = state_->result.assetSize;
            state_->busy = true;
            state_->completion = false;
            state_->readyToLaunch = false;
            state_->readyInstallerPath.clear();
            state_->stage = UpdateStage::Downloading;
            state_->downloadPercent = 0;
            state_->downloadedBytes = 0;
            state_->totalBytes = expectedSize;
            state_->speedBps = 0;
            state_->message = L"正在下载新版本 " + mnemosyne::updates::detail::Utf8ToWide(version) + L"…";
            state_->progressText = L"正在连接 GitHub 下载节点…";
            cancelFlag = std::make_shared<std::atomic<bool>>(false);
            state_->cancelDownload = cancelFlag;
            generation = state_->generation;
            request = ++state_->request;
        }

        const std::wstring destPath = overrideDestPath.empty() ? update_detail::MakeTempInstallerPath(version) : overrideDestPath;
        auto state = state_;
        auto downloader = downloader_;
        try {
            std::thread([state, downloader, downloadUrl, manifestUrl, sha256, expectedSize, version, destPath, cancelFlag, generation, request] {
                auto onProgress = [state, version, generation, request](uint64_t dl, uint64_t tot, uint64_t bps) {
                    std::lock_guard<std::mutex> lock(state->mutex);
                    if (state->closed || state->generation != generation || state->request != request) return;
                    state->downloadedBytes = dl;
                    if (tot > 0) state->totalBytes = tot;
                    state->speedBps = bps;
                    const uint64_t denom = tot > 0 ? tot : state->totalBytes;
                    state->downloadPercent = denom > 0 ? (int)((std::min)(100ull, (dl * 100ull) / denom)) : 0;
                    if (denom > 0 && dl >= denom) {
                        state->stage = UpdateStage::Verifying;
                        state->progressText = L"下载完成，正在校验 SHA256 与安装包签名…";
                    } else {
                        std::wstring txt = L"已下载 " + update_detail::FormatBytes(dl);
                        if (denom > 0) txt += L" / " + update_detail::FormatBytes(denom);
                        if (bps > 0) txt += L"  ·  " + update_detail::FormatBytes(bps) + L"/s";
                        state->progressText = std::move(txt);
                    }
                };

                auto outcome = downloader(downloadUrl, manifestUrl, sha256, expectedSize, destPath, cancelFlag.get(), onProgress);
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->request != request) return;
                state->busy = false;
                state->cancelDownload.reset();
                if (state->closed || state->generation != generation) return;
                state->completion = true;
                if (outcome.ok) {
                    state->downloadPercent = 100;
                    state->stage = UpdateStage::ReadyToInstall;
                    state->readyInstallerPath = outcome.localPath;
                    state->readyToLaunch = true;
                    state->progressText = L"校验通过，正在启动无缝安装程序…";
                    state->message = L"新版本已下载并校验通过，正在自动启动升级…";
                } else if (outcome.cancelled) {
                    state->stage = UpdateStage::Available;
                    state->downloadPercent = 0;
                    state->progressText.clear();
                    state->message = L"已取消下载，可随时再次点击「立即更新」。";
                } else {
                    state->stage = UpdateStage::Failed;
                    state->progressText.clear();
                    state->message = outcome.errorMessage.empty() ? L"下载更新失败，请重试或打开发布页手动下载。" : outcome.errorMessage;
                }
            }).detach();
        } catch (...) {
            std::lock_guard<std::mutex> lock(state_->mutex);
            state_->busy = false;
            state_->cancelDownload.reset();
            state_->stage = UpdateStage::Failed;
            state_->message = L"无法启动下载线程，请稍后重试。";
            return false;
        }
        return true;
    }

    void CancelDownload() {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (state_->cancelDownload) state_->cancelDownload->store(true);
    }

    bool TakeReadyInstaller(std::wstring& outPath) {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (!state_->readyToLaunch || state_->readyInstallerPath.empty()) return false;
        outPath = state_->readyInstallerPath;
        state_->readyToLaunch = false;
        state_->stage = UpdateStage::Launching;
        return true;
    }

    void NotifyLaunchCancelled() {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->stage = UpdateStage::Available;
        state_->progressText.clear();
        state_->message = L"已取消管理员授权，可随时再次点击「立即更新」。";
    }

    static bool LaunchDownloadedInstaller(HWND owner, const std::wstring& installerPath, bool reopenSettings) {
        if (installerPath.empty()) return false;
        std::wstring params = reopenSettings ? L"/update /reopen-settings" : L"/update";
        HINSTANCE res = ShellExecuteW(owner, L"runas", installerPath.c_str(), params.c_str(), nullptr, SW_SHOWNORMAL);
        return (INT_PTR)res > 32;
    }

    bool Poll(HWND owner = nullptr) {
        bool busy = false;
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            busy = state_->busy;
            state_->completion = false;
        }
        if (owner) InvalidateRect(owner, nullptr, FALSE);
        return busy;
    }

    void WriteFields(std::ostream& output) const {
        std::lock_guard<std::mutex> lock(state_->mutex);
        update_detail::Fields(output, state_->options);
    }

    bool OpenReleasePage(HWND owner) const {
        auto snapshot = GetSnapshot();
        if (!snapshot.hasRelease) return false;
        mnemosyne::updates::Repository repo;
        std::string repository;
        for (wchar_t c : snapshot.repository) {
            if (c > 127) return false;
            repository += (char)c;
        }
        if (!mnemosyne::updates::ParseRepository(repository, repo) ||
            !mnemosyne::updates::RepositoryUrl(snapshot.pageUrl, repo, "/releases/tag/" + snapshot.version)) return false;
        const auto url = mnemosyne::updates::detail::Wide(snapshot.pageUrl);
        return (INT_PTR)ShellExecuteW(owner, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32;
    }

    void Shutdown() {
        if (!state_) return;
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->closed = true;
        if (state_->cancelDownload) state_->cancelDownload->store(true);
        ++state_->generation;
        state_->completion = false;
        state_->readyToLaunch = false;
    }
};
} // namespace imesettings

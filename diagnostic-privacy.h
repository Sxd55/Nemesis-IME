#pragma once
// Explicit five-minute metadata diagnostics. No environment flag enables logs.
#include <windows.h>
#include <strsafe.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#pragma comment(lib, "advapi32.lib")

namespace imeprivacy {
constexpr unsigned kMaxDiagnosticSeconds = 300;
struct DiagnosticStatus {
    bool active = false, appliesToProcess = false;
    unsigned remainingSeconds = 0;
    DWORD targetProcessId = 0; // 0: this installation in this logon session.
    HRESULT result = S_OK;
};
enum class DiagnosticEvent {
    Lifecycle, Candidate, Commit, Memory, Punctuation, Route, Privacy, Failure,
    Initialization, Menu, Warning, Guard, Learning, Association, KeyDispatch,
    Mode, Shift, Host, StaleImage, License, Recovery
};
namespace diagnostic_detail {
constexpr LONG64 kMagic = 0x4D4E454D44494131LL;
struct alignas(8) SharedSession {
    volatile LONG64 sequence, magic, started, deadline, targetPid, targetCreation;
};
inline LONG64 Read(volatile LONG64* value) noexcept {
    return InterlockedCompareExchange64(value, 0, 0);
}
inline bool ModuleDirectory(HINSTANCE instance, wchar_t* path, size_t capacity) noexcept {
    if (!path || capacity < 2 || capacity > MAXDWORD) return false;
    if (!instance && !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&ModuleDirectory), &instance)) return false;
    DWORD n = GetModuleFileNameW(instance, path, static_cast<DWORD>(capacity));
    if (!n || n >= capacity) return false;
    while (n && path[n - 1] != L'\\' && path[n - 1] != L'/') --n;
    if (!n) return false;
    path[n] = 0; return true;
}
inline bool ProcessCreation(DWORD pid, LONG64& creation) noexcept {
    HANDLE process = pid == GetCurrentProcessId() ? GetCurrentProcess() :
        OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return false;
    FILETIME made = {}, ended = {}, kernel = {}, user = {};
    const bool ok = GetProcessTimes(process, &made, &ended, &kernel, &user) != FALSE;
    if (pid != GetCurrentProcessId()) CloseHandle(process);
    if (ok) creation = (static_cast<LONG64>(made.dwHighDateTime) << 32) | made.dwLowDateTime;
    return ok;
}
inline bool MappingName(wchar_t* name, size_t capacity) noexcept {
    wchar_t directory[32768] = {};
    if (!ModuleDirectory(nullptr, directory, _countof(directory))) return false;
    std::uint64_t hash = 1469598103934665603ULL;
    for (const wchar_t* p = directory; *p; ++p) {
        wchar_t c = *p;
        if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
        if (c == L'/') c = L'\\';
        hash ^= static_cast<unsigned>(c); hash *= 1099511628211ULL;
    }
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_STATISTICS statistics = {}; DWORD size = 0;
    const bool ok = GetTokenInformation(token, TokenStatistics, &statistics,
                                        sizeof(statistics), &size) != FALSE;
    CloseHandle(token);
    return ok && SUCCEEDED(StringCchPrintfW(name, capacity,
        L"Local\\Mnemosyne.Diagnostics.%08lX%08lX.%016llX.v1",
        static_cast<unsigned long>(statistics.AuthenticationId.HighPart),
        static_cast<unsigned long>(statistics.AuthenticationId.LowPart),
        static_cast<unsigned long long>(hash)));
}
struct Storage {
    HANDLE mapping = nullptr;
    SharedSession* state = nullptr;
    HRESULT result = E_FAIL;
    Storage() noexcept {
        wchar_t name[128] = {};
        if (!MappingName(name, _countof(name))) return;
        // Volatile, logon/install-scoped metadata. The token's default DACL applies.
        mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
                                     0, sizeof(SharedSession), name);
        if (!mapping) { result = HRESULT_FROM_WIN32(GetLastError()); return; }
        state = static_cast<SharedSession*>(MapViewOfFile(mapping,
            FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(SharedSession)));
        if (!state) { result = HRESULT_FROM_WIN32(GetLastError()); return; }
        result = S_OK;
    }
    ~Storage() {
        if (state) UnmapViewOfFile(state);
        if (mapping) CloseHandle(mapping);
    }
    Storage(const Storage&) = delete;
    Storage& operator=(const Storage&) = delete;
};
inline Storage& Shared() noexcept { static Storage storage; return storage; }
inline const char* Code(DiagnosticEvent event) noexcept {
    static constexpr const char* codes[] = {
        "lifecycle", "candidate", "commit", "memory", "punctuation", "route",
        "privacy", "error", "init", "menu", "warn", "guard", "learn", "assoc",
        "key", "mode", "shift", "host", "stale", "lic", "self-heal"
    };
    const auto index = static_cast<unsigned>(event);
    return index < _countof(codes) ? codes[index] : nullptr;
}
inline HRESULT Change(unsigned seconds, DWORD pid) noexcept {
    auto& storage = Shared();
    if (!storage.state) return storage.result;
    LONG64 creation = 0;
    if (seconds && pid && !ProcessCreation(pid, creation))
        return HRESULT_FROM_WIN32(ERROR_INVALID_PARAMETER);
    auto* state = storage.state;
    LONG64 version = Read(&state->sequence);
    for (unsigned retry = 0; retry != 16; ++retry) {
        if ((version & 1) == 0 && InterlockedCompareExchange64(
            &state->sequence, version + 1, version) == version) {
            const LONG64 now = static_cast<LONG64>(GetTickCount64());
            InterlockedExchange64(&state->magic, kMagic);
            InterlockedExchange64(&state->started, seconds ? now : 0);
            InterlockedExchange64(&state->deadline, seconds ? now + seconds * 1000LL : 0);
            InterlockedExchange64(&state->targetPid, seconds ? pid : 0);
            InterlockedExchange64(&state->targetCreation, seconds ? creation : 0);
            InterlockedExchange64(&state->sequence, version + 2);
            return S_OK;
        }
        version = Read(&state->sequence);
    }
    // A crashed writer/contended lease fails closed, without blocking input.
    return HRESULT_FROM_WIN32(ERROR_BUSY);
}
} // namespace diagnostic_detail

inline HRESULT StartDiagnostics(unsigned durationSeconds = kMaxDiagnosticSeconds,
                                DWORD targetProcessId = 0) noexcept {
    if (!durationSeconds || durationSeconds > kMaxDiagnosticSeconds) return E_INVALIDARG;
    return diagnostic_detail::Change(durationSeconds, targetProcessId);
}
inline HRESULT StopDiagnostics() noexcept { return diagnostic_detail::Change(0, 0); }
inline DiagnosticStatus GetDiagnosticsStatus() noexcept {
    DiagnosticStatus out;
    auto& storage = diagnostic_detail::Shared();
    if (!storage.state) { out.result = storage.result; return out; }
    auto* state = storage.state;
    for (unsigned retry = 0; retry != 4; ++retry) {
        const LONG64 version = diagnostic_detail::Read(&state->sequence);
        if (version & 1) continue;
        const LONG64 magic = diagnostic_detail::Read(&state->magic);
        const LONG64 started = diagnostic_detail::Read(&state->started);
        const LONG64 deadline = diagnostic_detail::Read(&state->deadline);
        const LONG64 pid = diagnostic_detail::Read(&state->targetPid);
        const LONG64 creation = diagnostic_detail::Read(&state->targetCreation);
        if (version != diagnostic_detail::Read(&state->sequence)) continue;
        const LONG64 now = static_cast<LONG64>(GetTickCount64());
        if (magic != diagnostic_detail::kMagic || started <= 0 || deadline <= started ||
            deadline - started > kMaxDiagnosticSeconds * 1000LL || now < started ||
            now >= deadline || pid < 0 || pid > MAXDWORD) return out;
        out.active = true;
        out.remainingSeconds = static_cast<unsigned>((deadline - now + 999) / 1000);
        out.targetProcessId = static_cast<DWORD>(pid);
        out.appliesToProcess = pid == 0;
        if (pid == GetCurrentProcessId()) {
            LONG64 currentCreation = 0;
            out.appliesToProcess = diagnostic_detail::ProcessCreation(
                GetCurrentProcessId(), currentCreation) && currentCreation == creation;
        }
        return out;
    }
    out.result = HRESULT_FROM_WIN32(ERROR_BUSY);
    return out;
}
inline bool DiagnosticsEnabled() noexcept {
    const auto status = GetDiagnosticsStatus();
    return status.active && status.appliesToProcess;
}
// Legacy suffixes are never formatted. Only fixed known event codes survive.
inline bool DiagnosticEventCode(const char* format, char* out, size_t capacity) noexcept {
    if (!out || capacity < 2) return false;
    out[0] = 0;
    if (!format || format[0] != '[') return false;
    char tag[32] = {}; size_t n = 0;
    for (; n < sizeof(tag) - 1 && format[n + 1] && format[n + 1] != ']'; ++n)
        tag[n] = format[n + 1];
    if (!n || format[n + 1] != ']') return false;
    for (int i = 0; i <= static_cast<int>(DiagnosticEvent::Recovery); ++i) {
        const char* code = diagnostic_detail::Code(static_cast<DiagnosticEvent>(i));
        if (code && _stricmp(tag, code) == 0)
            return SUCCEEDED(StringCchCopyA(out, capacity, code));
    }
    return false;
}
inline void WriteDiagnosticEvent(HINSTANCE instance, DiagnosticEvent event,
                                  unsigned long long durationUs = 0,
                                  HRESULT result = S_OK) noexcept {
    if (!DiagnosticsEnabled()) return;
    const char* code = diagnostic_detail::Code(event);
    if (!code) return;
    wchar_t path[32768] = {};
    if (!diagnostic_detail::ModuleDirectory(instance, path, _countof(path)) ||
        FAILED(StringCchCatW(path, _countof(path), L"tip_debug.log"))) return;
    HANDLE handle = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE && GetLastError() == ERROR_ACCESS_DENIED) {
        // 正式安装目录（如 Program Files）对普通用户只读时，安全回退至 %LOCALAPPDATA%\MMfreeIME\tip_debug.log
        wchar_t localApp[MAX_PATH] = {};
        const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", localApp, _countof(localApp));
        if (n > 0 && n < _countof(localApp) &&
            SUCCEEDED(StringCchCopyW(path, _countof(path), localApp)) &&
            SUCCEEDED(StringCchCatW(path, _countof(path), L"\\MMfreeIME"))) {
            CreateDirectoryW(path, nullptr);
            if (SUCCEEDED(StringCchCatW(path, _countof(path), L"\\tip_debug.log"))) {
                handle = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                    OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
            }
        }
    }
    if (handle == INVALID_HANDLE_VALUE) return;
    BY_HANDLE_FILE_INFORMATION info = {};
    LARGE_INTEGER length = {}, offset = {};
    if (!GetFileInformationByHandle(handle, &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        !GetFileSizeEx(handle, &length)) { CloseHandle(handle); return; }
    if (length.QuadPart > 128 * 1024) {
        SetFilePointerEx(handle, offset, nullptr, FILE_BEGIN); SetEndOfFile(handle);
    } else SetFilePointerEx(handle, offset, nullptr, FILE_END);
    // A write already in flight can finish during Stop, but later calls stop.
    if (!DiagnosticsEnabled()) { CloseHandle(handle); return; }
    SYSTEMTIME time = {}; GetLocalTime(&time);
    char line[192] = {};
    StringCchPrintfA(line, sizeof(line),
        "[%02u:%02u:%02u.%03u pid=%lu] event=%s duration_us=%llu hr=0x%08lX\r\n",
        time.wHour, time.wMinute, time.wSecond, time.wMilliseconds,
        static_cast<unsigned long>(GetCurrentProcessId()), code, durationUs,
        static_cast<unsigned long>(result));
    DWORD written = 0;
    WriteFile(handle, line, static_cast<DWORD>(lstrlenA(line)), &written, nullptr);
    CloseHandle(handle);
}
inline void WriteDiagnosticMetadata(HINSTANCE instance, bool /*legacyForce*/,
                                     const char* format) noexcept {
    char code[32] = {};
    if (!DiagnosticEventCode(format, code, sizeof(code))) return;
    for (int i = 0; i <= static_cast<int>(DiagnosticEvent::Recovery); ++i) {
        const auto event = static_cast<DiagnosticEvent>(i);
        if (std::strcmp(code, diagnostic_detail::Code(event)) == 0) {
            WriteDiagnosticEvent(instance, event); return;
        }
    }
}
} // namespace imeprivacy


#pragma once
// installer-core.h - Nemesis 安装与卸载核心引擎（零第三方工具依赖，纯 Win32/COM/Shell）
// 职责：自解压 MMFREE03 封包、路径校验与磁盘空间检查、AppContainer/Users ACL、
//      32/64 位 COM/TSF 注册、语言列表维护、控制面板 ARP 卸载项、快捷方式、
//      开机静默自启、覆盖升级与跨目录迁移、以及降权（Medium IL）拉起候选窗。

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <userenv.h>
#include <objbase.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
#include "build-version.h"

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "userenv.lib")
#pragma comment(lib, "uuid.lib")

namespace nemesis_setup {

inline constexpr int kPayloadCount = 10;
inline constexpr char kMagic[8] = { 'M','M','F','R','E','E','0','3' };
inline constexpr const wchar_t* kPayloadNames[kPayloadCount] = {
    L"tip_x64.dll",
    L"tip_x86.dll",
    L"MMfreeSetup.exe",
    L"MMfreeWebUI.exe",
    L"cand_web.html",
    L"tip_lex.dat",
    L"tip_lex_ref10k.tsv",
    L"tip_enable.exe",
    L"Uninstall.exe",
    L"setup.ps1"
};
struct Footer {
    char magic[8];
    std::uint64_t lengths[kPayloadCount];
};
static_assert(sizeof(Footer) == 88, "Footer layout must stay 8 + 10*8 bytes");

inline constexpr const wchar_t* kClsidStr = L"{3C914C65-C118-4EF8-B2D6-1A1C62312406}";
inline constexpr const wchar_t* kProfileGuidStr = L"{9F28DB9E-83AB-4B36-86C5-89CC5C01F58E}";
inline constexpr const wchar_t* kTipId = L"0804:{3C914C65-C118-4EF8-B2D6-1A1C62312406}{9F28DB9E-83AB-4B36-86C5-89CC5C01F58E}";
inline constexpr const wchar_t* kUninstallRegPath = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\NemesisIME";
inline constexpr const wchar_t* kRunRegPath = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr const wchar_t* kRunValueName = L"NemesisWebUI";
inline constexpr const wchar_t* kMarkerFile = L".nemesis-installed";
inline constexpr const wchar_t* kWebView2Url = L"https://developer.microsoft.com/microsoft-edge/webview2/";
inline constexpr std::uint64_t kMinRequiredBytes = 50ull * 1024 * 1024; // 50 MB 安全余量

inline std::wstring Utf8ToWide(const char* s) {
    if (!s || !*s) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (n <= 1) return {};
    std::wstring w(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n - 1);
    return w;
}

inline std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

inline std::wstring ToLower(std::wstring s) {
    for (wchar_t& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}

inline std::wstring NormalizeDir(std::wstring path) {
    while (!path.empty() && (path.front() == L' ' || path.front() == L'\t' || path.front() == L'"')) path.erase(path.begin());
    while (!path.empty() && (path.back() == L' ' || path.back() == L'\t' || path.back() == L'"')) path.pop_back();
    for (wchar_t& c : path) if (c == L'/') c = L'\\';
    // 合并连续反斜杠（保留开头 UNC 前缀之外的普通路径）
    std::wstring clean;
    clean.reserve(path.size());
    for (size_t i = 0; i < path.size(); ++i) {
        if (i > 0 && path[i] == L'\\' && path[i - 1] == L'\\') continue;
        clean.push_back(path[i]);
    }
    while (clean.size() > 3 && clean.back() == L'\\') clean.pop_back();
    return clean;
}

inline bool SameDir(const std::wstring& a, const std::wstring& b) {
    return _wcsicmp(NormalizeDir(a).c_str(), NormalizeDir(b).c_str()) == 0;
}

inline std::wstring DefaultProgramFilesDir() {
    wchar_t buf[MAX_PATH] = { 0 };
    DWORD n = GetEnvironmentVariableW(L"ProgramW6432", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        n = GetEnvironmentVariableW(L"ProgramFiles", buf, MAX_PATH);
    }
    if (n > 0 && n < MAX_PATH) {
        return NormalizeDir(std::wstring(buf, n)) + L"\\MnemosyneIME";
    }
    return L"C:\\Program Files\\MnemosyneIME";
}

inline std::wstring GetSystemRootDir() {
    wchar_t buf[MAX_PATH] = { 0 };
    UINT n = GetWindowsDirectoryW(buf, MAX_PATH);
    return (n > 0 && n < MAX_PATH) ? NormalizeDir(std::wstring(buf, n)) : L"C:\\Windows";
}

inline std::wstring GetTempLogPath(const wchar_t* filename) {
    wchar_t temp[MAX_PATH] = { 0 };
    DWORD n = GetTempPathW(MAX_PATH, temp);
    if (n > 0 && n < MAX_PATH) {
        std::wstring d(temp, n);
        if (!d.empty() && d.back() != L'\\') d.push_back(L'\\');
        return d + filename;
    }
    return filename;
}

class LogFile {
public:
    explicit LogFile(const wchar_t* filename) : _path(GetTempLogPath(filename)) {
        _h = CreateFileW(_path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (_h != INVALID_HANDLE_VALUE) {
            const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
            DWORD w = 0;
            WriteFile(_h, bom, 3, &w, nullptr);
        }
    }
    ~LogFile() {
        if (_h != INVALID_HANDLE_VALUE) CloseHandle(_h);
    }
    const std::wstring& Path() const { return _path; }
    void Line(const std::wstring& msg) {
        if (_h == INVALID_HANDLE_VALUE) return;
        SYSTEMTIME st{};
        GetLocalTime(&st);
        wchar_t prefix[32] = { 0 };
        swprintf_s(prefix, L"[%02u:%02u:%02u] ", st.wHour, st.wMinute, st.wSecond);
        std::string u8 = WideToUtf8(std::wstring(prefix) + msg + L"\r\n");
        DWORD w = 0;
        WriteFile(_h, u8.data(), static_cast<DWORD>(u8.size()), &w, nullptr);
    }
private:
    std::wstring _path;
    HANDLE _h = INVALID_HANDLE_VALUE;
};

inline bool ReadRegString(HKEY root, const wchar_t* subKey, const wchar_t* valueName, std::wstring& out) {
    out.clear();
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS) return false;
    DWORD type = 0, bytes = 0;
    LONG lr = RegQueryValueExW(hKey, valueName, nullptr, &type, nullptr, &bytes);
    if (lr == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && bytes >= sizeof(wchar_t)) {
        std::wstring buf(bytes / sizeof(wchar_t), L'\0');
        lr = RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(&buf[0]), &bytes);
        if (lr == ERROR_SUCCESS) {
            while (!buf.empty() && buf.back() == L'\0') buf.pop_back();
            out = std::move(buf);
            RegCloseKey(hKey);
            return true;
        }
    }
    RegCloseKey(hKey);
    return false;
}

inline bool ReadRegDword(HKEY root, const wchar_t* subKey, const wchar_t* valueName, DWORD& out) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS) return false;
    DWORD type = 0, val = 0, bytes = sizeof(val);
    LONG lr = RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(&val), &bytes);
    RegCloseKey(hKey);
    if (lr == ERROR_SUCCESS && type == REG_DWORD) { out = val; return true; }
    return false;
}

inline bool WriteRegString(HKEY root, const wchar_t* subKey, const wchar_t* valueName, const std::wstring& val) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(root, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                        KEY_WRITE | KEY_WOW64_64KEY, nullptr, &hKey, nullptr) != ERROR_SUCCESS) return false;
    LONG lr = RegSetValueExW(hKey, valueName, 0, REG_SZ,
                             reinterpret_cast<const BYTE*>(val.c_str()),
                             static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);
    return lr == ERROR_SUCCESS;
}

inline bool WriteRegDword(HKEY root, const wchar_t* subKey, const wchar_t* valueName, DWORD val) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(root, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                        KEY_WRITE | KEY_WOW64_64KEY, nullptr, &hKey, nullptr) != ERROR_SUCCESS) return false;
    LONG lr = RegSetValueExW(hKey, valueName, 0, REG_DWORD,
                             reinterpret_cast<const BYTE*>(&val), sizeof(val));
    RegCloseKey(hKey);
    return lr == ERROR_SUCCESS;
}

inline std::wstring DetectWebView2Version() {
    const struct { HKEY root; const wchar_t* key; } kLocations[] = {
        { HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}" },
        { HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}" },
        { HKEY_CURRENT_USER,  L"Software\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}" }
    };
    for (const auto& loc : kLocations) {
        std::wstring pv;
        if (ReadRegString(loc.root, loc.key, L"pv", pv) && !pv.empty() && pv != L"0.0.0.0") {
            return pv;
        }
    }
    return {};
}

struct ExistingInstall {
    bool found = false;
    bool isLegacyAppData = false;
    std::wstring oldDir;
    std::wstring defaultTarget;
    std::wstring installedVersion;
    bool savedAutoStart = true;
    bool savedDesktopShortcut = false;
    std::wstring savedDesktopShortcutPath;
};

inline bool IsLegacyAppDataPath(const std::wstring& dir) {
    std::wstring low = ToLower(NormalizeDir(dir));
    return low.find(L"\\appdata\\local\\mmfreeime") != std::wstring::npos;
}

inline ExistingInstall DetectExistingInstall() {
    ExistingInstall info;
    info.defaultTarget = DefaultProgramFilesDir();

    std::wstring loc;
    if (ReadRegString(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"InstallLocation", loc) && !loc.empty()) {
        loc = NormalizeDir(loc);
        info.found = true;
        info.oldDir = loc;
        ReadRegString(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"DisplayVersion", info.installedVersion);
        DWORD autoVal = 1;
        if (ReadRegDword(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"AutoStart", autoVal)) {
            info.savedAutoStart = (autoVal != 0);
        }
        if (ReadRegString(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"DesktopShortcut", info.savedDesktopShortcutPath) &&
            !info.savedDesktopShortcutPath.empty()) {
            info.savedDesktopShortcut = (GetFileAttributesW(info.savedDesktopShortcutPath.c_str()) != INVALID_FILE_ATTRIBUTES);
        }
        info.isLegacyAppData = IsLegacyAppDataPath(loc);
        info.defaultTarget = info.isLegacyAppData ? DefaultProgramFilesDir() : loc;
        return info;
    }

    // 回退检查已注册的 CLSID InprocServer32（识别老版本 2026.12.17.1 / .2 安装）
    std::wstring dllPath;
    std::wstring clsidKey = std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + kClsidStr + L"\\InprocServer32";
    if (ReadRegString(HKEY_LOCAL_MACHINE, clsidKey.c_str(), nullptr, dllPath) && !dllPath.empty()) {
        size_t slash = dllPath.find_last_of(L"\\/");
        if (slash != std::wstring::npos) {
            std::wstring dir = NormalizeDir(dllPath.substr(0, slash));
            if (GetFileAttributesW(dllPath.c_str()) != INVALID_FILE_ATTRIBUTES ||
                GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES) {
                info.found = true;
                info.oldDir = dir;
                info.isLegacyAppData = IsLegacyAppDataPath(dir);
                info.defaultTarget = info.isLegacyAppData ? DefaultProgramFilesDir() : dir;
            }
        }
    }
    return info;
}

inline std::wstring AppendSubdirIfNeeded(const std::wstring& chosen) {
    std::wstring dir = NormalizeDir(chosen);
    if (dir.empty()) return DefaultProgramFilesDir();
    size_t slash = dir.find_last_of(L'\\');
    std::wstring leaf = (slash != std::wstring::npos && slash + 1 < dir.size()) ? ToLower(dir.substr(slash + 1)) : L"";
    if (leaf.find(L"mnemosyne") != std::wstring::npos || leaf.find(L"nemesis") != std::wstring::npos || leaf.find(L"mmfree") != std::wstring::npos) {
        return dir;
    }
    if (!dir.empty() && dir.back() == L'\\') return dir + L"MnemosyneIME";
    return dir + L"\\MnemosyneIME";
}

inline bool QueryDiskFreeBytes(const std::wstring& dir, std::uint64_t& outFreeBytes) {
    outFreeBytes = 0;
    std::wstring n = NormalizeDir(dir);
    if (n.size() < 3 || !iswalpha(n[0]) || n[1] != L':' || n[2] != L'\\') return false;
    std::wstring root = n.substr(0, 3);
    ULARGE_INTEGER avail{}, total{}, freeTotal{};
    if (!GetDiskFreeSpaceExW(root.c_str(), &avail, &total, &freeTotal)) return false;
    outFreeBytes = avail.QuadPart;
    return true;
}

inline std::wstring FormatSpaceText(std::uint64_t bytes) {
    wchar_t buf[64] = { 0 };
    double gb = static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
    if (gb >= 1.0) {
        swprintf_s(buf, L"%.1f GB", gb);
    } else {
        double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
        swprintf_s(buf, L"%.0f MB", mb);
    }
    return buf;
}

inline bool ValidateInstallDir(const std::wstring& rawPath, std::wstring& outReason) {
    outReason.clear();
    std::wstring p = NormalizeDir(rawPath);
    if (p.size() < 4) {
        outReason = L"请输入有效的完整安装目录（例如 D:\\Software\\MnemosyneIME）。";
        return false;
    }
    if (!iswalpha(p[0]) || p[1] != L':' || p[2] != L'\\') {
        outReason = L"安装路径必须包含盘符与子文件夹（例如 C:\\Program Files\\MnemosyneIME）。";
        return false;
    }
    if (p.size() > 200) {
        outReason = L"安装路径过长，请选择 200 个字符以内的目录。";
        return false;
    }
    if (p.find(L"..") != std::wstring::npos) {
        outReason = L"安装路径中不能包含 “..”。";
        return false;
    }
    for (size_t i = 2; i < p.size(); ++i) {
        wchar_t c = p[i];
        if (c == L'<' || c == L'>' || c == L':' || c == L'"' || c == L'|' || c == L'?' || c == L'*') {
            outReason = L"安装路径包含 Windows 不允许的非法字符。";
            return false;
        }
    }
    // 禁止直接装在系统根目录或顶级系统目录，防止卸载误清
    std::wstring low = ToLower(p);
    std::wstring sysRoot = ToLower(GetSystemRootDir());
    if (low == sysRoot || low.rfind(sysRoot + L"\\", 0) == 0) {
        outReason = L"请不要安装到 Windows 系统目录中。";
        return false;
    }
    const wchar_t* kEnvBlocked[] = { L"ProgramW6432", L"ProgramFiles", L"ProgramFiles(x86)", L"SystemDrive" };
    for (const wchar_t* env : kEnvBlocked) {
        wchar_t buf[MAX_PATH] = { 0 };
        DWORD n = GetEnvironmentVariableW(env, buf, MAX_PATH);
        if (n > 0 && n < MAX_PATH && SameDir(p, std::wstring(buf, n))) {
            outReason = L"请选择具体的产品子目录（例如在所选目录下附加 \\MnemosyneIME）。";
            return false;
        }
    }
    if (IsLegacyAppDataPath(p)) {
        outReason = L"请勿将程序安装到用户数据目录，推荐安装到 Program Files 或其他磁盘目录。";
        return false;
    }
    std::uint64_t freeBytes = 0;
    if (!QueryDiskFreeBytes(p, freeBytes)) {
        outReason = L"所选磁盘不可用或无法访问，请重新选择。";
        return false;
    }
    if (freeBytes < kMinRequiredBytes) {
        outReason = L"所选磁盘可用空间不足（至少需要 50 MB）。";
        return false;
    }
    return true;
}

inline bool BrowseFolderModern(HWND owner, const std::wstring& initialDir, std::wstring& outChosen) {
    outChosen.clear();
    IFileOpenDialog* dlg = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg));
    if (FAILED(hr) || !dlg) return false;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR);
    dlg->SetTitle(L"选择 Mnemosyne 输入法安装目录");

    std::wstring start = NormalizeDir(initialDir);
    while (!start.empty() && GetFileAttributesW(start.c_str()) == INVALID_FILE_ATTRIBUTES) {
        size_t slash = start.find_last_of(L'\\');
        if (slash == std::wstring::npos || slash <= 2) break;
        start = start.substr(0, slash);
    }
    if (!start.empty()) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(start.c_str(), nullptr, IID_PPV_ARGS(&item))) && item) {
            dlg->SetFolder(item);
            item->Release();
        }
    }

    bool ok = false;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* result = nullptr;
        if (SUCCEEDED(dlg->GetResult(&result)) && result) {
            PWSTR path = nullptr;
            if (SUCCEEDED(result->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                outChosen = AppendSubdirIfNeeded(path);
                CoTaskMemFree(path);
                ok = true;
            }
            result->Release();
        }
    }
    dlg->Release();
    return ok;
}

// ---------------- 进程与降权（Medium IL）执行 ----------------

inline void StopOwnProcesses(LogFile* log = nullptr) {
    const wchar_t* targets[] = { L"MMfreeWebUI.exe", L"MMfreeSetup.exe" };
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    std::vector<HANDLE> procs;
    if (Process32FirstW(snap, &pe)) {
        do {
            for (const wchar_t* name : targets) {
                if (_wcsicmp(pe.szExeFile, name) == 0) {
                    HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
                    if (h) {
                        TerminateProcess(h, 0);
                        procs.push_back(h);
                        if (log) log->Line(std::wstring(L"已停止旧辅助进程：") + pe.szExeFile + L" (pid=" + std::to_wstring(pe.th32ProcessID) + L")");
                    }
                }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    if (!procs.empty()) {
        WaitForMultipleObjects(static_cast<DWORD>(procs.size()), procs.data(), TRUE, 1500);
        for (HANDLE h : procs) CloseHandle(h);
        Sleep(150);
    }
}

inline bool RunProcessHidden(const std::wstring& exe, const std::wstring& args, const std::wstring& workDir,
                             DWORD* outExitCode = nullptr, DWORD timeoutMs = 60000) {
    std::wstring cmd = L"\"" + exe + L"\"";
    if (!args.empty()) cmd += L" " + args;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE,
                             CREATE_NO_WINDOW, nullptr,
                             workDir.empty() ? nullptr : workDir.c_str(), &si, &pi);
    if (!ok) return false;
    DWORD wait = WaitForSingleObject(pi.hProcess, timeoutMs);
    DWORD ec = 1;
    if (wait == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &ec);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (outExitCode) *outExitCode = ec;
    return wait == WAIT_OBJECT_0;
}

// 复制当前桌面 explorer.exe 的用户令牌，以当前登录普通用户（Medium IL）启动目标进程。
// 解决两个关键问题：
// 1. 安装器本身以管理员提权运行，直接启动候选窗会以高权限/管理员账户身份运行；
// 2. 降权拉起后，新版 MMfreeWebUI.exe 立刻进入当前登录用户桌面，彻底避免装完/升级后打字不出候选框。
inline HANDLE DuplicateShellUserToken() {
    HWND shellWnd = GetShellWindow();
    if (!shellWnd) return nullptr;
    DWORD shellPid = 0;
    GetWindowThreadProcessId(shellWnd, &shellPid);
    if (!shellPid) return nullptr;
    HANDLE shellProc = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, shellPid);
    if (!shellProc) return nullptr;
    HANDLE shellToken = nullptr;
    HANDLE primaryToken = nullptr;
    if (OpenProcessToken(shellProc, TOKEN_DUPLICATE | TOKEN_QUERY, &shellToken) && shellToken) {
        DuplicateTokenEx(shellToken,
                         TOKEN_ASSIGN_PRIMARY | TOKEN_DUPLICATE | TOKEN_QUERY |
                         TOKEN_ADJUST_DEFAULT | TOKEN_ADJUST_SESSIONID,
                         nullptr, SecurityImpersonation, TokenPrimary, &primaryToken);
        CloseHandle(shellToken);
    }
    CloseHandle(shellProc);
    return primaryToken;
}

inline bool LaunchUnelevated(const std::wstring& exe, const std::wstring& args, const std::wstring& workDir,
                             bool hideWindow = false, bool waitForExit = false, DWORD* outExitCode = nullptr,
                             DWORD timeoutMs = 30000) {
    std::wstring cmd = L"\"" + exe + L"\"";
    if (!args.empty()) cmd += L" " + args;

    HANDLE userToken = DuplicateShellUserToken();
    if (userToken) {
        LPVOID envBlock = nullptr;
        DWORD flags = hideWindow ? CREATE_NO_WINDOW : 0;
        if (CreateEnvironmentBlock(&envBlock, userToken, FALSE) && envBlock) {
            flags |= CREATE_UNICODE_ENVIRONMENT;
        }
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.lpDesktop = const_cast<LPWSTR>(L"winsta0\\default");
        if (hideWindow) {
            si.dwFlags = STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;
        }
        PROCESS_INFORMATION pi{};
        BOOL ok = CreateProcessWithTokenW(userToken, 0, exe.c_str(), &cmd[0], flags, envBlock,
                                          workDir.empty() ? nullptr : workDir.c_str(), &si, &pi);
        if (envBlock) DestroyEnvironmentBlock(envBlock);
        CloseHandle(userToken);
        if (ok) {
            if (waitForExit) {
                DWORD wait = WaitForSingleObject(pi.hProcess, timeoutMs);
                DWORD ec = 1;
                if (wait == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &ec);
                if (outExitCode) *outExitCode = ec;
            }
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return true;
        }
    }

    // 兜底：当桌面 shell 尚未就绪或无交互桌面时退回普通隐藏启动
    if (waitForExit) {
        return RunProcessHidden(exe, args, workDir, outExitCode, timeoutMs);
    }
    HINSTANCE res = ShellExecuteW(nullptr, L"open", exe.c_str(),
                                  args.empty() ? nullptr : args.c_str(),
                                  workDir.empty() ? nullptr : workDir.c_str(),
                                  hideWindow ? SW_HIDE : SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(res) > 32;
}

inline void OpenUrlUnelevated(const std::wstring& url) {
    std::wstring explorer = GetSystemRootDir() + L"\\explorer.exe";
    if (!LaunchUnelevated(explorer, L"\"" + url + L"\"", L"", false, false)) {
        ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

inline std::wstring ResolveLoggedInDesktopDir() {
    HANDLE token = DuplicateShellUserToken();
    PWSTR p = nullptr;
    HRESULT hr = SHGetKnownFolderPath(FOLDERID_Desktop, 0, token, &p);
    if (token) CloseHandle(token);
    if (SUCCEEDED(hr) && p) {
        std::wstring dir(p);
        CoTaskMemFree(p);
        return NormalizeDir(dir);
    }
    wchar_t fallback[MAX_PATH] = { 0 };
    if (SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, fallback) == S_OK) {
        return NormalizeDir(fallback);
    }
    return {};
}

inline std::wstring ResolveLoggedInLocalAppDataDir() {
    HANDLE token = DuplicateShellUserToken();
    PWSTR p = nullptr;
    HRESULT hr = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, token, &p);
    if (token) CloseHandle(token);
    if (SUCCEEDED(hr) && p) {
        std::wstring dir(p);
        CoTaskMemFree(p);
        return NormalizeDir(dir) + L"\\MMfreeIME";
    }
    wchar_t fallback[MAX_PATH] = { 0 };
    if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, fallback) == S_OK) {
        return NormalizeDir(fallback) + L"\\MMfreeIME";
    }
    return {};
}

inline std::wstring ResolveStartMenuFolder() {
    PWSTR p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_CommonPrograms, 0, nullptr, &p)) && p) {
        std::wstring dir = NormalizeDir(p) + L"\\Mnemosyne 输入法";
        CoTaskMemFree(p);
        return dir;
    }
    return {};
}

// ---------------- 文件操作、权限、注册与快捷方式 ----------------

inline bool ReadExact(HANDLE file, void* data, DWORD bytes) {
    DWORD done = 0;
    return ReadFile(file, data, bytes, &done, nullptr) && done == bytes;
}

inline bool WriteExact(HANDLE file, const void* data, DWORD bytes) {
    DWORD done = 0;
    return WriteFile(file, data, bytes, &done, nullptr) && done == bytes;
}

inline bool ReadEmbeddedFooter(HANDLE source, Footer& footer, std::uint64_t& outPayloadOffset, std::uint64_t& outTotalBytes) {
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(source, &size) || size.QuadPart < static_cast<LONGLONG>(sizeof(Footer))) return false;
    LARGE_INTEGER pos{};
    pos.QuadPart = -static_cast<LONGLONG>(sizeof(Footer));
    if (!SetFilePointerEx(source, pos, nullptr, FILE_END) || !ReadExact(source, &footer, sizeof(footer))) return false;
    for (int i = 0; i < 8; ++i) if (footer.magic[i] != kMagic[i]) return false;
    std::uint64_t total = 0;
    for (auto len : footer.lengths) {
        if (len > 128ull * 1024 * 1024 || total > UINT64_MAX - len) return false;
        total += len;
    }
    if (total > static_cast<std::uint64_t>(size.QuadPart - sizeof(Footer))) return false;
    outPayloadOffset = static_cast<std::uint64_t>(size.QuadPart) - sizeof(Footer) - total;
    outTotalBytes = total;
    return true;
}

inline bool ExtractPayloadFile(HANDLE source, const std::wstring& dstPath, std::uint64_t bytes, bool& outReplacedLocked) {
    outReplacedLocked = false;
    // 先写临时文件，再原子替换；若目标 DLL 正在被已打开的应用占用，则改名换位并登记重启后清理
    std::wstring tmpPath = dstPath + L".new_" + std::to_wstring(GetTickCount64());
    HANDLE target = CreateFileW(tmpPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (target == INVALID_HANDLE_VALUE) return false;
    char buffer[65536];
    bool ok = true;
    std::uint64_t left = bytes;
    while (left > 0) {
        DWORD count = static_cast<DWORD>(left < sizeof(buffer) ? left : sizeof(buffer));
        if (!ReadExact(source, buffer, count) || !WriteExact(target, buffer, count)) { ok = false; break; }
        left -= count;
    }
    CloseHandle(target);
    if (!ok) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    if (MoveFileExW(tmpPath.c_str(), dstPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        return true;
    }
    // 目标被其他进程占用：将旧文件改名为 .old_<tick> 并标记重启后删除，再把新文件放入原位
    std::wstring oldPath = dstPath + L".old_" + std::to_wstring(GetTickCount64());
    if (MoveFileExW(dstPath.c_str(), oldPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExW(oldPath.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        if (MoveFileExW(tmpPath.c_str(), dstPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            outReplacedLocked = true;
            return true;
        }
    }
    DeleteFileW(tmpPath.c_str());
    return false;
}

inline bool WriteInstalledMarker(const std::wstring& dir) {
    std::wstring marker = NormalizeDir(dir) + L"\\" + kMarkerFile;
    HANDLE h = CreateFileW(marker.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::string body = std::string("Mnemosyne ") + MNEMOSYNE_FILE_VERSION_STRING + " (" + MNEMOSYNE_BUILD_ID + ")\r\n";
    DWORD w = 0;
    WriteFile(h, body.data(), static_cast<DWORD>(body.size()), &w, nullptr);
    CloseHandle(h);
    return true;
}

inline bool GrantDirectoryAcl(const std::wstring& dir, LogFile* log = nullptr) {
    std::wstring icacls = GetSystemRootDir() + L"\\System32\\icacls.exe";
    std::wstring args = L"\"" + NormalizeDir(dir) + L"\" /grant *S-1-15-2-1:(OI)(CI)RX /grant *S-1-15-2-2:(OI)(CI)RX /grant *S-1-5-32-545:(OI)(CI)RX /T /C /Q";
    DWORD ec = 1;
    bool ok = RunProcessHidden(icacls, args, dir, &ec, 30000) && ec == 0;
    if (log) log->Line(L"icacls AppContainer/Users RX: exit=" + std::to_wstring(ec));
    return ok;
}

inline bool RegisterDualArch(const std::wstring& dir, bool unregister, LogFile* log = nullptr) {
    std::wstring winDir = GetSystemRootDir();
    std::wstring reg32 = winDir + L"\\SysWOW64\\regsvr32.exe";
    std::wstring reg64 = winDir + L"\\System32\\regsvr32.exe";
    std::wstring dll86 = NormalizeDir(dir) + L"\\tip_x86.dll";
    std::wstring dll64 = NormalizeDir(dir) + L"\\tip_x64.dll";
    std::wstring prefix = unregister ? L"/u /s \"" : L"/s \"";

    bool allOk = true;
    if (GetFileAttributesW(reg32.c_str()) != INVALID_FILE_ATTRIBUTES &&
        GetFileAttributesW(dll86.c_str()) != INVALID_FILE_ATTRIBUTES) {
        DWORD ec86 = 1;
        bool ok86 = RunProcessHidden(reg32, prefix + dll86 + L"\"", dir, &ec86, 30000) && ec86 == 0;
        if (log) log->Line(std::wstring(L"regsvr32(x86) ") + (unregister ? L"/u " : L"") + L"exit=" + std::to_wstring(ec86));
        if (!ok86) allOk = false;
    }
    if (GetFileAttributesW(dll64.c_str()) != INVALID_FILE_ATTRIBUTES) {
        DWORD ec64 = 1;
        bool ok64 = RunProcessHidden(reg64, prefix + dll64 + L"\"", dir, &ec64, 30000) && ec64 == 0;
        if (log) log->Line(std::wstring(L"regsvr32(x64) ") + (unregister ? L"/u " : L"") + L"exit=" + std::to_wstring(ec64));
        if (!ok64) allOk = false;
    } else if (!unregister) {
        allOk = false;
    }
    return allOk;
}

inline void RunTipEnable(const std::wstring& dir, bool enable, LogFile* log = nullptr) {
    std::wstring exe = NormalizeDir(dir) + L"\\tip_enable.exe";
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    std::wstring arg = enable ? L"enable" : L"disable";
    DWORD ec1 = 1;
    RunProcessHidden(exe, arg, dir, &ec1, 15000);
    // 同时以登录用户令牌运行一次，确保标准用户 UAC 提权场景下当前登录用户的 HKCU 档案也同步启用/停用
    DWORD ec2 = 1;
    LaunchUnelevated(exe, arg, dir, true, true, &ec2, 15000);
    if (log) log->Line(L"tip_enable " + arg + L": elevated=" + std::to_wstring(ec1) + L", user=" + std::to_wstring(ec2));
}

inline void UpdateUserLanguageList(bool add, LogFile* log = nullptr) {
    // 1) 调用系统 input.dll 原生 API InstallLayoutOrTip（瞬时生效、无控制台）
    HMODULE hInput = LoadLibraryW(L"input.dll");
    if (hInput) {
        using InstallLayoutOrTipFn = BOOL(WINAPI*)(LPCWSTR, DWORD);
        auto fn = reinterpret_cast<InstallLayoutOrTipFn>(GetProcAddress(hInput, "InstallLayoutOrTip"));
        if (fn) {
            constexpr DWORD kIlotUninstall = 0x00000001;
            BOOL ok = fn(kTipId, add ? 0 : kIlotUninstall);
            if (log) log->Line(std::wstring(L"InstallLayoutOrTip(") + (add ? L"add" : L"remove") + L")=" + (ok ? L"1" : L"0"));
        }
        FreeLibrary(hInput);
    }

    // 2) 以当前登录用户权限隐藏执行 Set-WinUserLanguageList，确保「设置→语言」列表与 Win+空格 完全同步
    std::wstring ps = GetSystemRootDir() + L"\\System32\\WindowsPowerShell\\v1.0\\powershell.exe";
    std::wstring script;
    if (add) {
        script =
            L"$tip='" + std::wstring(kTipId) + L"';"
            L"$list=Get-WinUserLanguageList;"
            L"$zh=$list|Where-Object{$_.LanguageTag -like 'zh-Hans*' -or $_.LanguageTag -eq 'zh-CN'}|Select-Object -First 1;"
            L"if(-not $zh){$zh=(New-WinUserLanguageList -Language 'zh-Hans-CN'|Select-Object -First 1);if($zh){$list.Add($zh)}};"
            L"if($zh -and -not $zh.InputMethodTips.Contains($tip)){$zh.InputMethodTips.Add($tip);Set-WinUserLanguageList -LanguageList $list -Force|Out-Null}";
    } else {
        script =
            L"$tip='" + std::wstring(kTipId) + L"';"
            L"$list=Get-WinUserLanguageList;$chg=$false;"
            L"foreach($l in $list){if($l.InputMethodTips.Contains($tip)){[void]$l.InputMethodTips.Remove($tip);$chg=$true}};"
            L"if($chg){Set-WinUserLanguageList -LanguageList $list -Force|Out-Null}";
    }
    DWORD ec = 1;
    LaunchUnelevated(ps, L"-NoProfile -NonInteractive -WindowStyle Hidden -ExecutionPolicy Bypass -Command \"" + script + L"\"",
                     L"", true, true, &ec, 20000);
    if (log) log->Line(std::wstring(L"UserLanguageList(") + (add ? L"add" : L"remove") + L") exit=" + std::to_wstring(ec));
}

inline bool CreateShortcutW(const std::wstring& lnkPath, const std::wstring& targetPath,
                            const std::wstring& args, const std::wstring& workDir,
                            const std::wstring& iconPath, int iconIndex, const std::wstring& desc) {
    IShellLinkW* link = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link));
    if (FAILED(hr) || !link) return false;
    link->SetPath(targetPath.c_str());
    if (!args.empty()) link->SetArguments(args.c_str());
    if (!workDir.empty()) link->SetWorkingDirectory(workDir.c_str());
    if (!iconPath.empty()) link->SetIconLocation(iconPath.c_str(), iconIndex);
    if (!desc.empty()) link->SetDescription(desc.c_str());

    IPersistFile* pf = nullptr;
    hr = link->QueryInterface(IID_PPV_ARGS(&pf));
    bool ok = false;
    if (SUCCEEDED(hr) && pf) {
        ok = SUCCEEDED(pf->Save(lnkPath.c_str(), TRUE));
        pf->Release();
    }
    link->Release();
    return ok;
}

inline void SetAutoStart(const std::wstring& installDir, bool enabled, LogFile* log = nullptr) {
    // 写入 HKLM Run 确保多用户及 UAC 提权场景下，所有用户登录桌面时均以自身普通权限静默就绪候选窗与剪贴板服务
    if (enabled) {
        std::wstring cmd = L"\"" + NormalizeDir(installDir) + L"\\MMfreeWebUI.exe\"";
        WriteRegString(HKEY_LOCAL_MACHINE, kRunRegPath, kRunValueName, cmd);
        if (log) log->Line(L"已配置开机静默启动候选窗：" + cmd);
    } else {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kRunRegPath, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &hKey) == ERROR_SUCCESS) {
            RegDeleteValueW(hKey, kRunValueName);
            RegCloseKey(hKey);
        }
        if (log) log->Line(L"未启用或已移除开机静默启动项");
    }
    // 清理可能存在的 HKCU 重复项
    HKEY hUser = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegPath, 0, KEY_SET_VALUE, &hUser) == ERROR_SUCCESS) {
        RegDeleteValueW(hUser, kRunValueName);
        RegCloseKey(hUser);
    }
}

inline void WriteUninstallRegistry(const std::wstring& installDir, DWORD estimatedKB,
                                   bool autoStart, const std::wstring& desktopShortcutPath) {
    std::wstring dir = NormalizeDir(installDir);
    WriteRegString(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"DisplayName", L"Mnemosyne 输入法");
    WriteRegString(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"DisplayVersion", Utf8ToWide(MNEMOSYNE_FILE_VERSION_STRING));
    WriteRegString(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"Publisher", L"Mnemosyne");
    WriteRegString(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"DisplayIcon", dir + L"\\MMfreeSetup.exe,0");
    WriteRegString(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"InstallLocation", dir);
    WriteRegString(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"UninstallString", L"\"" + dir + L"\\Uninstall.exe\"");
    WriteRegString(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"QuietUninstallString", L"\"" + dir + L"\\Uninstall.exe\" /silent");
    WriteRegDword(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"EstimatedSize", estimatedKB);
    WriteRegDword(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"NoModify", 1);
    WriteRegDword(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"NoRepair", 1);
    WriteRegDword(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"AutoStart", autoStart ? 1 : 0);
    WriteRegString(HKEY_LOCAL_MACHINE, kUninstallRegPath, L"DesktopShortcut", desktopShortcutPath);
}

inline void DeleteUninstallRegistry() {
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, kUninstallRegPath);
}

inline void CleanupStaleOldFiles(const std::wstring& dir) {
    WIN32_FIND_DATAW fd{};
    std::wstring pat = NormalizeDir(dir) + L"\\*.old_*";
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            DeleteFileW((NormalizeDir(dir) + L"\\" + fd.cFileName).c_str());
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

// 仅清理属于 Nemesis 本身的程序文件，绝不误删用户额外放入的文件或个人数据。
inline void CleanupProgramFiles(const std::wstring& dir, bool removeEmptyDir, bool& outAnyScheduledReboot, LogFile* log = nullptr) {
    std::wstring norm = NormalizeDir(dir);
    if (norm.empty() || GetFileAttributesW(norm.c_str()) == INVALID_FILE_ATTRIBUTES) return;

    std::vector<std::wstring> known(std::begin(kPayloadNames), std::end(kPayloadNames));
    known.push_back(kMarkerFile);

    CleanupStaleOldFiles(norm);
    for (const auto& name : known) {
        std::wstring p = norm + L"\\" + name;
        if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (!DeleteFileW(p.c_str())) {
            MoveFileExW(p.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
            outAnyScheduledReboot = true;
            if (log) log->Line(L"文件被运行中应用占用，已登记重启后自动清理：" + p);
        } else if (log) {
            log->Line(L"已清理程序文件：" + p);
        }
    }
    if (removeEmptyDir && !IsLegacyAppDataPath(norm)) {
        if (!RemoveDirectoryW(norm.c_str()) && outAnyScheduledReboot) {
            MoveFileExW(norm.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        }
    }
}

inline void RemoveShortcuts(const std::wstring& savedDesktopLnk) {
    std::wstring startDir = ResolveStartMenuFolder();
    if (!startDir.empty()) {
        DeleteFileW((startDir + L"\\Mnemosyne 设置中心.lnk").c_str());
        DeleteFileW((startDir + L"\\卸载 Mnemosyne 输入法.lnk").c_str());
        DeleteFileW((startDir + L"\\Nemesis 设置中心.lnk").c_str());
        DeleteFileW((startDir + L"\\卸载 Nemesis 输入法.lnk").c_str());
        RemoveDirectoryW(startDir.c_str());
    }
    // 兼容清理旧版 Nemesis 开始菜单目录
    PWSTR p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_CommonPrograms, 0, nullptr, &p)) && p) {
        std::wstring oldDir = NormalizeDir(p) + L"\\Nemesis 输入法";
        CoTaskMemFree(p);
        DeleteFileW((oldDir + L"\\Nemesis 设置中心.lnk").c_str());
        DeleteFileW((oldDir + L"\\卸载 Nemesis 输入法.lnk").c_str());
        RemoveDirectoryW(oldDir.c_str());
    }
    if (!savedDesktopLnk.empty()) {
        DeleteFileW(savedDesktopLnk.c_str());
    }
    std::wstring curDesk = ResolveLoggedInDesktopDir();
    if (!curDesk.empty()) {
        DeleteFileW((curDesk + L"\\Mnemosyne 设置中心.lnk").c_str());
        DeleteFileW((curDesk + L"\\Nemesis 设置中心.lnk").c_str());
    }
}

inline void PurgeUserDataDirectory(const std::wstring& dataDir, LogFile* log = nullptr) {
    if (dataDir.empty()) return;
    std::error_code ec;
    std::filesystem::remove_all(std::filesystem::path(dataDir), ec);
    if (log) log->Line(L"已清除用户数据目录：" + dataDir + (ec ? L"（部分文件占用）" : L"（完成）"));
}

} // namespace nemesis_setup

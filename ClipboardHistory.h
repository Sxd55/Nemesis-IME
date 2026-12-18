// ClipboardHistory.h - 剪贴板历史（候选宿主进程记录，TIP 在 Ctrl+Shift+V 时读取）
// 隐私约束：
//   · 只记录纯文本（CF_UNICODETEXT），不记录图片/文件；
//   · 遵守 Windows“不记录”标记：ExcludeClipboardContentFromMonitorProcessing、
//     Clipboard Viewer Ignore 存在，或 CanIncludeInClipboardHistory 为 0 时一律跳过
//     （密码管理器、远程桌面等会设置这些格式）；
//   · 历史以 DPAPI（当前用户范围）加密保存在 %LOCALAPPDATA%\MMfreeIME\tip_clipboard.dat，
//     其他用户/其他机器无法解密；最多 20 条，单条最多 8192 个字符。
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincrypt.h>
#include <shlobj.h>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#pragma comment(lib, "crypt32.lib")

namespace clipboard {

constexpr size_t kMaxEntries = 20;
constexpr size_t kMaxChars = 8192;
constexpr size_t kPreviewChars = 20;

struct Entry {
    std::wstring text;
    long long time = 0; // Unix 秒
};

// 跨进程互斥：宿主写、TIP 读改（删除条目）时串行化
class FileLock {
public:
    FileLock() {
        mutex_ = CreateMutexW(nullptr, FALSE, L"Local\\MMfreeIME_ClipboardHistory");
        if (mutex_) {
            const DWORD wait = WaitForSingleObject(mutex_, 2000);
            owned_ = wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED;
        }
    }
    ~FileLock() {
        if (mutex_) { if (owned_) ReleaseMutex(mutex_); CloseHandle(mutex_); }
    }
    bool Owned() const { return owned_; }
    FileLock(const FileLock&) = delete;
    FileLock& operator=(const FileLock&) = delete;
private:
    HANDLE mutex_ = nullptr;
    bool owned_ = false;
};

inline std::wstring DefaultPath() {
    wchar_t localApp[MAX_PATH] = {};
    if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localApp) != S_OK) return {};
    return std::wstring(localApp) + L"\\MMfreeIME\\tip_clipboard.dat";
}

// 隐私判定（纯函数，便于测试）
inline bool PrivacyAllows(bool hasExclude, bool hasViewerIgnore, bool hasCanInclude, DWORD canIncludeValue) {
    if (hasExclude || hasViewerIgnore) return false;
    if (hasCanInclude && canIncludeValue == 0) return false;
    return true;
}

// 规范化：去掉首尾空白；全空白、超长或含 NUL 的文本不记录
inline bool Normalize(std::wstring& text) {
    const size_t nul = text.find(L'\0');
    if (nul != std::wstring::npos) text.resize(nul);
    const wchar_t* space = L" \t\r\n\u3000";
    const size_t first = text.find_first_not_of(space);
    if (first == std::wstring::npos) return false;
    const size_t last = text.find_last_not_of(space);
    text = text.substr(first, last - first + 1);
    return !text.empty() && text.size() <= kMaxChars;
}

// 加入历史：相同文本移到最前，超出上限丢弃最旧
inline void Push(std::vector<Entry>& entries, const std::wstring& text, long long now) {
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        if (it->text == text) { entries.erase(it); break; }
    }
    entries.insert(entries.begin(), Entry{text, now});
    if (entries.size() > kMaxEntries) entries.resize(kMaxEntries);
}

// 候选窗单行预览：换行/制表折叠为空格，最多 kPreviewChars 个字符，超出加省略号
inline std::wstring Preview(const std::wstring& text) {
    std::wstring line;
    bool lastSpace = false;
    for (wchar_t c : text) {
        const bool space = c == L'\r' || c == L'\n' || c == L'\t' || c == L' ';
        if (space) { if (!lastSpace && !line.empty()) line += L' '; lastSpace = true; }
        else { line += c; lastSpace = false; }
        if (line.size() > kPreviewChars) break;
    }
    while (!line.empty() && line.back() == L' ') line.pop_back();
    if (line.size() > kPreviewChars) { line.resize(kPreviewChars); line += L"…"; }
    return line;
}

namespace detail {
constexpr char kMagic[8] = {'M', 'N', 'C', 'L', 'I', 'P', '0', '1'};
inline DATA_BLOB Entropy() {
    static const char kEntropy[] = "Mnemosyne.ClipboardHistory.v1";
    DATA_BLOB blob;
    blob.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(kEntropy));
    blob.cbData = (DWORD)(sizeof(kEntropy) - 1);
    return blob;
}
inline void PutU32(std::string& out, uint32_t v) { out.append(reinterpret_cast<const char*>(&v), 4); }
inline void PutI64(std::string& out, long long v) { out.append(reinterpret_cast<const char*>(&v), 8); }
}

inline bool Serialize(const std::vector<Entry>& entries, std::string& plain) {
    plain.assign(detail::kMagic, sizeof(detail::kMagic));
    const size_t count = entries.size() < kMaxEntries ? entries.size() : kMaxEntries;
    detail::PutU32(plain, (uint32_t)count);
    for (size_t i = 0; i < count; ++i) {
        const auto& e = entries[i];
        if (e.text.empty() || e.text.size() > kMaxChars) return false;
        detail::PutU32(plain, (uint32_t)e.text.size());
        plain.append(reinterpret_cast<const char*>(e.text.data()), e.text.size() * sizeof(wchar_t));
        detail::PutI64(plain, e.time);
    }
    return true;
}

inline bool Deserialize(const std::string& plain, std::vector<Entry>& entries) {
    entries.clear();
    size_t at = sizeof(detail::kMagic);
    if (plain.size() < at + 4 || memcmp(plain.data(), detail::kMagic, sizeof(detail::kMagic)) != 0) return false;
    uint32_t count = 0; memcpy(&count, plain.data() + at, 4); at += 4;
    if (count > kMaxEntries) return false;
    for (uint32_t i = 0; i < count; ++i) {
        if (plain.size() < at + 4) return false;
        uint32_t length = 0; memcpy(&length, plain.data() + at, 4); at += 4;
        if (length == 0 || length > kMaxChars) return false;
        const size_t bytes = (size_t)length * sizeof(wchar_t);
        if (plain.size() < at + bytes + 8) return false;
        Entry e;
        e.text.resize(length);
        memcpy(&e.text[0], plain.data() + at, bytes); at += bytes;
        memcpy(&e.time, plain.data() + at, 8); at += 8;
        entries.push_back(std::move(e));
    }
    return at == plain.size();
}

// 读取：文件不存在视为空历史；解密/格式失败返回 false 且 entries 为空
inline bool Load(const std::wstring& path, std::vector<Entry>& entries) {
    entries.clear();
    if (path.empty()) return false;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND;
    LARGE_INTEGER size{};
    std::string cipher;
    bool ok = GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart < 4 * 1024 * 1024;
    if (ok) {
        cipher.resize((size_t)size.QuadPart);
        DWORD read = 0;
        ok = ReadFile(file, &cipher[0], (DWORD)cipher.size(), &read, nullptr) && read == cipher.size();
    }
    CloseHandle(file);
    if (!ok) return false;
    DATA_BLOB in{(DWORD)cipher.size(), reinterpret_cast<BYTE*>(&cipher[0])}, out{};
    DATA_BLOB entropy = detail::Entropy();
    if (!CryptUnprotectData(&in, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
    std::string plain(reinterpret_cast<const char*>(out.pbData), out.cbData);
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    const bool parsed = Deserialize(plain, entries);
    SecureZeroMemory(&plain[0], plain.size());
    if (!parsed) entries.clear();
    return parsed;
}

// 保存：DPAPI 加密后写临时文件再原子替换；空历史直接删除文件
inline bool Save(const std::wstring& path, const std::vector<Entry>& entries) {
    if (path.empty()) return false;
    if (entries.empty()) return DeleteFileW(path.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
    std::string plain;
    if (!Serialize(entries, plain)) return false;
    DATA_BLOB in{(DWORD)plain.size(), reinterpret_cast<BYTE*>(&plain[0])}, out{};
    DATA_BLOB entropy = detail::Entropy();
    const BOOL encrypted = CryptProtectData(&in, L"Mnemosyne clipboard history", &entropy, nullptr, nullptr,
                                            CRYPTPROTECT_UI_FORBIDDEN, &out);
    SecureZeroMemory(&plain[0], plain.size());
    if (!encrypted) return false;
    const std::wstring temp = path + L".tmp";
    bool ok = false;
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        ok = WriteFile(file, out.pbData, out.cbData, &written, nullptr) && written == out.cbData && FlushFileBuffers(file);
        CloseHandle(file);
    }
    LocalFree(out.pbData);
    if (ok) ok = MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    if (!ok) DeleteFileW(temp.c_str());
    return ok;
}

// 在已打开剪贴板的前提下读取可记录的文本（宿主 WM_CLIPBOARDUPDATE 使用）
inline bool ReadOpenClipboardText(std::wstring& text) {
    text.clear();
    static const UINT exclude = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
    static const UINT ignore = RegisterClipboardFormatW(L"Clipboard Viewer Ignore");
    static const UINT canInclude = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
    DWORD canIncludeValue = 1;
    const bool hasCanInclude = canInclude && IsClipboardFormatAvailable(canInclude);
    if (hasCanInclude) {
        HANDLE data = GetClipboardData(canInclude);
        if (data && GlobalSize(data) >= sizeof(DWORD)) {
            if (const void* p = GlobalLock(data)) { memcpy(&canIncludeValue, p, sizeof(DWORD)); GlobalUnlock(data); }
        } else {
            canIncludeValue = 0; // 无法确认时按“不记录”处理
        }
    }
    if (!PrivacyAllows(exclude && IsClipboardFormatAvailable(exclude), ignore && IsClipboardFormatAvailable(ignore),
                       hasCanInclude, canIncludeValue)) return false;
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return false;
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    if (!data) return false;
    const SIZE_T bytes = GlobalSize(data);
    const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(data));
    if (!p) return false;
    const size_t limit = bytes / sizeof(wchar_t);
    size_t length = 0;
    while (length < limit && p[length]) ++length;
    if (length <= kMaxChars + 64) text.assign(p, length);
    GlobalUnlock(data);
    return Normalize(text);
}

// 宿主：剪贴板变化时记录一条（打开剪贴板最多重试 5 次）
inline bool CaptureFromClipboard(HWND owner, const std::wstring& path) {
    std::wstring text;
    bool opened = false;
    for (int i = 0; i < 5 && !opened; ++i) {
        opened = OpenClipboard(owner) != FALSE;
        if (!opened) Sleep(20);
    }
    if (!opened) return false;
    const bool readable = ReadOpenClipboardText(text);
    CloseClipboard();
    if (!readable) return false;
    FileLock lock;
    if (!lock.Owned()) return false;
    std::vector<Entry> entries;
    Load(path, entries); // 损坏/无法解密时从空历史重新开始
    Push(entries, text, (long long)time(nullptr));
    const bool saved = Save(path, entries);
    SecureZeroMemory(&text[0], text.size() * sizeof(wchar_t));
    return saved;
}

} // namespace clipboard

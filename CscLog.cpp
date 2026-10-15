// CscLog.cpp - 上屏文本日志 + 学习闸门实现（Win32 only，零 CRT stdio）
#include "CscLog.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <strsafe.h>

#include <string>
#include <vector>

namespace csc {

static std::wstring DirFile(const std::wstring& dir, const wchar_t* name)
{
    std::wstring p = dir;
    if (!p.empty() && p[p.size() - 1] != L'\\' && p[p.size() - 1] != L'/') p += L"\\";
    p += name;
    return p;
}

static std::string Utf8Of(const std::wstring& text)
{
    if (text.empty()) return std::string();
    int need = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    if (need <= 0) return std::string();
    std::string s((size_t)need, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), &s[0], need, nullptr, nullptr);
    return s;
}

static bool AppendFile(const std::wstring& path, const std::string& body)
{
    HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = true;
    if (!body.empty()) ok = WriteFile(h, body.data(), (DWORD)body.size(), &written, nullptr) != 0;
    WriteFile(h, "\r\n", 2, &written, nullptr);
    CloseHandle(h);
    return ok;
}

static bool ReadFileAll(const std::wstring& path, std::string* out)
{
    out->clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(h, buf, sizeof(buf), &got, nullptr) && got > 0) {
        out->append(buf, got);
        if (out->size() > 65536) break;          // 防御：回执/黑名单都在小文件量级
    }
    CloseHandle(h);
    return true;
}

bool CommitSeq(const std::wstring& dllDir, const std::wstring& text,
               std::string* seqOut, std::string* ticksOut)
{
    try {
        if (text.empty() || dllDir.empty()) return false;

        static volatile LONG s_seq = 0;
        LONG seq = InterlockedIncrement(&s_seq);
        unsigned long long ticks = (unsigned long long)GetTickCount64();

        char head[96] = { 0 };
        StringCchPrintfA(head, sizeof(head), "%lu-%ld\t%llu\t",
                         (unsigned long)GetCurrentProcessId(), seq, ticks);
        if (seqOut) {
            char s[64] = { 0 };
            StringCchPrintfA(s, sizeof(s), "%lu-%ld", (unsigned long)GetCurrentProcessId(), seq);
            *seqOut = s;
        }
        if (ticksOut) {
            char t[32] = { 0 };
            StringCchPrintfA(t, sizeof(t), "%llu", ticks);
            *ticksOut = t;
        }

        std::string line = head;
        line += Utf8Of(text);
        return AppendFile(DirFile(dllDir, L"tip_csc.log"), line);
    } catch (...) {
        return false;
    }
}

void Commit(const std::wstring& dllDir, const std::wstring& text)
{
    CommitSeq(dllDir, text, nullptr, nullptr);
}

bool AssistantAlive(const std::wstring& dllDir, int maxAgeMs)
{
    try {
        if (dllDir.empty()) return false;
        WIN32_FILE_ATTRIBUTE_DATA fad;
        ZeroMemory(&fad, sizeof(fad));
        std::wstring p = DirFile(dllDir, L"tip_csc_beat.txt");
        if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &fad)) return false;
        ULARGE_INTEGER t, now;
        t.LowPart = fad.ftLastWriteTime.dwLowDateTime;
        t.HighPart = fad.ftLastWriteTime.dwHighDateTime;
        FILETIME ft;
        GetSystemTimeAsFileTime(&ft);
        now.LowPart = ft.dwLowDateTime;
        now.HighPart = ft.dwHighDateTime;
        if (now.QuadPart < t.QuadPart) return true;               // 时钟回拨，按活着算
        unsigned long long ageMs = (now.QuadPart - t.QuadPart) / 10000ULL;   // 100ns -> ms
        return ageMs <= (unsigned long long)maxAgeMs;
    } catch (...) {
        return false;
    }
}

int WaitVerdict(const std::wstring& dllDir, const std::string& seq,
                const std::string& ticks, int timeoutMs)
{
    try {
        if (dllDir.empty() || seq.empty()) return 0;
        std::wstring path = DirFile(dllDir, L"tip_csc_res.txt");
        ULONGLONG t0 = GetTickCount64();
        while (true) {
            std::string body;
            if (ReadFileAll(path, &body)) {
                // 逐行找本条的 "seq\tticks\tOK|NG"
                size_t p = 0;
                while (p < body.size()) {
                    size_t e = body.find('\n', p);
                    if (e == std::string::npos) e = body.size();
                    std::string line = body.substr(p, e - p);
                    p = e + 1;
                    while (!line.empty() && (line[line.size() - 1] == '\r' || line[line.size() - 1] == '\n'))
                        line.erase(line.size() - 1);
                    if (line.empty()) continue;
                    size_t t1 = line.find('\t');
                    if (t1 == std::string::npos) continue;
                    size_t t2 = line.find('\t', t1 + 1);
                    if (t2 == std::string::npos) continue;
                    if (line.substr(0, t1) != seq) continue;
                    if (!ticks.empty() && line.substr(t1 + 1, t2 - t1 - 1) != ticks) continue;
                    std::string v = line.substr(t2 + 1);
                    if (v == "NG") return -1;
                    if (v == "OK") return 1;
                }
            }
            if (timeoutMs <= 0) return 0;
            if (GetTickCount64() - t0 >= (ULONGLONG)timeoutMs) return 0;
            Sleep(3);
        }
    } catch (...) {
        return 0;
    }
}

LearnDecision DecideLearn(bool /*explicitSelection*/, int verdict)
{
    LearnDecision d;
    if (verdict < 0) {
        d.learn = false;
        d.reason = "CSC\u81ea\u68c0\u62e6\u622a";                    // CSC 自检拦截
    } else {
        d.learn = true;
        d.reason = "";
    }
    return d;
}

bool IsBlockedText(const std::wstring& dllDir, const std::wstring& text)
{
    try {
        if (dllDir.empty() || text.empty()) return false;
        std::wstring path = DirFile(dllDir, L"tip_csc_block.tsv");
        WIN32_FILE_ATTRIBUTE_DATA fad;
        ZeroMemory(&fad, sizeof(fad));
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) return false;

        // 按 (大小, mtime) 缓存，避免每次上屏都读文件
        static std::string s_cache;
        static unsigned long long s_sig = 0;
        unsigned long long sig = ((unsigned long long)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
        sig ^= ((unsigned long long)fad.ftLastWriteTime.dwHighDateTime << 17);
        sig ^= (unsigned long long)fad.ftLastWriteTime.dwLowDateTime;
        if (sig != s_sig) {
            std::string body;
            if (ReadFileAll(path, &body)) {
                s_cache = body;
                s_sig = sig;
            }
        }
        std::string line = Utf8Of(text);          // 黑名单按"原样文本 + \t + 记录时间"存
        if (line.empty()) return false;
        size_t p = 0;
        while (p < s_cache.size()) {
            size_t e = s_cache.find('\n', p);
            if (e == std::string::npos) e = s_cache.size();
            std::string row = s_cache.substr(p, e - p);
            p = e + 1;
            while (!row.empty() && (row[row.size() - 1] == '\r' || row[row.size() - 1] == '\n'))
                row.erase(row.size() - 1);
            size_t t = row.find('\t');
            std::string first = (t == std::string::npos) ? row : row.substr(0, t);
            if (first == line) return true;
        }
        return false;
    } catch (...) {
        return false;
    }
}

} // namespace csc

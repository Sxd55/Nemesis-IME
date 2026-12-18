// tip_learn_tool.cpp - 用户词学习表 清空/导出/统计（P3 SLA 最小入口）
// 用法：tip_learn_tool.exe stats [--file <tip_learn.tsv>]
//       tip_learn_tool.exe export <输出文件> [--file <tip_learn.tsv>]
//       tip_learn_tool.exe clear [--file <tip_learn.tsv>]     (先备份再换代清空)
// 与 TIP 同源：一律走 Engine::Load / Engine::Export / ClearStoreFile（读-合并-原子回写 + 增量日志）
#include "PinyinEngine.h"

#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

using namespace py;

static std::wstring ExeDir()
{
    wchar_t p[MAX_PATH] = { 0 };
    GetModuleFileNameW(NULL, p, MAX_PATH);
    std::wstring s(p);
    size_t k = s.find_last_of(L"\\/");
    return (k == std::wstring::npos) ? std::wstring(L".") : s.substr(0, k);
}

static std::string ToUtf8(const std::wstring& w)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
    if (n <= 0) return std::string();
    std::string a((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &a[0], n, NULL, NULL);
    return a;
}

static std::string Stamp()
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    char b[32];
    sprintf_s(b, sizeof(b), "%04d%02d%02d_%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return std::string(b);
}

static std::vector<std::string> ListJournals(const std::string& path)
{
    std::vector<std::string> result;
    const auto parent = std::filesystem::u8path(path).parent_path();
    for (const char* suffix : {".mjournal-*", ".*.journal"}) {
        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW(memory::Wide(path + suffix).c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) result.push_back((parent / fd.cFileName).u8string()); }
        while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return result;
}

int wmain(int argc, wchar_t** argv)
{
    std::string cmd = (argc > 1) ? ToUtf8(argv[1]) : "stats";
    std::string outPath;
    std::string learn;
    for (int i = 2; i < argc; ++i) {
        std::string a = ToUtf8(argv[i]);
        if (a == "--file" && i + 1 < argc) { learn = ToUtf8(argv[++i]); }
        else if (outPath.empty()) outPath = a;
    }
    if (learn.empty()) learn = ToUtf8(ExeDir()) + "\\tip_learn.tsv";

    if (cmd == "stats") {
        Engine e;
        bool ok = e.Load(learn);
        std::vector<std::string> js = ListJournals(learn);
        WIN32_FILE_ATTRIBUTE_DATA fa;
        long long bytes = 0;
        if (GetFileAttributesExW(memory::Wide(learn).c_str(), GetFileExInfoStandard, &fa))
            bytes = ((long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
        printf("[stats] file=%s exists=%d entries=%zu pending=%d fileBytes=%lld journals=%d\n",
               learn.c_str(), ok ? 1 : 0, e.EntryCount(), e.PendingLearn(), bytes, (int)js.size());
        return 0;
    }
    if (cmd == "export") {
        if (outPath.empty()) { printf("[ERROR] 用法: tip_learn_tool.exe export <输出文件>\n"); return 2; }
        Engine e;
        bool ok = e.Load(learn) && e.Export(outPath);
        printf("[export] %s -> %s ok=%d entries=%zu\n", learn.c_str(), outPath.c_str(), ok ? 1 : 0, e.EntryCount());
        return ok ? 0 : 1;
    }
    if (cmd == "clear") {
        std::string bak = learn + ".bak_" + Stamp() + "-" + memory::UniqueId();
        Engine e;
        const bool copied = e.Load(learn) && e.Export(bak);
        if (!copied) { printf("[ERROR] backup failed; memory was not cleared: %s\n", learn.c_str()); return 1; }
        const bool cleared = memory::ClearStoreFile(learn);
        printf("[clear] backup=%s cleared=%d\n", bak.c_str(), cleared ? 1 : 0);
        return cleared ? 0 : 1;
    }
    printf("用法：tip_learn_tool.exe stats|export <文件>|clear [--file <tip_learn.tsv>]\n");
    return 2;
}

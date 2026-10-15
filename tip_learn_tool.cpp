// tip_learn_tool.cpp - 用户词学习表 清空/导出/统计（P3 SLA 最小入口）
// 用法：tip_learn_tool.exe stats [--file <tip_learn.tsv>]
//       tip_learn_tool.exe export <输出文件> [--file <tip_learn.tsv>]
//       tip_learn_tool.exe clear [--file <tip_learn.tsv>]     (先备份再删除)
// 与 TIP 同源：一律走 Engine::Load / Engine::Save（读-合并-原子回写 + 增量日志）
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

static std::string ToAcp(const std::wstring& w)
{
    int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
    if (n <= 0) return std::string();
    std::string a((size_t)n, '\0');
    WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), &a[0], n, NULL, NULL);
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
    std::vector<std::string> v;
    std::string dir = ".", base = path;
    size_t p = path.find_last_of("\\/");
    if (p != std::string::npos) { dir = path.substr(0, p); base = path.substr(p + 1); }
    std::string pat = dir + "\\" + base + ".*.journal";
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return v;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) v.push_back(dir + "\\" + fd.cFileName);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return v;
}

int main(int argc, char** argv)
{
    std::string cmd = (argc > 1) ? argv[1] : "stats";
    std::string outPath;
    std::string learn;
    for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--file" && i + 1 < argc) { learn = argv[++i]; }
        else if (outPath.empty()) outPath = a;
    }
    if (learn.empty()) learn = ToAcp(ExeDir()) + "\\tip_learn.tsv";

    if (cmd == "stats") {
        Engine e;
        bool ok = e.Load(learn);
        std::vector<std::string> js = ListJournals(learn);
        WIN32_FILE_ATTRIBUTE_DATA fa;
        long long bytes = 0;
        if (GetFileAttributesExA(learn.c_str(), GetFileExInfoStandard, &fa))
            bytes = ((long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
        printf("[stats] file=%s exists=%d entries=%zu pending=%d fileBytes=%lld journals=%d\n",
               learn.c_str(), ok ? 1 : 0, e.EntryCount(), e.PendingLearn(), bytes, (int)js.size());
        return 0;
    }
    if (cmd == "export") {
        if (outPath.empty()) { printf("[ERROR] 用法: tip_learn_tool.exe export <输出文件>\n"); return 2; }
        Engine e;
        e.Load(learn);
        bool ok = e.Save(outPath);
        printf("[export] %s -> %s ok=%d entries=%zu\n", learn.c_str(), outPath.c_str(), ok ? 1 : 0, e.EntryCount());
        return ok ? 0 : 1;
    }
    if (cmd == "clear") {
        std::string bak = learn + ".bak_" + Stamp();
        bool copied = CopyFileA(learn.c_str(), bak.c_str(), FALSE) != 0;
        std::vector<std::string> js = ListJournals(learn);
        int jdel = 0;
        for (size_t i = 0; i < js.size(); ++i) if (DeleteFileA(js[i].c_str())) ++jdel;
        bool del = DeleteFileA(learn.c_str()) != 0;
        printf("[clear] backup=%d(%s) deleted=%d journalsDeleted=%d/%d\n",
               copied ? 1 : 0, copied ? bak.c_str() : "-", del ? 1 : 0, jdel, (int)js.size());
        if (!copied && !del) { printf("[ERROR] 无学习表可清空：%s\n", learn.c_str()); return 1; }
        return 0;
    }
    printf("用法：tip_learn_tool.exe stats|export <文件>|clear [--file <tip_learn.tsv>]\n");
    return 2;
}

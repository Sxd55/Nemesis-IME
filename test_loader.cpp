// test_loader.cpp - 词库数据文件独立校验器（P0）：完整读一遍 + 全部校验；
// 崩溃/错误必须在它这里复现或消失，而不是在宿主（记事本）里。
// 用法：test_loader.exe [data路径] [ref路径]（缺省 = 本目录 tip_lex.dat / tip_lex_ref10k.tsv）
// 退出码：0=全部通过；2=数据文件或校验失败（同时打印失败原因）
#include "PinyinEngine.h"
#include "Lexicon.h"

#include <cstdio>
#include <string>
#include <vector>
#include <windows.h>

static std::string ExeDir()
{
    wchar_t path[MAX_PATH] = { 0 };
    if (!GetModuleFileNameW(nullptr, path, MAX_PATH)) return std::string();
    std::wstring p(path);
    size_t pos = p.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return std::string();
    p = p.substr(0, pos + 1);
    std::string a;
    for (size_t i = 0; i < p.size(); ++i) a += (char)p[i];
    return a;
}

int main(int argc, char** argv)
{
    SetConsoleOutputCP(CP_UTF8);
    std::string dir = ExeDir();
    std::string data = (argc > 1) ? argv[1] : (dir + "tip_lex.dat");
    std::string ref = (argc > 2) ? argv[2] : (dir + "tip_lex_ref10k.tsv");

    py::Engine eng;
    py::Lexicon lex;
    bool ok = false;
    try {
        ok = lex.Load(data);
    } catch (...) {
        printf("[FATAL] Load 抛出异常（不应该发生）\n");
        return 2;
    }

    printf("=== test_loader：词库数据文件独立校验 ===\n");
    printf("data            : %s\n", data.c_str());
    printf("ref             : %s\n", ref.c_str());
    printf("loaded          : %s\n", ok ? "true" : "false");
    printf("failReason      : %s\n", lex.FailReason().c_str());
    printf("version         : %u (期望 2)\n", lex.BinVersion());
    printf("fileBytes       : %zu\n", lex.FileBytes());
    printf("crc stored/calc : %08X / %08X  ok=%d\n", lex.CrcStored(), lex.CrcCalc(), lex.CrcOk() ? 1 : 0);
    printf("struct ok       : %d  (全量结构校验记录数=%zu)\n", lex.StructOk() ? 1 : 0, lex.StructChecked());
    printf("ref check       : %d/%d (通过/抽样)\n", lex.RefPass(), lex.RefChecked());
    printf("words / chars   : %zu / %zu\n", lex.WordCount(), lex.CharCount());
    printf("hotGroups       : %zu\n", lex.HotGroups());
    printf("loadMs          : %.2f\n", lex.LoadMs());

    // 抽样查询：点几个高频词，确认查询路径可用
    struct { const char* raw; } probes[] = { {"nihao"}, {"zheme"}, {"jt"}, {"nh"}, {"zhonghuarenmingongheguo"} };
    int probeOk = 0;
    for (int i = 0; i < (int)(sizeof(probes) / sizeof(probes[0])); ++i) {
        std::vector<std::wstring> c = py::CollectCandidates(eng, lex, probes[i].raw, 5);
        char first[128] = { 0 };
        if (!c.empty()) {
            int n = WideCharToMultiByte(CP_UTF8, 0, c[0].c_str(), (int)c[0].size(), first, 120, nullptr, nullptr);
            first[n] = 0;
            ++probeOk;
        }
        printf("probe %-22s -> %s (cands=%d)\n", probes[i].raw, first[0] ? first : "(none)", (int)c.size());
    }

    bool all = ok && lex.CrcOk() && lex.StructOk() && lex.RefOk()
               && lex.RefChecked() > 0 && lex.RefPass() == lex.RefChecked()
               && lex.StructChecked() == lex.WordCount() && lex.WordCount() > 0;
    printf("\n[RESULT] %s\n", all ? "PASS（全部校验通过）" : "FAIL（拒绝加载/校验不通过）");
    return all ? 0 : 2;
}

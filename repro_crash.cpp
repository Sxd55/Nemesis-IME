#include <windows.h>
#include <cstdio>
#include <string>
#include <vector>
#include <fstream>
#include "PinyinEngine.h"
#include "Lexicon.h"

static std::string ExeDirA() {
    char buf[MAX_PATH];
    GetModuleFileNameA(nullptr, buf, MAX_PATH);
    std::string p(buf);
    size_t pos = p.find_last_of("\\/");
    return (pos == std::string::npos) ? std::string() : p.substr(0, pos + 1);
}

int main() {
    py::Engine eng;
    py::Lexicon lex;
    std::string dir = ExeDirA();
    if (!lex.Load(dir + "tip_lex.dat")) {
        printf("[FATAL] lexicon load failed: %s\n", lex.FailReason().c_str());
        return 2;
    }
    std::ifstream in(dir + "..\\docs\\coverage_feel_b.tsv", std::ios::binary);
    if (!in) { printf("[FATAL] cannot open coverage_feel_b.tsv\n"); return 2; }
    std::string line;
    int n = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        std::string py = line.substr(t1 + 1, t2 - t1 - 1);
        if (py.empty()) continue;
        ++n;
        printf("[%d] %s\n", n, py.c_str());
        fflush(stdout);
        std::vector<std::wstring> c = py::CollectCandidates(eng, lex, py, 9);
        (void)c;
    }
    printf("[done] %d queries without crash\n", n);
    return 0;
}

// test_coverage.cpp - 词库覆盖率回归（多抽样：验收口径"真实手感" + 对照分层抽样）+ 探针
// 用法：
//   test_coverage.exe                 -> 依次跑 docs/ 下三份抽样，写 docs/coverage_report.md
//   test_coverage.exe --probe dou,jt  -> 只打印这些输入的前 12 候选（诊断用）
// 口径：
//   高频5k（验收）：词库权重 Top-5000（来源标注），top-1/top-3 —— 最接近真实手感
//   加权5k（验收）：按词条权重（自有语料加成 + jieba 词频）加权随机抽 5,000
//   分层 20k（对照）：单字/双字/三字/四字/长词 均匀随机，含大量生僻词，仅作对照
#include "PinyinEngine.h"
#include "Lexicon.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <windows.h>
#include <strsafe.h>

struct Row { std::string layer, py, word; };
struct Stat { int n = 0, top1 = 0, top3 = 0, top9 = 0; };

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

static std::string W2U8(const std::wstring& w)
{
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

static std::wstring U8W(const std::string& s)
{
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static int SyllableCount(const std::string& py)
{
    int n = 0;
    bool in = false;
    for (size_t i = 0; i < py.size(); ++i) {
        if (py[i] == ' ') { in = false; }
        else if (!in) { in = true; ++n; }
    }
    return n;
}

static std::string JianpinOf(const std::string& py)
{
    std::string r;
    bool in = false;
    for (size_t i = 0; i < py.size(); ++i) {
        if (py[i] == ' ') { in = false; continue; }
        if (!in) { r += py[i]; in = true; }
    }
    return r;
}

static std::vector<std::string> SplitTabs(const std::string& line)
{
    std::vector<std::string> out;
    size_t p = 0;
    while (p <= line.size()) {
        size_t e = line.find('\t', p);
        if (e == std::string::npos) e = line.size();
        out.push_back(line.substr(p, e - p));
        if (e == line.size()) break;
        p = e + 1;
    }
    return out;
}

static bool ReadRows(const std::string& path, std::vector<Row>* rows)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[8192];
    while (fgets(buf, sizeof(buf), f)) {
        std::string line(buf);
        while (!line.empty() && (line[line.size() - 1] == '\n' || line[line.size() - 1] == '\r'))
            line.erase(line.size() - 1);
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> p = SplitTabs(line);
        if (p.size() < 3) continue;
        Row r; r.layer = p[0]; r.py = p[1]; r.word = p[2];
        rows->push_back(r);
    }
    fclose(f);
    return true;
}

struct Report {
    FILE* f = nullptr;
    void Line(const char* fmt, ...)
    {
        char b[1024];
        va_list ap;
        va_start(ap, fmt);
        StringCchVPrintfA(b, sizeof(b), fmt, ap);
        va_end(ap);
        printf("%s\n", b);
        if (f) { fwrite(b, 1, strlen(b), f); fwrite("\n", 1, 1, f); }
    }
};

static void RunSample(py::Engine& eng, py::Lexicon& lex, const std::string& path, const std::string& title,
                      int failLimit, Report& rep)
{
    std::vector<Row> rows;
    if (!ReadRows(path, &rows)) {
        rep.Line("## %s", title.c_str());
        rep.Line("");
        rep.Line("（抽样文件缺失：%s）", path.c_str());
        rep.Line("");
        return;
    }
    std::vector<std::string> layerNames;
    for (size_t i = 0; i < rows.size(); ++i) {
        bool found = false;
        for (size_t k = 0; k < layerNames.size(); ++k) if (layerNames[k] == rows[i].layer) found = true;
        if (!found) layerNames.push_back(rows[i].layer);
    }
    auto layerIdx = [&layerNames](const std::string& s) {
        for (size_t k = 0; k < layerNames.size(); ++k) if (layerNames[k] == s) return k;
        return (size_t)0;
    };
    std::vector<Stat> full(layerNames.size()), jp(layerNames.size());
    std::vector<std::string> fails;

    for (size_t i = 0; i < rows.size(); ++i) {
        const Row& r = rows[i];
        std::wstring want = U8W(r.word);
        std::vector<std::wstring> c = py::CollectCandidates(eng, lex, r.py, 9);
        bool t1 = (!c.empty() && c[0] == want);
        bool t3 = false, t9 = false;
        for (size_t k = 0; k < c.size(); ++k) {
            if (c[k] == want) { t9 = true; if (k < 3) t3 = true; }
        }
        Stat& s = full[layerIdx(r.layer)];
        ++s.n;
        if (t1) ++s.top1;
        if (t3) ++s.top3;
        if (t9) ++s.top9;
        if (!t1 && (int)fails.size() < failLimit) {
            char tmp[512];
            StringCchPrintfA(tmp, sizeof(tmp), "%s\t%s\t%s\t%s", r.layer.c_str(), r.py.c_str(),
                             r.word.c_str(), (c.empty() ? "(none)" : W2U8(c[0]).c_str()));
            fails.push_back(tmp);
        }
        if (SyllableCount(r.py) >= 2) {
            std::string jpRaw = JianpinOf(r.py);
            std::vector<std::wstring> c2 = py::CollectCandidates(eng, lex, jpRaw, 9);
            bool j1 = (!c2.empty() && c2[0] == want);
            bool j3 = false;
            for (size_t k = 0; k < c2.size() && k < 3; ++k) if (c2[k] == want) j3 = true;
            Stat& s2 = jp[layerIdx(r.layer)];
            ++s2.n;
            if (j1) ++s2.top1;
            if (j3) ++s2.top3;
        }
    }

    rep.Line("## %s（n=%d）", title.c_str(), (int)rows.size());
    rep.Line("");
    rep.Line("| 层 | n | 全拼 top1 | 全拼 top3 | 全拼 top9 | 简拼 n | 简拼 top1 | 简拼 top3 |");
    rep.Line("| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |");
    int tn = 0, t1 = 0, t3 = 0, t9s = 0, jn = 0, j1 = 0, j3 = 0;
    for (size_t k = 0; k < layerNames.size(); ++k) {
        Stat& a = full[k];
        Stat& b = jp[k];
        rep.Line("| %s | %d | %.1f%% (%d) | %.1f%% (%d) | %.1f%% (%d) | %d | %.1f%% (%d) | %.1f%% (%d) |",
                 layerNames[k].c_str(), a.n,
                 a.n ? 100.0 * a.top1 / a.n : 0.0, a.top1,
                 a.n ? 100.0 * a.top3 / a.n : 0.0, a.top3,
                 a.n ? 100.0 * a.top9 / a.n : 0.0, a.top9,
                 b.n, b.n ? 100.0 * b.top1 / b.n : 0.0, b.top1,
                 b.n ? 100.0 * b.top3 / b.n : 0.0, b.top3);
        tn += a.n; t1 += a.top1; t3 += a.top3; t9s += a.top9;
        jn += b.n; j1 += b.top1; j3 += b.top3;
    }
    rep.Line("| **合计** | %d | %.1f%% (%d) | %.1f%% (%d) | %.1f%% (%d) | %d | %.1f%% (%d) | %.1f%% (%d) |",
             tn, tn ? 100.0 * t1 / tn : 0.0, t1, tn ? 100.0 * t3 / tn : 0.0, t3, tn ? 100.0 * t9s / tn : 0.0, t9s,
             jn, jn ? 100.0 * j1 / jn : 0.0, j1, jn ? 100.0 * j3 / jn : 0.0, j3);
    rep.Line("");
    if (!fails.empty()) {
        rep.Line("**未命中 top-1 样例（最多 %d 条）**：", failLimit);
        rep.Line("");
        rep.Line("| 层 | 拼音 | 期望词 | 实得 top1 |");
        rep.Line("| :--- | :--- | :--- | :--- |");
        for (size_t i = 0; i < fails.size(); ++i) {
            std::vector<std::string> p = SplitTabs(fails[i]);
            if (p.size() >= 4) rep.Line("| %s | %s | %s | %s |", p[0].c_str(), p[1].c_str(), p[2].c_str(), p[3].c_str());
        }
        rep.Line("");
    }
}

int main(int argc, char** argv)
{
    SetConsoleOutputCP(CP_UTF8);
    std::string dir = ExeDir();
    std::string docs = dir + "..\\docs\\";

    py::Engine eng;
    py::Lexicon lex;
    bool ok = false;
    try { ok = lex.Load(dir + "tip_lex.dat"); } catch (...) { ok = false; }
    if (!ok) {
        printf("[FATAL] 词库未加载：%s\n", lex.FailReason().c_str());
        return 2;
    }

    // 混拼命中率：高频 5k 的"末音节缩写"形式（如 jin+t、zhong+g）
    if (argc > 1 && std::string(argv[1]) == "--hunpin") {
        std::vector<Row> rows;
        if (!ReadRows(docs + "coverage_feel_b.tsv", &rows)) {
            printf("[FATAL] 缺 coverage_feel_b.tsv\n");
            return 2;
        }
        int n = 0, t1 = 0, t3 = 0, t9 = 0, skipped = 0;
        std::vector<std::string> fails;
        for (size_t i = 0; i < rows.size(); ++i) {
            const std::string& py = rows[i].py;
            size_t sp = py.rfind(' ');
            if (sp == std::string::npos) { ++skipped; continue; }          // 单音节无缩写形态
            std::string abbr = py.substr(0, sp + 1);
            abbr += py[sp + 1];                                            // 末音节取首字母
            std::wstring want = U8W(rows[i].word);
            std::vector<std::wstring> c = py::CollectCandidates(eng, lex, abbr, 9);
            ++n;
            bool f1 = (!c.empty() && c[0] == want);
            bool f3 = false, f9 = false;
            for (size_t k = 0; k < c.size(); ++k) { if (c[k] == want) { f9 = true; if (k < 3) f3 = true; } }
            if (f1) ++t1;
            if (f3) ++t3;
            if (f9) ++t9;
            if (!f1 && fails.size() < 40) fails.push_back(abbr + "\t" + rows[i].word + "\t" + (c.empty() ? "(none)" : W2U8(c[0])));
        }
        printf("=== 混拼命中率（高频 5k 末音节缩写；跳过单音节 %d 条）===\n", skipped);
        printf("n=%d  top1=%.1f%% (%d)  top3=%.1f%% (%d)  top9=%.1f%% (%d)\n",
               n, n ? 100.0 * t1 / n : 0, t1, n ? 100.0 * t3 / n : 0, t3, n ? 100.0 * t9 / n : 0, t9);
        for (size_t i = 0; i < fails.size(); ++i) {
            std::vector<std::string> p = SplitTabs(fails[i]);
            if (p.size() >= 3) printf("  %-16s %s -> %s\n", p[0].c_str(), p[1].c_str(), p[2].c_str());
        }
        return 0;
    }

    if (argc > 2 && std::string(argv[1]) == "--probe") {
        std::string all = argv[2];
        size_t p = 0;
        while (p <= all.size()) {
            size_t e = all.find(',', p);
            if (e == std::string::npos) e = all.size();
            std::string raw = all.substr(p, e - p);
            if (!raw.empty()) {
                std::vector<py::NCand> nb = eng.Correct(raw, 24);
                printf("[nbest] %-18s :", raw.c_str());
                for (size_t i = 0; i < nb.size() && i < 10; ++i)
                    printf(" [%s c=%d k=%d]", nb[i].pinyin.c_str(), nb[i].cost, nb[i].kind);
                printf("\n");
                std::vector<std::wstring> c = py::CollectCandidates(eng, lex, raw, 12);
                printf("[probe] %-24s ->", raw.c_str());
                for (size_t i = 0; i < c.size(); ++i) printf(" %s", W2U8(c[i]).c_str());
                printf("  (cands=%d)\n", (int)c.size());
            }
            if (e == all.size()) break;
            p = e + 1;
        }
        return 0;
    }

    // 常用单字名次基线：TSV 每行 "字<TAB>音节"，打印该字在 45 个候选里的名次（1 起），并汇总分布
    if (argc > 2 && std::string(argv[1]) == "--rank") {
        FILE* f = fopen(argv[2], "rb");
        if (!f) { printf("[FATAL] \u6253\u4e0d\u5f00 %s\n", argv[2]); return 2; }
        char line[512];
        int n = 0, t1 = 0, t3 = 0, t9 = 0, t45 = 0, miss = 0;
        std::vector<std::string> rows;
        while (fgets(line, sizeof(line), f)) {
            std::string s(line);
            while (!s.empty() && (s[s.size() - 1] == '\n' || s[s.size() - 1] == '\r')) s.erase(s.size() - 1);
            if (s.empty() || s[0] == '#') continue;
            std::vector<std::string> p = SplitTabs(s);
            if (p.size() < 2) continue;
            std::wstring want = U8W(p[0]);
            if (want.size() != 1) continue;
            std::vector<std::wstring> c = py::CollectCandidates(eng, lex, p[1], 45);
            int rank = 0;
            for (size_t k = 0; k < c.size(); ++k) { if (c[k] == want) { rank = (int)k + 1; break; } }
            ++n;
            if (rank == 1) ++t1;
            if (rank >= 1 && rank <= 3) ++t3;
            if (rank >= 1 && rank <= 9) ++t9;
            if (rank >= 1 && rank <= 45) ++t45;
            if (rank == 0) ++miss;
            char b[256];
            sprintf_s(b, "%s\t%s\t%d\t%d\t%s", p[0].c_str(), p[1].c_str(), rank, (int)c.size(),
                      c.empty() ? "(none)" : W2U8(c[0]).c_str());
            rows.push_back(b);
        }
        fclose(f);
        double pct = n ? 100.0 / n : 0.0;
        printf("=== \u5e38\u7528\u5355\u5b57\u540d\u6b21\u57fa\u7ebf\uff08n=%d\uff0c\u6bcf\u97f3\u8282 45 \u5019\u9009\uff09===\n", n);
        printf("top1   %4d  %.1f%%\n", t1, t1 * pct);
        printf("top3   %4d  %.1f%%\n", t3, t3 * pct);
        printf("top9   %4d  %.1f%%   <- \u9996\u9875 9 \u4e2a\uff08\u65e0\u9700\u7ffb\u9875\uff09\n", t9, t9 * pct);
        printf("top45  %4d  %.1f%%   <- \u53ef\u7ffb\u9875\u8fbe\uff085 \u9875\uff09\n", t45, t45 * pct);
        printf("miss   %4d  %.1f%%   <- 45 \u4e2a\u5019\u9009\u5185\u90fd\u627e\u4e0d\u5230\n", miss, miss * pct);
        printf("\n--- \u9010\u6761\uff08\u540d\u6b21 > 9 \u7684\u5168\u5217\uff0c\u53ca\u91cd\u70b9\u5b57\uff09---\n");
        for (size_t i = 0; i < rows.size(); ++i) {
            std::vector<std::string> p = SplitTabs(rows[i]);
            if (p.size() < 5) continue;
            int rank = atoi(p[2].c_str());
            bool focus = (p[0] == "\u6253" || p[0] == "\u5927" || p[0] == "\u4ed6" || p[0] == "\u5728" ||
                          p[0] == "\u53bb" || p[0] == "\u5317" || p[0] == "\u4eac");
            if (rank > 9 || rank == 0 || focus) {
                char rk[16];
                if (rank == 0) sprintf_s(rk, "MISS(%s)", p[3].c_str());
                else sprintf_s(rk, "%d", rank);
                printf("  %-4s %-8s rank=%-10s top1=%s\n", p[0].c_str(), p[1].c_str(),
                       rk, p[4].c_str());
            }
        }
        return 0;
    }

    std::string repPath = dir + "coverage_report.md";
    Report rep;
    rep.f = fopen(repPath.c_str(), "wb");
    rep.Line("# 词库覆盖率回归报告（test_coverage）");
    rep.Line("");
    rep.Line("口径：**高频5k / 加权5k 为验收指标**（贴近真实手感）；分层 20k 为对照（均匀随机，含大量生僻词）。");
    rep.Line("全拼=输入该词的拼音串；简拼=音节首字母串（≥2 音节，高混淆指标，Top-9 才反映可翻页可达）。");
    rep.Line("");

    RunSample(eng, lex, docs + "coverage_feel_b.tsv", "高频 5k（验收口径；来源标注见抽样文件）", 100, rep);
    RunSample(eng, lex, docs + "coverage_feel_a.tsv", "加权 5k（验收口径；权重=自有语料加成+jieba 词频）", 100, rep);
    RunSample(eng, lex, docs + "coverage_sample20k.tsv", "分层 20k（对照）", 200, rep);

    if (rep.f) fclose(rep.f);
    printf("\n[RESULT] 报告已写入 %s\n", repPath.c_str());
    return 0;
}

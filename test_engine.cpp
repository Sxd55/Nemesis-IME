// test_engine.cpp - 引擎自检（不装 TIP 也能验引擎正确性与 P95 延迟）
// 用法：test_engine.exe
#include "PinyinEngine.h"
#include "Lexicon.h"
#include "PunctMap.h"          // 中文标点表（与 TIP 同源，header-only）
#include "CandidateWindow.h"   // py::kCandPerPage（每页项数唯一真源，与 TIP/候选窗同源）

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>
#include <windows.h>
#include <psapi.h>

static std::string W2A(const std::wstring& w)
{
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

static size_t RssBytes()
{
    PROCESS_MEMORY_COUNTERS pmc;
    ZeroMemory(&pmc, sizeof(pmc));
    pmc.cb = sizeof(pmc);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
        return (size_t)pmc.WorkingSetSize;
    return 0;
}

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

static std::wstring FormatCompositionDisplay(const std::string& compose, const std::string& parsedPinyin)
{
    if (compose.empty()) return L"";
    if (compose.find('\'') != std::string::npos || parsedPinyin.empty()) {
        std::wstring w;
        for (char c : compose) w += (wchar_t)c;
        return w;
    }
    std::vector<std::string> syls;
    std::string cur;
    for (size_t i = 0; i <= parsedPinyin.size(); ++i) {
        if (i == parsedPinyin.size() || parsedPinyin[i] == ' ') {
            if (!cur.empty()) { syls.push_back(cur); cur.clear(); }
        } else {
            cur += parsedPinyin[i];
        }
    }
    std::wstring result;
    size_t compIdx = 0;
    for (size_t s = 0; s < syls.size() && compIdx < compose.size(); ++s) {
        const std::string& syl = syls[s];
        size_t matchLen = 0;
        while (matchLen < syl.size() && (compIdx + matchLen) < compose.size()) {
            char cc = compose[compIdx + matchLen];
            char sc = syl[matchLen];
            if (cc == sc || (sc == 'v' && cc == 'u') || (sc == 'u' && cc == 'v')) {
                matchLen++;
            } else {
                break;
            }
        }
        if (matchLen > 0) {
            if (!result.empty()) result += L'\'';
            for (size_t k = 0; k < matchLen; ++k) result += (wchar_t)compose[compIdx + k];
            compIdx += matchLen;
        } else {
            break;
        }
    }
    if (compIdx < compose.size()) {
        if (!result.empty()) result += L'\'';
        while (compIdx < compose.size()) result += (wchar_t)compose[compIdx++];
    }
    return result;
}

int main(int argc, char** argv)
{
    SetConsoleOutputCP(CP_UTF8);

    py::Engine eng;
    py::Lexicon lex;
    size_t rss0 = RssBytes();
    std::string dataPath = ExeDir() + "tip_lex.dat";
    bool lok = lex.Load(dataPath);
    std::string userWordsPath = ExeDir() + "tip_user_words.tsv";
    lex.LoadUserWords(userWordsPath);
    if (argc > 1) {
        std::string raw = argv[1];
        printf("[test_arg] raw='%s'\n", raw.c_str());
        std::vector<py::NCand> r = eng.Correct(raw, 24);
        printf("  Engine.Correct N-best (%d):\n", (int)r.size());
        for (size_t i = 0; i < r.size() && i < 10; ++i) {
            printf("    [%d] py='%s' cost=%d kind=%d\n", (int)i, r[i].pinyin.c_str(), r[i].cost, r[i].kind);
        }
        std::vector<std::string> candPy, remain;
        std::vector<std::wstring> cands = py::CollectCandidatesEx(eng, lex, raw, 49, &candPy, &remain);
        printf("  CollectCandidatesEx (%d):\n", (int)cands.size());
        for (size_t i = 0; i < cands.size(); ++i) {
            printf("    %d. %s  [py='%s', remain='%s']\n", (int)i + 1, W2A(cands[i]).c_str(),
                   i < candPy.size() ? candPy[i].c_str() : "",
                   i < remain.size() ? remain[i].c_str() : "");
        }
        std::string fullPy;
        if (!candPy.empty()) {
            fullPy = candPy[0];
            if (!remain.empty() && !remain[0].empty()) fullPy += " " + remain[0];
        }
        std::wstring disp = FormatCompositionDisplay(raw, fullPy);
        printf("  FormatCompositionDisplay: raw='%s' fullPy='%s' -> disp='%s'\n",
               raw.c_str(), fullPy.c_str(), W2A(disp).c_str());
        return 0;
    }
    size_t rss1 = RssBytes();
    printf("[init] syllables=%d words=%d chars=%d\n",
           (int)eng.SyllableCount(), (int)lex.WordCount(), (int)lex.CharCount());
    printf("[data] path=%s loaded=%d file=%.1fMB load=%.2fms hotGroups=%d\n",
           lex.Path().c_str(), lok ? 1 : 0, lex.FileBytes() / 1e6, lex.LoadMs(), (int)lex.HotGroups());
    printf("[mem] RSS before=%.1fMB afterLoad=%.1fMB delta=%.1fMB\n",
           rss0 / 1e6, rss1 / 1e6, (rss1 - rss0) / 1e6);
    printf("[parity] engine=Engine::Correct(jianpin=auto/无开关) collect=CollectCandidatesEx maxCand=%d(retest=%d) data=%s\n",
           py::kCandPerPage * 7, py::kCandPerPage, lex.Path().c_str());

    const char* CASES[] = {
        "nihao", "zheme", "zenme", "shenme", "womenjintian", "zhongguo",
        "shangwu", "xiexie", "keyi", "buxing", "yinggai", "ganmao",
        "shangche", "nvhai", "lv", "ju", "quan", "jt", "zhe'shi", "nihaoo",
        // 以下为 zh/ch/sh + u 类与 y + ou/ong 类（疑似 §21.3 规则过宽）
        "shui", "zhu", "chu", "shu", "zhuan", "chun", "shun", "zhui",
        "you", "yong", "yue", "yuan", "yun"
    };
    int nCases = (int)(sizeof(CASES) / sizeof(CASES[0]));

    printf("\n=== 用例（拼音 N-best -> 汉字候选）===\n");
    int hitTop1 = 0;
    for (int i = 0; i < nCases; ++i) {
        std::vector<py::NCand> r = eng.Correct(CASES[i]);
        std::wstring top;
        std::vector<std::wstring> cands;
        if (!r.empty()) {
            cands = lex.CandidatesFor(r[0].pinyin);
            if (!cands.empty()) top = cands[0];
        }
        printf("%-15s pinyin_top1=%-18s cost=%-3d -> %s  (cands=%d)\n",
               CASES[i],
               r.empty() ? "-" : r[0].pinyin.c_str(),
               r.empty() ? -1 : r[0].cost,
               top.empty() ? "(none)" : W2A(top).c_str(),
               (int)cands.size());
        if (!top.empty()) ++hitTop1;
    }
    printf("有汉字输出的用例：%d/%d\n", hitTop1, nCases);

    printf("\n=== 验收两例（硬判据）===\n");
    struct { const char* in; const wchar_t* want; } ACC[] = {
        {"nihao", L"\u4f60\u597d"},     // 你好
        {"zheme", L"\u8fd9\u4e48"},     // 这么
        {"zhemme", L"\u8fd9\u4e48"},    // 这么（多一个 m）
        {"taid", L"\u592a"},            // 太（d 被吞）
    };
    int pass = 0;
    for (int i = 0; i < 4; ++i) {
        std::vector<py::NCand> r = eng.Correct(ACC[i].in);
        std::vector<std::wstring> c = r.empty() ? std::vector<std::wstring>()
                                                : lex.CandidatesFor(r[0].pinyin);
        bool ok = (!c.empty() && c[0] == ACC[i].want);
        printf("  %-8s -> %-6s  expect=%-6s  %s\n", ACC[i].in,
               c.empty() ? "(none)" : W2A(c[0]).c_str(), W2A(ACC[i].want).c_str(),
               ok ? "PASS" : "FAIL");
        if (ok) ++pass;
    }
    printf("验收：%d/4\n", pass);

    printf("\n=== 简拼自测（纯声母串）===\n");
    struct { const char* in; const wchar_t* want; } JP[] = {
        {"jt", L"\u4eca\u5929"},     // 今天
        {"nh", L"\u4f60\u597d"},     // 你好
    };
    int jpPass = 0;
    for (int i = 0; i < 2; ++i) {
        std::vector<py::NCand> r = eng.Correct(JP[i].in);
        std::vector<std::wstring> c = r.empty() ? std::vector<std::wstring>()
                                                : lex.CandidatesFor(r[0].pinyin);
        bool ok = (!c.empty() && c[0] == JP[i].want);
        printf("  %-4s -> %-6s  expect=%-6s  %s\n", JP[i].in,
               c.empty() ? "(none)" : W2A(c[0]).c_str(), W2A(JP[i].want).c_str(),
               ok ? "PASS" : "FAIL");
        if (ok) ++jpPass;
    }
    printf("  简拼：%d/2\n", jpPass);

    printf("\n=== 长词自测（词长 2~8，含 8 音节上限）===\n");
    struct { const char* in; const wchar_t* want; } LWC[] = {
        {"zhonghuarenmingongheguo", L"\u4e2d\u534e\u4eba\u6c11\u5171\u548c\u56fd"},        // 中华人民共和国（7 字）
        {"quanguorenmindaibiaodahui", L"\u5168\u56fd\u4eba\u6c11\u4ee3\u8868\u5927\u4f1a"}, // 全国人民代表大会（8 字）
    };
    int lwPass = 0;
    for (int i = 0; i < 2; ++i) {
        std::vector<py::NCand> r = eng.Correct(LWC[i].in);
        std::vector<std::wstring> c = r.empty() ? std::vector<std::wstring>()
                                                : lex.CandidatesFor(r[0].pinyin);
        bool ok = (!c.empty() && c[0] == LWC[i].want);
        printf("  %-28s -> %-20s  %s\n", LWC[i].in,
               c.empty() ? "(none)" : W2A(c[0]).c_str(), ok ? "PASS" : "FAIL");
        if (ok) ++lwPass;
    }
    printf("  长词：%d/2\n", lwPass);

    printf("\n=== 混拼自测（部分缩写：末音节声母）===\n");
    {
        struct { const char* in; const wchar_t* want; const char* cls; } HP[] = {
            {"jint",  L"\u4eca\u5929", "混拼"},          // 今天
            {"zhongg", L"\u4e2d\u56fd", "混拼"},         // 中国
            {"beij",  L"\u5317\u4eac", "混拼"},          // 北京
            {"huiy",  L"\u4f1a\u8bae", "混拼"},          // 会议
            {"tianq", L"\u5929\u6c14", "混拼"},          // 天气
            {"womjint", L"\u6211\u4eec\u4eca\u5929", "混拼"},   // 我们今天
            {"womenjt", L"\u6211\u4eec\u4eca\u5929", "混拼"},   // 我们今天（2026-09-26 实测病例：尾段 jt 简拼）
            {"jt",    L"\u4eca\u5929", "边界-简拼"},      // 简拼不得退步
            {"nh",    L"\u4f60\u597d", "边界-简拼"},
            {"jintian", L"\u4eca\u5929", "边界-全拼"},    // 全拼不得退步
            {"zhongguo", L"\u4e2d\u56fd", "边界-全拼"},
            {"womenjintian", L"\u6211\u4eec\u4eca\u5929", "边界-全拼"},
        };
        int hpPass = 0, hpN = 0, hpTop3 = 0;
        for (int i = 0; i < (int)(sizeof(HP) / sizeof(HP[0])); ++i) {
            std::vector<std::wstring> c = py::CollectCandidates(eng, lex, HP[i].in, 9);
            bool first = (!c.empty() && c[0] == HP[i].want);
            bool top3 = false;
            for (size_t k = 0; k < c.size() && k < 3; ++k) if (c[k] == HP[i].want) top3 = true;
            ++hpN;
            if (first) ++hpPass;
            if (top3) ++hpTop3;
            printf("  [%s] %-14s -> %-10s %s\n", HP[i].cls, HP[i].in,
                   c.empty() ? "(none)" : W2A(c[0]).c_str(),
                   first ? "首选PASS" : (top3 ? "top3命中" : "MISS"));
        }
        printf("  混拼/边界：首选 %d/%d  top3 %d/%d\n", hpPass, hpN, hpTop3, hpN);
    }

    printf("\n=== 定向复测（常用词 20 + 新类别词 20：地名/人名/机构/网络职场）===\n");
    struct { const char* in; const wchar_t* want; const char* cls; } RT[] = {
        {"nihao", L"\u4f60\u597d", "常用"},            // 你好
        {"zheme", L"\u8fd9\u4e48", "常用"},            // 这么
        {"shui", L"\u8c01", "常用"},                   // 谁
        {"zhu", L"\u4f4f", "常用"},                    // 住
        {"zhongguo", L"\u4e2d\u56fd", "常用"},         // 中国
        {"womenjintian", L"\u6211\u4eec\u4eca\u5929", "常用"},   // 我们今天
        {"keyi", L"\u53ef\u4ee5", "常用"},             // 可以
        {"xiexie", L"\u8c22\u8c22", "常用"},           // 谢谢
        {"shangwu", L"\u4e0a\u5348", "常用"},          // 上午
        {"ganmao", L"\u611f\u5192", "常用"},           // 感冒
        {"jintian", L"\u4eca\u5929", "常用"},          // 今天
        {"mingtian", L"\u660e\u5929", "常用"},         // 明天
        {"gongzuo", L"\u5de5\u4f5c", "常用"},          // 工作
        {"huiyi", L"\u4f1a\u8bae", "常用"},            // 会议
        {"baoxiao", L"\u62a5\u9500", "常用"},          // 报销
        {"hetong", L"\u5408\u540c", "常用"},           // 合同
        {"weixin", L"\u5fae\u4fe1", "常用"},           // 微信
        {"shouji", L"\u624b\u673a", "常用"},           // 手机
        {"beijing", L"\u5317\u4eac", "常用"},          // 北京
        {"shanghai", L"\u4e0a\u6d77", "常用"},         // 上海
        {"wulumuqi", L"\u4e4c\u9c81\u6728\u9f50", "地名"},       // 乌鲁木齐
        {"huhehaote", L"\u547c\u548c\u6d69\u7279", "地名"},      // 呼和浩特
        {"zhangjiajie", L"\u5f20\u5bb6\u754c", "地名"},          // 张家界
        {"xianggelila", L"\u9999\u683c\u91cc\u62c9", "地名"},    // 香格里拉
        {"jingdezhen", L"\u666f\u5fb7\u9547", "地名"},           // 景德镇
        {"sanya", L"\u4e09\u4e9a", "地名"},                      // 三亚
        {"dali", L"\u5927\u7406", "地名"},                       // 大理
        {"dunhuang", L"\u6566\u714c", "地名"},                   // 敦煌
        {"shantianfang", L"\u5355\u7530\u82b3", "人名"},         // 单田芳（单=shàn）
        {"yuchigong", L"\u5c09\u8fdf\u606d", "人名"},            // 尉迟恭（尉迟=yù chí）
        {"qiuying", L"\u4ec7\u82f1", "人名"},                    // 仇英（仇=qiú）
        {"xiejin", L"\u89e3\u7f19", "人名"},                     // 解缙（解=xiè）
        {"zhaliangyong", L"查良镛", "人名"},         // 查良镛（查=zhā）
        {"liqingzhao", L"\u674e\u6e05\u7167", "人名"},           // 李清照
        {"zijietiaodong", L"\u5b57\u8282\u8df3\u52a8", "机构"},  // 字节跳动
        {"guojiadianwang", L"\u56fd\u5bb6\u7535\u7f51", "机构"}, // 国家电网
        {"xieheyiyvan", L"\u534f\u548c\u533b\u9662", "机构"},    // 协和医院
        {"moyu", L"\u6478\u9c7c", "网络"},                       // 摸鱼
        {"duiqikuelidu", L"\u5bf9\u9f50\u9897\u7c92\u5ea6", "职场"}, // 对齐颗粒度
        {"dagongren", L"\u6253\u5de5\u4eba", "网络"},            // 打工人
    };
    int rtFirst = 0, rtTop3 = 0, rtMiss = 0;
    for (int i = 0; i < (int)(sizeof(RT) / sizeof(RT[0])); ++i) {
        std::vector<std::wstring> c = py::CollectCandidates(eng, lex, RT[i].in, 9);
        bool first = (!c.empty() && c[0] == RT[i].want);
        bool top3 = false;
        for (size_t k = 0; k < c.size() && k < 3; ++k) if (c[k] == RT[i].want) top3 = true;
        if (first) ++rtFirst;
        if (top3) ++rtTop3;
        if (!top3) ++rtMiss;
        printf("  [%s] %-18s -> %-12s  %s\n", RT[i].cls, RT[i].in,
               c.empty() ? "(none)" : W2A(c[0]).c_str(),
               first ? "首选PASS" : (top3 ? "top3命中" : "MISS"));
    }
    printf("  定向复测：首选 %d/40  top3 %d/40  miss %d\n", rtFirst, rtTop3, rtMiss);

    // 句子级"词优先"基准（2026-09-25 P0）：多音节整句必须让"选到词"的路径压过逐字拼接。
    // 修复前为 1/7（名天>明天、进天>今天、被经>北京，10 音节整串直接回落字母串）。
    printf("\n=== 句子级基准（7 条，必须 top-1 正确）===\n");
    struct SentCase { const char* in; const wchar_t* want; };
    const SentCase SENT[] = {
        { "tamingtianzaiqubeijing",          L"他明天在去北京" },
        { "womenjintiankaihui",              L"我们今天开会" },
        { "zhegexvqiuzuobuliao",             L"这个需求做不了" },
        { "mingtianxiawusandiankaihui",      L"明天下午三点开会" },
        { "badisantiaogaichengbuchongxieyi", L"把第三条改成补充协议" },
        { "xinxitongbugeilina",              L"信息同步给李娜" },
        { "qingchashouhuiyijiyao",           L"请查收会议纪要" },
    };
    int sentOk = 0;
    const int sentN = (int)(sizeof(SENT) / sizeof(SENT[0]));
    for (int i = 0; i < sentN; ++i) {
        std::vector<std::wstring> c = py::CollectCandidates(eng, lex, SENT[i].in, 9);
        bool hit = (!c.empty() && c[0] == SENT[i].want);
        if (hit) ++sentOk;
        printf("  [%s] %-30s -> %-18s %s\n", hit ? "PASS" : "FAIL", SENT[i].in,
               c.empty() ? "(none)" : W2A(c[0]).c_str(), hit ? "首选PASS" : "MISS");
    }
    printf("  句子级基准：%d/%d\n", sentOk, sentN);

    printf("\n=== 性能探针（%d 例 x 200 次）===\n", nCases);
    std::vector<double> ms;
    for (int rep = 0; rep < 200; ++rep) {
        for (int i = 0; i < nCases; ++i) {
            LARGE_INTEGER f, a, b;
            QueryPerformanceFrequency(&f);
            QueryPerformanceCounter(&a);
            std::vector<py::NCand> r = eng.Correct(CASES[i]);
            if (!r.empty()) { volatile size_t n = lex.CandidatesFor(r[0].pinyin).size(); (void)n; }
            QueryPerformanceCounter(&b);
            ms.push_back((double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)f.QuadPart);
        }
    }
    std::sort(ms.begin(), ms.end());
    double sum = 0;
    for (size_t i = 0; i < ms.size(); ++i) sum += ms[i];
    printf("n=%d  avg=%.3fms  P50=%.3fms  P95=%.3fms  max=%.3fms  (目标 P95<=16ms -> %s)\n",
           (int)ms.size(), sum / ms.size(), ms[ms.size() / 2],
           ms[(size_t)(ms.size() * 0.95)], ms.back(),
           ms[(size_t)(ms.size() * 0.95)] <= 16.0 ? "达标" : "未达标");

    printf("\n=== 学习表（ni hao 选 2 次后）===\n");
    eng.Learn("nihao", "ni hao");
    eng.Learn("nihao", "ni hao");
    std::vector<py::NCand> r2 = eng.Correct("nihao");
    for (size_t i = 0; i < r2.size() && i < 3; ++i)
        printf("   %d) %-18s cost=%d\n", (int)i + 1, r2[i].pinyin.c_str(), r2[i].cost);

    printf("\n=== 用户词学习落盘自测（加成 + Save/Load 往返）===\n");
    {
        py::Engine e0;                                // 未学习
        py::Engine e1;                                // 学习 x3
        e1.Learn("zi", "zhi");
        e1.Learn("zi", "zhi");
        e1.Learn("zi", "zhi");
        int cost0 = -1, cost1 = -1;
        std::vector<py::NCand> c0 = e0.Correct("zi");
        std::vector<py::NCand> c1 = e1.Correct("zi");
        for (size_t i = 0; i < c0.size(); ++i) if (c0[i].pinyin == "zhi") cost0 = c0[i].cost;
        for (size_t i = 0; i < c1.size(); ++i) if (c1[i].pinyin == "zhi") cost1 = c1[i].cost;
        printf("  zhi cost：未学习=%d 学习x3=%d  %s\n", cost0, cost1,
               (cost0 >= 0 && cost1 >= 0 && cost1 < cost0) ? "PASS(加成生效)" : "FAIL");
        const char* tp = "test_learn_tmp.tsv";
        bool saved = e1.Save(tp);
        py::Engine e2;
        bool loaded = e2.Load(tp);
        int cost2 = -1;
        std::vector<py::NCand> c2 = e2.Correct("zi");
        for (size_t i = 0; i < c2.size(); ++i) if (c2[i].pinyin == "zhi") cost2 = c2[i].cost;
        printf("  Save=%s Load=%s：复载后 zhi cost=%d（学习后=%d）  %s\n",
               saved ? "OK" : "NG", loaded ? "OK" : "NG", cost2, cost1,
               (saved && loaded && cost2 == cost1) ? "PASS(落盘往返一致)" : "FAIL");
        remove(tp);
    }

    printf("\n=== 候选分页自测（每页 %d，数字键 1-%d 全键位；总候选 %d = 7 页 x %d）===\n",
           py::kCandPerPage, py::kCandPerPage, py::kCandPerPage * 7, py::kCandPerPage);
    const int PER = py::kCandPerPage;
    const int MAXTOTAL = PER * 7;                 // 与 TIP 侧 kMaxPages=7 同口径
    // da/dou/shi/lv 与长句为 P0 验收项：要求 da 首页含"打"、dou/shi/lv 可翻 ≥3 页、
    // 长句 7 页且窗口不越屏（越屏由 test_candwin 断言）
    const char* PGCASES[] = { "nihao", "zhongguo", "xiexie", "womenjintian",
                              "shangwu", "keyi", "buxing", "ganmao",
                              "da", "dou", "shi", "lv", "tamingtianzaiqubeijing" };
    int pgOk = 0, pgTot = 0, pgAcceptOk = 0;
    for (int i = 0; i < (int)(sizeof(PGCASES) / sizeof(PGCASES[0])); ++i) {
        std::vector<std::wstring> all = py::CollectCandidates(eng, lex, PGCASES[i], MAXTOTAL);
        int pages = (int)((all.size() + PER - 1) / PER);
        if (pages < 1) pages = 1;
        printf("  %-14s cands=%2d pages=%d\n", PGCASES[i], (int)all.size(), pages);
        for (int pg = 0; pg < pages; ++pg) {
            printf("     page%d:", pg + 1);
            for (int k = 0; k < PER; ++k) {
                int g = pg * PER + k;
                if (g >= (int)all.size()) break;
                printf(" %d.%s", k + 1, W2A(all[g]).c_str());
            }
            printf("\n");
        }
        // 翻页夹取（对齐微软拼音：边界不循环）：连续下翻 pages+2 次应停在最后一页；
        // 再连续上翻 pages+2 次应停在首页。
        int page = 0;
        for (int f = 0; f < pages + 2; ++f) { int nx = page + 1; if (nx > pages - 1) nx = pages - 1; page = nx; }
        bool ok = (page == pages - 1);
        for (int f = 0; f < pages + 2; ++f) { int nx = page - 1; if (nx < 0) nx = 0; page = nx; }
        ok = ok && (page == 0);
        printf("     翻页夹取（下翻 %d 次停末页、上翻 %d 次停首页）-> page=%d (期望 0) %s\n",
               pages + 2, pages + 2, page, ok ? "OK" : "NG");
        ++pgTot;
        if (ok) ++pgOk;
        // 数字键映射自测：每页第 k 个 -> 全局下标 pg*9+k
        bool mapOk = true;
        for (int pg = 0; pg < pages; ++pg)
            for (int k = 0; k < PER; ++k) {
                int g = pg * PER + k;
                if (g < (int)all.size() && (g / PER != pg || g % PER != k)) mapOk = false;
            }
        printf("     数字键映射 1-%d -> 全局下标 %s\n", PER, mapOk ? "OK" : "NG");

        // P0 验收断言：da 首页（前 PER 个）必须出现"打"；dou/shi/lv 必须可翻 >=3 页
        std::string cse = PGCASES[i];
        if (cse == "da") {
            bool hasDa = false;
            for (size_t k = 0; k < all.size() && k < (size_t)PER; ++k)
                if (all[k] == L"\u6253") hasDa = true;
            printf("     \u9a8c\u6536\uff1ada \u9996\u9875\u542b\u201c\u6253\u201d %s\n", hasDa ? "OK" : "NG");
            if (hasDa) ++pgAcceptOk;
        } else if (cse == "dou" || cse == "shi" || cse == "lv") {
            printf("     \u9a8c\u6536\uff1a%s \u53ef\u7ffb >=3 \u9875 %s\uff08\u5b9e\u9645 %d \u9875\uff09\n",
                   cse.c_str(), pages >= 3 ? "OK" : "NG", pages);
            if (pages >= 3) ++pgAcceptOk;
        } else if (cse == "tamingtianzaiqubeijing") {
            printf("     \u9a8c\u6536\uff1a\u957f\u53e5 7 \u9875\u4e14\u9996\u9009\u6b63\u786e %s\uff08%d \u9875\uff09\n",
                   (pages == 7 && !all.empty() && all[0] == L"\u4ed6\u660e\u5929\u5728\u53bb\u5317\u4eac") ? "OK" : "NG",
                   pages);
            if (pages == 7 && !all.empty() && all[0] == L"\u4ed6\u660e\u5929\u5728\u53bb\u5317\u4eac") ++pgAcceptOk;
        }
    }
    printf("  分页自测：%d/%d OK\uff1bP0 \u9a8c\u6536\uff1a%d/5 OK\n", pgOk, pgTot, pgAcceptOk);

    printf("\n=== 多音字全读音探针（30：目标字须在 %d 候选内，即可翻页可达；打印名次）===\n", MAXTOTAL);
    struct { const char* in; const wchar_t* ch; } POLY[] = {
        {"dou", L"\u90fd"}, {"du", L"\u90fd"}, {"de", L"\u7684"}, {"de", L"\u5f97"},
        {"le", L"\u4e86"}, {"liao", L"\u4e86"}, {"hai", L"\u8fd8"}, {"huan", L"\u8fd8"},
        {"chang", L"\u957f"}, {"zhang", L"\u957f"}, {"zhong", L"\u91cd"}, {"chong", L"\u91cd"},
        {"zhong", L"\u4e2d"}, {"zhi", L"\u53ea"}, {"zhi", L"\u4e4b"}, {"xing", L"\u884c"},
        {"hang", L"\u884c"}, {"xing", L"\u6027"}, {"cha", L"\u5dee"}, {"chai", L"\u5dee"},
        {"zhe", L"\u7740"}, {"zhuo", L"\u7740"}, {"hao", L"\u597d"}, {"hao", L"\u53f7"},
        {"jiao", L"\u89c9"}, {"jue", L"\u89c9"}, {"yue", L"\u4e50"}, {"shui", L"\u8c01"},
        {"shui", L"\u6c34"}, {"luo", L"\u843d"},
    };
    int polyOk = 0, polyN = 0;
    for (int i = 0; i < (int)(sizeof(POLY) / sizeof(POLY[0])); ++i) {
        std::vector<std::wstring> c = py::CollectCandidates(eng, lex, POLY[i].in, MAXTOTAL);
        int rank = -1;
        for (size_t k = 0; k < c.size(); ++k) if (c[k] == POLY[i].ch) { rank = (int)k + 1; break; }
        ++polyN;
        if (rank > 0) ++polyOk;
        printf("  %-8s -> %-4s rank=%d %s\n", POLY[i].in, W2A(POLY[i].ch).c_str(), rank,
               rank > 0 ? (rank <= PER ? "PASS" : "PASS(需翻页)") : "FAIL");
    }
    printf("  多音字探针：%d/%d\n", polyOk, polyN);

    // 连打分步选择（2026-09-25 P0）：多音节串必须同时给"前缀单字/短词"（只上屏前半段，剩余继续打）
    printf("\n=== 连打分步选择（前缀单字/短词）===\n");
    {
        struct { const char* in; const wchar_t* want; const char* remain; } STEP[] = {
            { "tamingtian",   L"\u4ed6",     "ming tian" },      // 首音节单字：他
            { "womenjintian", L"\u6211",     "men jin tian" },   // 首音节单字：我
            { "womenjintian", L"\u6211\u4eec", "jin tian" },     // 前两音节短词：我们
        };
        int sOk = 0;
        const int sN = (int)(sizeof(STEP) / sizeof(STEP[0]));
        for (int i = 0; i < sN; ++i) {
            std::vector<std::string> py, rem;
            std::vector<std::wstring> c = py::CollectCandidatesEx(eng, lex, STEP[i].in, MAXTOTAL, &py, &rem);
            int pos = -1;
            for (size_t k = 0; k < c.size(); ++k)
                if (c[k] == STEP[i].want && rem[k] == STEP[i].remain) { pos = (int)k; break; }
            bool hit = (pos >= 0 && pos < PER * 2);  // 拍板每页 7 项后放宽到"前两页"：
                                                     // tamingtian->他 rank3、womenjintian->我们 rank5 仍首页；
                                                     // 我 rank8 -> 第 2 页第 1 项（上轮 9 项/页时在首页，已在报告记录）
            if (hit) ++sOk;
            printf("  %-14s %-6s -> rank=%-3d(第%d页,<=%d) remain=%-14s %s\n", STEP[i].in,
                   W2A(STEP[i].want).c_str(), pos + 1, pos / PER + 1, PER * 2, STEP[i].remain,
                   hit ? "PASS" : "FAIL");
        }
        // 分步续打：选"他"后组合串剩 mingtian -> 首选应为 明天
        {
            std::vector<std::string> py, rem;
            std::vector<std::wstring> c = py::CollectCandidatesEx(eng, lex, "mingtian", PER, &py, &rem);
            bool ok = (!c.empty() && c[0] == L"\u660e\u5929");
            if (ok) ++sOk;
            printf("  \u7eed\u6253 mingtian -> %s  %s\n", c.empty() ? "(none)" : W2A(c[0]).c_str(), ok ? "PASS" : "FAIL");
        }
        printf("  分步选择：%d/%d\n", sOk, sN + 1);
    }

    // 联想（③）：二元表 -> 下一词候选（上屏后立刻提示，Tab 上屏）
    printf("\n=== 联想基准（二元表 -> 下一词）===\n");
    {
        struct { const char* l; const wchar_t* want; } ASSOC[] = {
            { "ming tian", L"\u4e0b\u5348" },      // 明天 -> 下午
            { "wo men",    L"\u4e00\u8d77" },      // 我们 -> 一起
            { "gan xie",   L"\u652f\u6301" },      // 感谢 -> 支持
            { "qi dai",    L"\u56de\u590d" },      // 期待 -> 回复
        };
        int aOk = 0;
        const int aN = (int)(sizeof(ASSOC) / sizeof(ASSOC[0]));
        for (int i = 0; i < aN; ++i) {
            std::vector<std::string> syls;
            std::string cur, all(ASSOC[i].l);
            for (size_t k = 0; k <= all.size(); ++k) {
                if (k == all.size() || all[k] == ' ') { if (!cur.empty()) { syls.push_back(cur); cur.clear(); } }
                else cur += all[k];
            }
            std::vector<std::wstring> nw = lex.NextWords(syls, 3);
            bool hit = false;
            for (size_t k = 0; k < nw.size(); ++k) if (nw[k] == ASSOC[i].want) hit = true;
            if (hit) ++aOk;
            printf("  %-12s ->", ASSOC[i].l);
            for (size_t k = 0; k < nw.size(); ++k) printf(" %s", W2A(nw[k]).c_str());
            printf("   %s\n", hit ? "命中" : "未命中");
        }
        printf("  联想：%d/%d\n", aOk, aN);
    }

    // 中文标点映射（④）：TIP 与自测同源（PunctMap.h）
    printf("\n=== 中文标点映射（④）===\n");
    {
        struct { WPARAM vk; bool shift; const wchar_t* want; } PT[] = {
            { VK_OEM_COMMA,  false, L"\uff0c" },   // ，
            { VK_OEM_PERIOD, false, L"\u3002" },   // 。
            { VK_OEM_1,      false, L"\uff1b" },   // ；
            { VK_OEM_1,      true,  L"\uff1a" },   // ：
            { VK_OEM_2,      true,  L"\uff1f" },   // ？
            { VK_OEM_5,      false, L"\u3001" },   // 、（2026-09-26 对齐微软拼音）
            { VK_OEM_5,      true,  L"\u3001" },   // 、（Shift 无关：反斜杠两态都给顿号）
            { '1',           true,  L"\uff01" },   // ！
        };
        bool ok = true;
        const int pN = (int)(sizeof(PT) / sizeof(PT[0]));
        for (int i = 0; i < pN; ++i) {
            const wchar_t* got = py::CnPunct(PT[i].vk, PT[i].shift);
            if (got == nullptr || wcscmp(got, PT[i].want) != 0) { ok = false; printf("  [FAIL] vk=%u shift=%d\n", (unsigned)PT[i].vk, (int)PT[i].shift); }
        }
        if (py::CnPunct(VK_OEM_2, false) != nullptr) ok = false;    // 半角 "/" 不接管
        if (py::CnPunct('1', false) != nullptr) ok = false;         // 普通数字不接管
        if (!py::IsCnPunctVk(VK_OEM_COMMA, false) || !py::IsCnPunctVk(VK_OEM_7, false) ||
            !py::IsCnPunctVk(VK_OEM_5, false) ||
            py::IsCnPunctVk(VK_OEM_2, false) || !py::IsCnPunctVk(VK_OEM_2, true)) ok = false;
        bool q1 = false, q2 = false;
        const wchar_t* a = py::CnQuote(false, &q1);
        const wchar_t* b = py::CnQuote(false, &q1);
        const wchar_t* c = py::CnQuote(true, &q2);
        const wchar_t* d = py::CnQuote(true, &q2);
        bool quotes = (wcscmp(a, L"\u2018") == 0) && (wcscmp(b, L"\u2019") == 0) &&
                      (wcscmp(c, L"\u201c") == 0) && (wcscmp(d, L"\u201d") == 0);
        printf("  标点 %d/%d 项 + 引号成对 %s -> %s\n", pN, pN, quotes ? "OK" : "NG", ok ? "PASS" : "FAIL");
    }

    printf("\n=== 用户自造词/记忆词库（User Lexicon）置顶与学习自测 ===\n");
    {
        std::string testUw = "test_user_words_tmp.tsv";
        remove(testUw.c_str());
        std::string j = testUw + "." + std::to_string((unsigned long)GetCurrentProcessId()) + ".journal";
        remove(j.c_str());

        // 使用干净的词库实例测试新词学习（隔离运行期积累）
        py::Lexicon lexClean;
        lexClean.Load("tip_lex.dat");

        // 1. 验证学习前：fanzhongli 首选不是 "反重力"
        std::vector<std::wstring> before = py::CollectCandidates(eng, lexClean, "fanzhongli", 5);
        bool beforeNotTop = before.empty() || before[0] != L"反重力";

        // 2. 学习新词：fan zhong li -> 反重力
        lexClean.LearnWord("fan zhong li", L"反重力");

        // 3. 验证学习后：fanzhongli 首选立即置顶为 "反重力"
        std::vector<std::wstring> after = py::CollectCandidates(eng, lexClean, "fanzhongli", 5);
        bool afterTop = !after.empty() && after[0] == L"反重力";
        printf("  [1] 学习新词并首选置顶（fanzhongli -> %s） -> %s\n",
               W2A(after.empty() ? L"" : after[0]).c_str(), (beforeNotTop && afterTop) ? "PASS" : "FAIL");

        // 4. 落盘保存并加载到新实例验证
        bool saveOk = lexClean.SaveUserWords(testUw);
        py::Lexicon lex2;
        lex2.Load("tip_lex.dat");
        bool loadOk = lex2.LoadUserWords(testUw);
        std::vector<std::wstring> afterReload = py::CollectCandidates(eng, lex2, "fanzhongli", 5);
        bool reloadTop = !afterReload.empty() && afterReload[0] == L"反重力";
        printf("  [2] 用户词库原子落盘与重新加载（首选保持置顶） -> %s\n",
               (saveOk && loadOk && reloadTop) ? "PASS" : "FAIL");

        // 5. 验证前缀候选：fanzhongliya 前缀切出 "反重力"
        std::vector<std::string> pys, remains;
        std::vector<std::wstring> candsPre = py::CollectCandidatesEx(eng, lex2, "fanzhongliya", 9, &pys, &remains);
        bool preFound = false;
        for (size_t k = 0; k < candsPre.size(); ++k) {
            if (candsPre[k] == L"反重力" && remains[k] == "ya") { preFound = true; break; }
        }
        printf("  [3] 用户词长拼音前缀切分（fanzhongliya -> 反重力 + 剩余ya） -> %s\n",
               preFound ? "PASS" : "FAIL");

        // 清理测试文件与内存
        lex.ClearUserWords();
        remove(testUw.c_str());
        remove((testUw + ".tmp").c_str());
        remove(j.c_str());
    }

    printf("\n=== 二阶段：二元转移概率（Bigram）与容量衰减自测 ===\n");
    {
        // 1. 二元转移得分验证
        int bg1 = lex.BigramScore("wo men", "yi qi");
        int bg2 = lex.BigramScore("gan xie", "zhi chi");
        printf("  [1] 二元转移索引打分（wo men -> yi qi: %d, gan xie -> zhi chi: %d） -> %s\n",
               bg1, bg2, (bg1 > 0 && bg2 > 0) ? "PASS" : "FAIL");

        // 2. 上下文二元强化重排验证（Context-Aware Bigram Reranking）
        std::vector<std::wstring> candsCtx = py::CollectCandidatesEx(eng, lex, "yiqi", 5, nullptr, nullptr, "wo men");
        bool ctxTop = !candsCtx.empty() && candsCtx[0] == L"一起";
        printf("  [2] 上下文强化（上文 'wo men' + 输入 'yiqi' -> 首选置顶 %s） -> %s\n",
               W2A(candsCtx.empty() ? L"" : candsCtx[0]).c_str(), ctxTop ? "PASS" : "FAIL");

        // 3. 用户词库容量保护与老旧低频词衰减淘汰（PruneUserWords）
        lex.ClearUserWords();
        for (int i = 0; i < 20; ++i) {
            char pyBuf[32];
            sprintf_s(pyBuf, "ci %d", i);
            wchar_t wBuf[32];
            swprintf_s(wBuf, L"词%d", i);
            lex.LearnWord(pyBuf, wBuf);
        }
        size_t cntBefore = lex.UserWordCount();
        lex.PruneUserWords(60.0, 10); // 截断到 10 条
        size_t cntAfter = lex.UserWordCount();
        printf("  [3] 用户词库容量上限淘汰截断（%zu 条 -> %zu 条，上限 10） -> %s\n",
               cntBefore, cntAfter, (cntBefore >= 20 && cntAfter == 10) ? "PASS" : "FAIL");
        lex.ClearUserWords();
    }

    printf("\n=== 三阶段：v 模式数字转换与计算器（V-Mode）自测 ===\n");
    {
        // 1. 人民币大写与小数转换 (v1234.5)
        std::vector<std::wstring> candsRmb = py::CollectCandidatesEx(eng, lex, "v1234.5", 9);
        bool rmbFound = false;
        bool lowerFound = false;
        for (const auto& c : candsRmb) {
            if (c.find(L"壹仟贰佰叁拾肆元伍角整") != std::wstring::npos) rmbFound = true;
            if (c.find(L"一千二百三十四点五") != std::wstring::npos) lowerFound = true;
        }
        printf("  [1] 人民币金额大写与中文小数（v1234.5 -> 壹仟贰佰叁拾肆元伍角整 / 一千二百三十四点五） -> %s\n",
               (rmbFound && lowerFound) ? "PASS" : "FAIL");

        // 2. 年份与序号数字转换 (v2026)
        std::vector<std::wstring> candsYear = py::CollectCandidatesEx(eng, lex, "v2026", 9);
        bool yearFound = false;
        for (const auto& c : candsYear) {
            if (c.find(L"二〇二六年") != std::wstring::npos) yearFound = true;
        }
        printf("  [2] 年份读法转换（v2026 -> 二〇二六年） -> %s\n",
               yearFound ? "PASS" : "FAIL");

        // 3. 简易四则运算计算器 (v1+2*3)
        std::vector<std::wstring> candsMath = py::CollectCandidatesEx(eng, lex, "v1+2*3", 9);
        bool mathFound = false;
        for (const auto& c : candsMath) {
            if (c == L"7" || c.find(L"=7") != std::wstring::npos) mathFound = true;
        }
        printf("  [3] 算式四则运算（v1+2*3 -> 7 / 1+2*3=7） -> %s\n",
               mathFound ? "PASS" : "FAIL");
    }

    printf("\n=== 三阶段：用户二元词对自学习（Dynamic Bigram Learning）自测 ===\n");
    {
        std::string testBg = "test_user_bigrams_tmp.tsv";
        remove(testBg.c_str());
        std::string jBg = testBg + "." + std::to_string((unsigned long)GetCurrentProcessId()) + ".journal";
        remove(jBg.c_str());

        // 清理当前状态
        lex.ClearUserBigrams();

        // 1. 学习前分数与联想
        int scoreBefore = lex.BigramScore("yuan shen", "qi dong");
        std::vector<std::wstring> nextBefore = lex.NextWords("yuan shen");
        bool beforeNotHas = true;
        for (const auto& w : nextBefore) {
            if (w == L"启动") { beforeNotHas = false; break; }
        }

        // 2. 动态学习二元关系：yuan shen -> qi dong (启动)
        lex.LearnBigram("yuan shen", "qi dong", L"启动");

        // 3. 验证学习后打分提权与 NextWords 联想推荐
        int scoreAfter = lex.BigramScore("yuan shen", "qi dong");
        std::vector<std::wstring> nextAfter = lex.NextWords("yuan shen");
        bool afterHas = false;
        if (!nextAfter.empty() && nextAfter[0] == L"启动") afterHas = true;
        printf("  [1] 动态二元学习与联想提权（yuan shen -> 启动：分值 %d -> %d，首位联想 %s） -> %s\n",
               scoreBefore, scoreAfter, W2A(nextAfter.empty() ? L"" : nextAfter[0]).c_str(),
               (scoreAfter > scoreBefore && afterHas) ? "PASS" : "FAIL");

        // 4. 落盘保存并原子重载
        bool saveOk = lex.SaveUserBigrams(testBg);
        py::Lexicon lexBg2;
        lexBg2.Load("tip_lex.dat");
        bool loadOk = lexBg2.LoadUserBigrams(testBg);
        int scoreReload = lexBg2.BigramScore("yuan shen", "qi dong");
        std::vector<std::wstring> nextReload = lexBg2.NextWords("yuan shen");
        bool reloadHas = (!nextReload.empty() && nextReload[0] == L"启动");
        printf("  [2] 二元词对原子落盘与重新加载（分值 %d） -> %s\n",
               scoreReload, (saveOk && loadOk && reloadHas) ? "PASS" : "FAIL");

        // 5. 衰减与容量保护截断
        for (int i = 0; i < 20; ++i) {
            char py1[32], py2[32];
            sprintf_s(py1, "a %d", i);
            sprintf_s(py2, "b %d", i);
            wchar_t w2[32];
            swprintf_s(w2, L"词%d", i);
            lex.LearnBigram(py1, py2, w2);
        }
        size_t bgCntBefore = lex.UserBigramCount();
        lex.PruneUserBigrams(60.0, 10);
        size_t bgCntAfter = lex.UserBigramCount();
        printf("  [3] 二元词对容量截断衰减保护（%zu 条 -> %zu 条，上限 10） -> %s\n",
               bgCntBefore, bgCntAfter, (bgCntBefore >= 20 && bgCntAfter == 10) ? "PASS" : "FAIL");

        // 清理测试产物
        lex.ClearUserBigrams();
        remove(testBg.c_str());
        remove((testBg + ".tmp").c_str());
        remove(jBg.c_str());
    }

    printf("\n=== 微软体验全面对齐自测（常用口语与核心词置顶） ===\n");
    {
        // 1. wudile 首选验证
        std::vector<std::wstring> c1 = py::CollectCandidates(eng, lex, "wudile", 3);
        bool ok1 = !c1.empty() && c1[0] == L"无敌了";
        // 2. wu'di'le 带单引号隔音符输入首选验证
        std::vector<std::wstring> c2 = py::CollectCandidates(eng, lex, "wu'di'le", 3);
        bool ok2 = !c2.empty() && c2[0] == L"无敌了";
        // 3. wudi 首选验证
        std::vector<std::wstring> c3 = py::CollectCandidates(eng, lex, "wudi", 3);
        bool ok3 = !c3.empty() && c3[0] == L"无敌";
        printf("  [1] 常用口语短语置顶（wudile -> %s） -> %s\n",
               W2A(c1.empty() ? L"" : c1[0]).c_str(), ok1 ? "PASS" : "FAIL");
        printf("  [2] 带隔音符精确输入（wu'di'le -> %s） -> %s\n",
               W2A(c2.empty() ? L"" : c2[0]).c_str(), ok2 ? "PASS" : "FAIL");
        printf("  [3] 常用词首选（wudi -> %s） -> %s\n",
               W2A(c3.empty() ? L"" : c3[0]).c_str(), ok3 ? "PASS" : "FAIL");
    }

    printf("\n=== 微软体验全面对齐自测（单字母声母黄金首选与简拼联动记忆蒸馏） ===\n");
    {
        // 1. 单字母声母黄金首选验证（开箱即用体验）
        std::vector<std::wstring> cl = py::CollectCandidates(eng, lex, "l", 3);
        bool okl = !cl.empty() && cl[0] == L"了";
        std::vector<std::wstring> cd = py::CollectCandidates(eng, lex, "d", 3);
        bool okd = !cd.empty() && cd[0] == L"的";
        std::vector<std::wstring> cw = py::CollectCandidates(eng, lex, "w", 3);
        bool okw = !cw.empty() && cw[0] == L"我";
        printf("  [1] 单声母黄金首选（l -> %s, d -> %s, w -> %s） -> %s\n",
               W2A(cl.empty() ? L"" : cl[0]).c_str(),
               W2A(cd.empty() ? L"" : cd[0]).c_str(),
               W2A(cw.empty() ? L"" : cw[0]).c_str(),
               (okl && okd && okw) ? "PASS" : "FAIL");

        // 2. 全拼联动简拼记忆自学习（打 xiongdimen 选"兄弟们"，打 xdm 首选出"兄弟们"）
        lex.ClearUserWords();
        lex.LearnWord("xiong di men", L"兄弟们");
        std::vector<std::wstring> cxdm = py::CollectCandidates(eng, lex, "xdm", 3);
        bool okxdm = !cxdm.empty() && cxdm[0] == L"兄弟们";
        printf("  [2] 全拼上屏联动简拼记忆（Learn 'xiong di men' -> '兄弟们' 后输入 'xdm' 首选 %s） -> %s\n",
               W2A(cxdm.empty() ? L"" : cxdm[0]).c_str(), okxdm ? "PASS" : "FAIL");

        // 3. 完整声母简拼联动（打 fanzhongli 选"反重力"，打 fzl 首选出"反重力"）
        lex.LearnWord("fan zhong li", L"反重力");
        std::vector<std::wstring> cfzl = py::CollectCandidates(eng, lex, "fzl", 3);
        bool okfzl = !cfzl.empty() && cfzl[0] == L"反重力";
        printf("  [3] 多音节简拼联动（Learn 'fan zhong li' -> '反重力' 后输入 'fzl' 首选 %s） -> %s\n",
               W2A(cfzl.empty() ? L"" : cfzl[0]).c_str(), okfzl ? "PASS" : "FAIL");

        // 4. 单声母偏好动态自学习与覆盖（用户打 l 选了"来"，随后输入 l 首选变为"来"）
        lex.LearnInitialChar('l', L"来");
        std::vector<std::wstring> cl_lai = py::CollectCandidates(eng, lex, "l", 3);
        bool okl_lai = !cl_lai.empty() && cl_lai[0] == L"来";
        // 随后用户又多次选择"了"，偏好重新覆盖为"了"
        lex.LearnInitialChar('l', L"了");
        lex.LearnInitialChar('l', L"了");
        std::vector<std::wstring> cl_le = py::CollectCandidates(eng, lex, "l", 3);
        bool okl_le = !cl_le.empty() && cl_le[0] == L"了";
        printf("  [4] 单字母偏好动态自学习（l -> 来：%s，再加频 -> 了：%s） -> %s\n",
               W2A(cl_lai.empty() ? L"" : cl_lai[0]).c_str(),
               W2A(cl_le.empty() ? L"" : cl_le[0]).c_str(),
               (okl_lai && okl_le) ? "PASS" : "FAIL");

        // 5. 单字母连续按键稳态测试（连续打 16 次 l + 空格上屏，断言全部稳定为"了"，绝不漂移为"里"）
        std::string prevPy = "";
        std::string seqL = "";
        bool seqOk = true;
        for (int i = 0; i < 16; ++i) {
            std::vector<std::string> outPy;
            std::vector<std::wstring> cl_seq = py::CollectCandidatesEx(eng, lex, "l", 3, &outPy, nullptr, prevPy);
            if (cl_seq.empty() || cl_seq[0] != L"了") seqOk = false;
            seqL += W2A(cl_seq.empty() ? L"?" : cl_seq[0]);
            prevPy = outPy.empty() ? "l" : outPy[0];
        }
        printf("  [5] 连续按 l 稳态首选（16 次结果：%s） -> %s\n",
               seqL.c_str(), seqOk ? "PASS" : "FAIL");

        // 清理测试词库
        lex.ClearUserWords();
    }

    printf("\n=== 长句不回落全拼音与打字极速跟手回归测试 ===\n");
    {
        // 1. 用户反馈 17 音节长句: dazikadunwoqunimadeshabiwanyikasiwole
        std::string raw17 = "dazikadunwoqunimadeshabiwanyikasiwole";
        std::vector<py::NCand> r17 = eng.Correct(raw17, 5);
        bool hasParsedSyl17 = !r17.empty() && r17[0].pinyin.find(' ') != std::string::npos;
        std::vector<std::wstring> cands17 = py::CollectCandidates(eng, lex, raw17, 5);
        bool notEnglish17 = !cands17.empty() && cands17[0] != L"dazikadunwoqunimadeshabiwanyikasiwole";
        bool ok17 = hasParsedSyl17 && notEnglish17;
        printf("  [1] 17音节长句整句输出（%s -> 首选: %s） -> %s\n",
               raw17.c_str(), W2A(cands17.empty() ? L"" : cands17[0]).c_str(), ok17 ? "PASS" : "FAIL");

        // 2. 25 音节超极限长句不回落英文
        std::string raw25 = "wobuzhidaonishuoshenmeanyidingyaobadazikadunhequanpinyindewentigeijiejuele";
        std::vector<std::wstring> cands25 = py::CollectCandidates(eng, lex, raw25, 5);
        bool notEnglish25 = !cands25.empty() && cands25[0] != std::wstring(raw25.begin(), raw25.end());
        printf("  [2] 25音节极限整句输出（首选: %s） -> %s\n",
               W2A(cands25.empty() ? L"" : cands25[0]).c_str(), notEnglish25 ? "PASS" : "FAIL");

        // 3. 高速打字耗时测试（连续 100 次长短句模拟真实按键解析）
        LARGE_INTEGER t0, t1, freq;
        QueryPerformanceFrequency(&freq);
        QueryPerformanceCounter(&t0);
        int testCount = 100;
        for (int i = 0; i < testCount; ++i) {
            std::string sub = raw17.substr(0, 1 + (i % (int)raw17.size()));
            py::CollectCandidates(eng, lex, sub, 7);
        }
        QueryPerformanceCounter(&t1);
        double totalMs = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)freq.QuadPart;
        double avgMs = totalMs / (double)testCount;
        bool speedOk = (avgMs < 5.0); // 严格要求单键平均耗时 < 5.0ms（远超 144Hz 刷新率一帧 6.9ms，极限跟手）
        printf("  [3] 高速击键模拟测试（100次长短句击键总耗时: %.2f ms, 单次均耗时: %.3f ms） -> %s\n",
               totalMs, avgMs, speedOk ? "PASS" : "FAIL");
    }

    printf("\n=== 微软默认输入法对齐：打英文单词出现智能选项全面自测 ===\n");
    {
        // 1. 纯英文单词输入（无强中文词）：英文直接置顶为第 1 位首选，空格直接上屏英文
        std::vector<std::wstring> cHello = py::CollectCandidates(eng, lex, "hello", 5);
        bool okHello = (cHello.size() >= 2 && cHello[0] == L"hello" && cHello[1] == L"Hello");
        printf("  [1] 纯英文单词输入置顶（hello -> 1.%s, 2.%s） -> %s\n",
               cHello.empty() ? "(none)" : W2A(cHello[0]).c_str(),
               cHello.size() < 2 ? "(none)" : W2A(cHello[1]).c_str(),
               okHello ? "PASS" : "FAIL");

        std::vector<std::wstring> cGithub = py::CollectCandidates(eng, lex, "github", 5);
        bool okGithub = (!cGithub.empty() && cGithub[0] == L"github");
        printf("  [2] 计算机科技高频词置顶（github -> 1.%s） -> %s\n",
               cGithub.empty() ? "(none)" : W2A(cGithub[0]).c_str(), okGithub ? "PASS" : "FAIL");

        // 2. 首字母大写输入：优先保持首字母大写
        std::vector<std::wstring> cCap = py::CollectCandidates(eng, lex, "Hello", 5);
        bool okCap = (!cCap.empty() && cCap[0] == L"Hello");
        printf("  [3] 首字母大写输入保真（Hello -> 1.%s） -> %s\n",
               cCap.empty() ? "(none)" : W2A(cCap[0]).c_str(), okCap ? "PASS" : "FAIL");

        // 3. 中英重合词：保留第 1 位核心中文词（空格上屏中文），第 2~3 位紧跟英文单词（数字键 2/3 上屏英文）
        std::vector<std::wstring> cCan = py::CollectCandidates(eng, lex, "can", 5);
        bool okCan = (!cCan.empty() && cCan[0] != L"can" && cCan.size() >= 2 &&
                      (cCan[1] == L"can" || (cCan.size() >= 3 && cCan[2] == L"can")));
        printf("  [4] 中英重合词智能排序（can -> 1.%s, 2.%s, 3.%s） -> %s\n",
               cCan.empty() ? "(none)" : W2A(cCan[0]).c_str(),
               cCan.size() < 2 ? "(none)" : W2A(cCan[1]).c_str(),
               cCan.size() < 3 ? "(none)" : W2A(cCan[2]).c_str(),
               okCan ? "PASS" : "FAIL");

        std::vector<std::wstring> cWomen = py::CollectCandidates(eng, lex, "women", 5);
        bool okWomen = (!cWomen.empty() && cWomen[0] == L"\u6211\u4eec" && cWomen.size() >= 2 &&
                        (cWomen[1] == L"women" || (cWomen.size() >= 3 && cWomen[2] == L"women")));
        printf("  [5] 多音节中英重合词（women -> 1.%s, 2.%s） -> %s\n",
               cWomen.empty() ? "(none)" : W2A(cWomen[0]).c_str(),
               cWomen.size() < 2 ? "(none)" : W2A(cWomen[1]).c_str(),
               okWomen ? "PASS" : "FAIL");

        // 4. 英文前缀补全联想（gith -> github, windo -> windows, pyth -> python）
        std::vector<std::wstring> cGith = py::CollectCandidates(eng, lex, "gith", 5);
        bool okGith = (!cGith.empty() && cGith[0] == L"github");
        printf("  [6] 英文前缀智能补全（gith -> 1.%s） -> %s\n",
               cGith.empty() ? "(none)" : W2A(cGith[0]).c_str(), okGith ? "PASS" : "FAIL");

        std::vector<std::wstring> cWindo = py::CollectCandidates(eng, lex, "windo", 5);
        bool okWindo = (!cWindo.empty() && (cWindo[0] == L"windows" || cWindo[0] == L"window"));
        printf("  [7] 英文前缀智能补全（windo -> 1.%s） -> %s\n",
               cWindo.empty() ? "(none)" : W2A(cWindo[0]).c_str(), okWindo ? "PASS" : "FAIL");

        // 5. 验收图 1：非英文单词的中文简拼绝不出英文原串选项（zgxm 必须为汉字，候选无 zgxm 英文选项）
        std::vector<std::wstring> cZgxm = py::CollectCandidates(eng, lex, "zgxm", 10);
        bool hasZgxmEng = false;
        for (const auto& w : cZgxm) if (w == L"zgxm" || w == L"Zgxm") hasZgxmEng = true;
        bool okZgxm = (!cZgxm.empty() && !hasZgxmEng);
        printf("  [8] 图1验收：简拼严禁英文原串污染（zgxm -> 首选:%s, 无英文原串） -> %s\n",
               cZgxm.empty() ? "(none)" : W2A(cZgxm[0]).c_str(), okZgxm ? "PASS" : "FAIL");

        // 6. 验收图 2：长全拼绝不出英文原串选项（zhengshangqu 必须为汉字，候选无 zhengshangqu 英文选项）
        std::vector<std::wstring> cZsq = py::CollectCandidates(eng, lex, "zhengshangqu", 14);
        bool hasZsqEng = false;
        bool hasZsqZheng = false;
        for (const auto& w : cZsq) {
            if (w == L"zhengshangqu" || w == L"Zhengshangqu") hasZsqEng = true;
            if (w == L"\u6574") hasZsqZheng = true; // "整"
        }
        bool okZsq = (!cZsq.empty() && cZsq[0] == L"\u6b63\u4e0a\u53bb" && !hasZsqEng && hasZsqZheng);
        printf("  [9] 图2验收：全拼严禁英文原串且单字含整（zhengshangqu -> 首选:%s, 含整:%d） -> %s\n",
               cZsq.empty() ? "(none)" : W2A(cZsq[0]).c_str(), hasZsqZheng ? 1 : 0, okZsq ? "PASS" : "FAIL");

        // 7. 验收图 3：单字常用字校准（zheng 候选列表中高频字"整"排名超越生僻字"怔"）
        std::vector<std::wstring> cZheng = py::CollectCandidates(eng, lex, "zheng", 10);
        int rankZheng = -1, rankZhengPi = -1;
        for (size_t i = 0; i < cZheng.size(); ++i) {
            if (cZheng[i] == L"\u6574" && rankZheng < 0) rankZheng = (int)i + 1;       // "整"
            if (cZheng[i] == L"\u6014" && rankZhengPi < 0) rankZhengPi = (int)i + 1; // "怔"
        }
        bool okZhengRank = (rankZheng > 0 && (rankZhengPi < 0 || rankZheng < rankZhengPi));
        printf("  [10] 图3验收：常用字整超越生僻字怔（zheng -> 整第%d位, 怔第%d位） -> %s\n",
               rankZheng, rankZhengPi, okZhengRank ? "PASS" : "FAIL");

        // 8. 英文单词核心用例：savage 输入置顶与大写保真（对齐 Windows 默认输入法）
        std::vector<std::wstring> cSavage = py::CollectCandidates(eng, lex, "savage", 5);
        bool okSavage = (cSavage.size() >= 2 && cSavage[0] == L"savage" && cSavage[1] == L"Savage");
        std::vector<std::wstring> cSavageCap = py::CollectCandidates(eng, lex, "Savage", 5);
        bool okSavageCap = (!cSavageCap.empty() && cSavageCap[0] == L"Savage");
        printf("  [11] 权威英文单词输入置顶与大小写（savage -> 1.%s, 2.%s; Savage -> 1.%s） -> %s\n",
               cSavage.empty() ? "(none)" : W2A(cSavage[0]).c_str(),
               cSavage.size() < 2 ? "(none)" : W2A(cSavage[1]).c_str(),
               cSavageCap.empty() ? "(none)" : W2A(cSavageCap[0]).c_str(),
               (okSavage && okSavageCap) ? "PASS" : "FAIL");
    }

    size_t rssEnd = RssBytes();
    printf("\n[mem] RSS final=%.1fMB (before=%.1fMB, afterLoad=%.1fMB)\n",
           rssEnd / 1e6, rss0 / 1e6, rss1 / 1e6);
    printf("[selfcheck] jt=%s nh=%s long=%s\n",
           W2A(py::CollectCandidates(eng, lex, "jt", 3).empty() ? L"" : py::CollectCandidates(eng, lex, "jt", 3)[0]).c_str(),
           W2A(py::CollectCandidates(eng, lex, "nh", 3).empty() ? L"" : py::CollectCandidates(eng, lex, "nh", 3)[0]).c_str(),
           W2A(py::CollectCandidates(eng, lex, "zhonghuarenmingongheguo", 3).empty() ? L"" : py::CollectCandidates(eng, lex, "zhonghuarenmingongheguo", 3)[0]).c_str());

    return 0;
}

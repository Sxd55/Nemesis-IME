// 阶段二 Route B+ 混合引擎回归：Windows 转换 + 本地离线引擎融合、隔离桌面补位、
// 中英混输与 VMode 实用增强。只使用合成输入，不读写任何真实个人学习表。
// 以 /DMNEMOSYNE_TEST_FORCE_LOCAL 编译时模拟 CoreUI 不可用（0x87B20809），验证本地补位。
#include "../WindowsPinyin.h"
#include "../VMode.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int checks = 0;
static void Check(bool ok, const char* name) {
    if (!ok) { std::printf("FAIL %s\n", name); std::fflush(stdout); std::abort(); }
    ++checks; std::printf("PASS %s\n", name);
}
static size_t Index(const std::vector<winpinyin::Candidate>& rows, const std::wstring& text) {
    for (size_t i = 0; i < rows.size(); ++i) if (rows[i].text == text) return i;
    return SIZE_MAX;
}
static bool Contains(const std::vector<std::wstring>& rows, const std::wstring& text) {
    return std::find(rows.begin(), rows.end(), text) != rows.end();
}
static bool ExactBoundaries(const std::string& raw, const winpinyin::Result& r) {
    for (const auto& c : r.candidates) {
        if (c.consumed > raw.size()) return false;
        if (raw.substr(c.consumed) != c.remaining) return false;
    }
    return true;
}

int wmain() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    Check(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)), "test caller is TSF-style STA");
    LONG references = 0;
    {
        winpinyin::Converter converter(&references);
        // 本地词库在独立线程后台加载（含 CRC/结构/抽样校验）；Windows 可用时不等待它。
        // 先触发工作线程并测量就绪时间，再测补位与回退。
        const auto warmStart = std::chrono::steady_clock::now();
        auto warm = converter.Query("ni", 105, 1000);
        double readyMs = -1;
        for (int i = 0; i < 100; ++i) {
            converter.ClearCache();
            auto probe = converter.Query("feiduichengjiami", 105, 1000);
            const bool localSeen = std::any_of(probe.candidates.begin(), probe.candidates.end(),
                [](const winpinyin::Candidate& c){ return c.source == winpinyin::Candidate::Source::LocalHybrid; });
            if (localSeen) { readyMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - warmStart).count(); break; }
            Sleep(100);
        }
        std::printf("DIAG warm status=0x%08X local engine ready after %.0fms (ASan build)\n", (unsigned)warm.status, readyMs);
        Check(readyMs >= 0, "local engine finishes background loading");
        converter.ClearCache();
        auto first = converter.Query("nihao", 105, 1000);
        std::printf("DIAG nihao status=0x%08X windows=0x%08X hybridFallback=%d desktopUsed=%d providerMs=%.2f\n",
            (unsigned)first.status, (unsigned)first.windowsStatus, first.hybridFallback ? 1 : 0,
            first.desktopUsed ? 1 : 0, first.providerMs);
        Check(SUCCEEDED(first.status) && !first.candidates.empty() && first.candidates[0].text == L"你好",
              "nihao -> 你好 leads in either Windows or local-fallback mode");
        Check(ExactBoundaries("nihao", first), "every candidate keeps exact raw consumption");
#if defined(MNEMOSYNE_TEST_FORCE_LOCAL)
        Check(first.hybridFallback && first.windowsStatus == (HRESULT)0x87B20809L &&
              first.candidates[0].source == winpinyin::Candidate::Source::LocalHybrid,
              "CoreUI failure falls back to local engine with S_OK instead of an error");
#else
        if (!first.hybridFallback)
            Check(first.candidates[0].source == winpinyin::Candidate::Source::WindowsConversion,
                  "Windows conversion keeps the leading slot when available");
#endif
        // 本地补位在 Windows 成功时永不抢首选：本地候选只能位于 Windows 完整候选之后
        if (!first.hybridFallback) {
            bool order = true, seenLocal = false;
            for (const auto& c : first.candidates) {
                if (!c.remaining.empty()) break;
                if (c.source == winpinyin::Candidate::Source::LocalHybrid) seenLocal = true;
                else if (seenLocal && c.source == winpinyin::Candidate::Source::WindowsConversion) order = false;
            }
            Check(order, "local supplements never precede Windows complete conversions");
        }

        auto sentence = converter.Query("woshizhongguoren");
        Check(SUCCEEDED(sentence.status) && Index(sentence.candidates, L"我是中国人") < 3,
              "full-pinyin sentence resolves within first three");
        Check(ExactBoundaries("woshizhongguoren", sentence), "sentence boundaries exact");
        auto abbreviation = converter.Query("bjdx");
        Check(SUCCEEDED(abbreviation.status) && Index(abbreviation.candidates, L"北京大学") < 3,
              "abbreviation bjdx -> 北京大学 within first three");
        auto domain = converter.Query("feiduichengjiami");
        Check(SUCCEEDED(domain.status) && Index(domain.candidates, L"非对称加密") < 3,
              "technical phrase 非对称加密 within first three");
        auto zk = converter.Query("lingzhishizhengming");
        Check(SUCCEEDED(zk.status) && Index(zk.candidates, L"零知识证明") < 5,
              "technical phrase 零知识证明 within first five");
        auto prefix = converter.Query("shurufazhendehenhaoyong");
        Check(SUCCEEDED(prefix.status) && Index(prefix.candidates, L"输入法真的很好用") < 3,
              "long sentence within first three");
        Check(ExactBoundaries("shurufazhendehenhaoyong", prefix), "long sentence prefix boundaries exact");
        bool completeFirst = true, seenPrefix = false;
        for (const auto& c : prefix.candidates) {
            if (!c.remaining.empty()) seenPrefix = true;
            else if (seenPrefix) completeFirst = false;
        }
        Check(completeFirst, "complete conversions precede prefixes in fused list");

        auto english = converter.Query("hello");
        Check(SUCCEEDED(english.status) && !english.candidates.empty() && english.candidates[0].text == L"hello" &&
              english.candidates[0].source == winpinyin::Candidate::Source::WindowsSpelling,
              "Windows spell checker keeps genuine English word first");
        auto shanghai = converter.Query("shanghai");
        Check(SUCCEEDED(shanghai.status) && shanghai.candidates[0].text == L"上海",
              "exact full pinyin keeps Chinese priority over English");

        // 中英混输：组合内大写字母开启英文片段
        auto mixed = converter.Query("dakaiVSCode");
        Check(SUCCEEDED(mixed.status) && mixed.candidates.size() >= 2 &&
              mixed.candidates[0].text == L"打开VSCode" && mixed.candidates[0].remaining.empty() &&
              mixed.candidates[0].consumed == 11 &&
              mixed.candidates[0].source == winpinyin::Candidate::Source::MixedInput,
              "dakaiVSCode -> 打开VSCode consumes the whole composition");
        Check(mixed.candidates[1].text == L"dakaiVSCode", "literal mixed input is the second candidate");
        auto git = converter.Query("yongGit'guanli");
        Check(SUCCEEDED(git.status) && !git.candidates.empty() && git.candidates[0].text == L"用Git管理",
              "separator ends an English segment: yongGit'guanli -> 用Git管理");
        auto bug = converter.Query("xiugaiBug");
        Check(SUCCEEDED(bug.status) && !bug.candidates.empty() && bug.candidates[0].text == L"修改Bug",
              "xiugaiBug -> 修改Bug");

        auto cached = converter.Query("bjdx", 7);
        Check(cached.cacheHit && cached.providerMs == 0 && cached.candidates.size() <= 7,
              "repeat query is served from the two-second cache");

        // 逐键延迟：非缓存查询的墙钟时间（含跨线程等待）
        const char* inputs[] = {"zhongwen", "shuru", "jintian", "tianqi", "henhao", "women", "gongzuo",
            "xuexi", "diannao", "ruanjian", "kaifa", "ceshi", "wenjian", "baocun", "dakai", "guanbi",
            "shezhi", "xitong", "wangluo", "shuju", "fuwuqi", "yonghu", "mima", "denglu", "zhuce",
            "xiazai", "shangchuan", "sousuo", "bangzhu", "tuichu"};
        std::vector<double> times;
        for (const char* input : inputs) {
            const auto start = std::chrono::steady_clock::now();
            auto row = converter.Query(input);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            Check(SUCCEEDED(row.status) && !row.cacheHit && !row.candidates.empty(), "timed query succeeds without cache");
            times.push_back(ms);
        }
        std::sort(times.begin(), times.end());
        const double p50 = times[times.size() / 2], p95 = times[(size_t)(times.size() * 0.95)];
        std::printf("LATENCY p50=%.2fms p95=%.2fms max=%.2fms n=%zu\n", p50, p95, times.back(), times.size());
#if defined(MNEMOSYNE_TEST_FORCE_LOCAL)
        // ASan 构建较慢；目标是冷却期内不再为 CoreUI 付费，每键仍远低于 300ms 超时。
        Check(p95 < 60.0, "local fallback p95 stays well below the per-key budget under ASan");
#endif
    }
    Check(references == 0, "worker and local loader join before module lease is released");
    CoUninitialize();

    // VMode 实用增强（保持原有算式/金额/日期语义）
    auto hex = py::GetVModeCandidates("v0xff");
    Check(!hex.empty() && hex[0] == L"255" && Contains(hex, L"0b11111111"), "v0xff -> 255 and binary form");
    auto bin = py::GetVModeCandidates("v0b1010");
    Check(!bin.empty() && bin[0] == L"10" && Contains(bin, L"0xA"), "v0b1010 -> 10 and hex form");
    auto overflow = py::GetVModeCandidates("v0x1ffffffffffffffff");
    Check(!overflow.empty() && overflow[0] == L"0x1ffffffffffffffff", "oversized hex falls back to raw text only");
    auto percent = py::GetVModeCandidates("v200*15%");
    Check(percent.size() >= 2 && percent[0] == L"30" && percent[1] == L"200*15%=30", "v200*15% -> 30");
    auto half = py::GetVModeCandidates("v50%");
    Check(!half.empty() && half[0] == L"0.5", "v50% -> 0.5");
    auto modulo = py::GetVModeCandidates("v10%3");
    Check(!modulo.empty() && modulo[0] == L"1", "v10%3 keeps modulo semantics");
    auto celsius = py::GetVModeCandidates("v37c");
    Check(!celsius.empty() && celsius[0] == L"98.6°F", "v37c -> 98.6°F");
    auto fahrenheit = py::GetVModeCandidates("v100f");
    Check(!fahrenheit.empty() && fahrenheit[0] == L"37.7778°C", "v100f -> 37.7778°C");
    auto km = py::GetVModeCandidates("v10km");
    Check(!km.empty() && km[0] == L"6.2137英里", "v10km -> 6.2137英里");
    auto height = py::GetVModeCandidates("v180cm");
    Check(Contains(height, L"5英尺10.9英寸"), "v180cm -> 5英尺10.9英寸");
    auto plain = py::GetVModeCandidates("v255");
    Check(Contains(plain, L"0xFF") && plain.back() == L"255", "integer adds hex form and keeps raw fallback last");
    auto rmb = py::GetVModeCandidates("v2026");
    Check(!rmb.empty() && rmb[0] == L"贰仟零贰拾陆元整", "RMB uppercase remains first for integers");
    auto expr = py::GetVModeCandidates("v1+2*3");
    Check(expr.size() >= 2 && expr[0] == L"7" && expr[1] == L"1+2*3=7", "arithmetic precedence unchanged");
    auto rq = py::GetVModeCandidates("vrq");
    Check(rq.size() >= 4 && rq[1].size() == 10 && rq[1][4] == L'-', "date commands unchanged");

    std::printf("PASS %d phase2 hybrid checks\n", checks);
    return 0;
}

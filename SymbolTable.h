#pragma once
// SymbolTable.h - 动态时间日期、常用 Emoji 与特殊数学/工程符号表
// 纯本地生成，零网络依赖，与 TSF / test_engine 同源共享
#include <string>
#include <vector>
#include <ctime>
#include <unordered_map>

namespace py {

struct SymbolEntry {
    const char* py;       // 拼音简码或全拼
    const wchar_t* val;   // 符号或 Emoji 文本
};

// 高频常用 Emoji 与符号表
static const SymbolEntry kStaticSymbols[] = {
    // 常用表情 Emoji
    { "dianzan",   L"👍" },
    { "zan",       L"👍" },
    { "bishi",     L"👎" },
    { "cai",       L"👎" },
    { "kaixin",    L"😊" },
    { "xiao",      L"😄" },
    { "daxiao",    L"😂" },
    { "ku",        L"😭" },
    { "liulei",    L"😭" },
    { "aixin",     L"❤️" },
    { "xin",       L"❤️" },
    { "xingxing",  L"⭐" },
    { "huo",       L"🔥" },
    { "ok",        L"👌" },
    { "baoquan",   L"🙏" },
    { "guzhang",   L"👏" },
    { "shengqi",   L"😡" },
    { "wen",       L"❓" },
    { "tan",       L"❗" },
    { "fa",        L"💰" },
    { "qian",      L"💰" },
    { "zhadan",    L"💣" },
    { "taiyang",   L"☀️" },
    { "yueliang",  L"🌙" },
    { "qixiang",   L"⛅" },

    // 常用数学 / 工程 / 特殊符号
    { "dui",       L"√" },
    { "cuo",       L"×" },
    { "pi",        L"π" },
    { "sheshidu",  L"℃" },
    { "pingfang",  L"²" },
    { "lifang",    L"³" },
    { "shengfu",   L"±" },
    { "yueyu",     L"≈" },
    { "budeng",    L"≠" },
    { "xiaoyu",    L"≤" },
    { "dayu",      L"≥" },
    { "wuxian",    L"∞" },
    { "yinliang",  L"‰" },
    { "baifenhao", L"％" },
    { "sanjiao",   L"▲" },
    { "sanjiao",   L"△" },
    { "yuan",      L"●" },
    { "yuan",      L"○" },
    { "jiantou",   L"→" },
    { "jiantou",   L"←" },
    { "jiantou",   L"↑" },
    { "jiantou",   L"↓" },
    { "xinghao",   L"★" },
    { "xinghao",   L"☆" },
    { "ling",      L"〇" },
};
static const size_t kStaticSymbolCount = sizeof(kStaticSymbols) / sizeof(kStaticSymbols[0]);

// 动态时间、日期与星期生成
inline std::vector<std::wstring> GetDynamicTimeCandidates(const std::string& raw)
{
    std::vector<std::wstring> res;
    time_t now = time(nullptr);
    tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif

    int year = local.tm_year + 1900;
    int mon  = local.tm_mon + 1;
    int day  = local.tm_mday;
    int hour = local.tm_hour;
    int min  = local.tm_min;
    int sec  = local.tm_sec;
    int wday = local.tm_wday; // 0=Sunday

    // 日期候选：rq 或 date
    if (raw == "rq" || raw == "date") {
        wchar_t b1[64], b2[64], b3[64];
        swprintf_s(b1, L"%04d年%02d月%02d日", year, mon, day);
        swprintf_s(b2, L"%04d-%02d-%02d", year, mon, day);
        swprintf_s(b3, L"%04d/%02d/%02d", year, mon, day);
        res.push_back(b1);
        res.push_back(b2);
        res.push_back(b3);
    }
    // 时间候选：sj 或 time
    else if (raw == "sj" || raw == "time") {
        wchar_t b1[64], b2[64], b3[64];
        swprintf_s(b1, L"%02d:%02d", hour, min);
        swprintf_s(b2, L"%02d:%02d:%02d", hour, min, sec);
        swprintf_s(b3, L"%04d年%02d月%02d日 %02d:%02d:%02d", year, mon, day, hour, min, sec);
        res.push_back(b1);
        res.push_back(b2);
        res.push_back(b3);
    }
    // 星期候选：xq 或 week
    else if (raw == "xq" || raw == "week") {
        static const wchar_t* kWdaysCn[] = { L"星期日", L"星期一", L"星期二", L"星期三", L"星期四", L"星期五", L"星期六" };
        static const wchar_t* kZhouCn[]   = { L"周日",   L"周一",   L"周二",   L"周三",   L"周四",   L"周五",   L"周六" };
        if (wday >= 0 && wday <= 6) {
            res.push_back(kWdaysCn[wday]);
            res.push_back(kZhouCn[wday]);
        }
    }
    return res;
}

// 符号与 Emoji 候选获取
inline std::vector<std::wstring> GetSymbolCandidates(const std::string& raw)
{
    std::vector<std::wstring> res;
    for (size_t i = 0; i < kStaticSymbolCount; ++i) {
        if (raw == kStaticSymbols[i].py) {
            res.push_back(kStaticSymbols[i].val);
        }
    }
    return res;
}

} // namespace py

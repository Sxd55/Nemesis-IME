// VMode.h - 微软拼音对齐：v 模式高级数字转换、金额大写、带括号计算器与动态日期时间
#pragma once

#include <string>
#include <vector>
#include <sstream>
#include <iomanip>
#include <cmath>
#include <cctype>
#include <ctime>
#include <chrono>

namespace py {

namespace vmode_detail {

static const wchar_t* kDigitsLower[] = { L"零", L"一", L"二", L"三", L"四", L"五", L"六", L"七", L"八", L"九" };
static const wchar_t* kDigitsUpper[] = { L"零", L"壹", L"贰", L"叁", L"肆", L"伍", L"陆", L"柒", L"捌", L"玖" };
static const wchar_t* kUnitsLower[]  = { L"", L"十", L"百", L"千" };
static const wchar_t* kUnitsUpper[]  = { L"", L"拾", L"佰", L"仟" };
static const wchar_t* kSectionUnits[] = { L"", L"万", L"亿", L"万亿" };

// 4 位节转换 (0 ~ 9999)
inline std::wstring SectionToText(int num, bool upper) {
    if (num == 0) return L"";
    const wchar_t** digits = upper ? kDigitsUpper : kDigitsLower;
    const wchar_t** units  = upper ? kUnitsUpper : kUnitsLower;
    std::wstring res;
    int q = (num / 1000) % 10;
    int b = (num / 100) % 10;
    int s = (num / 10) % 10;
    int g = num % 10;

    bool zeroPending = false;
    // 千
    if (q > 0) {
        res += digits[q]; res += units[3];
    }
    // 百
    if (b > 0) {
        if (zeroPending) { res += digits[0]; zeroPending = false; }
        res += digits[b]; res += units[2];
    } else if (q > 0) {
        zeroPending = true;
    }
    // 十
    if (s > 0) {
        if (zeroPending) { res += digits[0]; zeroPending = false; }
        // 10 ~ 19: 如果是最高位且为小写，可以简写为 "十"
        if (!upper && s == 1 && q == 0 && b == 0) {
            res += units[1];
        } else {
            res += digits[s]; res += units[1];
        }
    } else if (q > 0 || b > 0) {
        zeroPending = true;
    }
    // 个
    if (g > 0) {
        if (zeroPending) { res += digits[0]; zeroPending = false; }
        res += digits[g];
    }
    return res;
}

// 整数转中文数字
inline std::wstring IntToChinese(long long val, bool upper) {
    if (val == 0) return upper ? L"零" : L"零";
    bool neg = val < 0;
    unsigned long long v = neg ? (unsigned long long)(-val) : (unsigned long long)val;

    std::wstring out;
    int secIdx = 0;
    bool needZero = false;

    while (v > 0) {
        int sec = (int)(v % 10000ULL);
        if (sec > 0) {
            std::wstring s = SectionToText(sec, upper);
            if (needZero && sec < 1000) {
                out = (upper ? L"零" : L"零") + out;
            }
            out = s + kSectionUnits[secIdx] + out;
            needZero = (sec < 1000);
        } else {
            if (!out.empty()) needZero = true;
        }
        v /= 10000ULL;
        secIdx++;
        if (secIdx >= 4) break;
    }
    if (neg) out = L"负" + out;
    return out;
}

// 人民币大写转换（如 1234.56 -> 壹仟贰佰叁拾肆元伍角陆分）
inline std::wstring ToRmbUpper(const std::string& numStr) {
    // 拆分整数与小数
    size_t dot = numStr.find('.');
    std::string intPart = (dot == std::string::npos) ? numStr : numStr.substr(0, dot);
    std::string decPart = (dot == std::string::npos) ? "" : numStr.substr(dot + 1);

    long long intVal = 0;
    try {
        if (!intPart.empty() && intPart != "-") intVal = std::stoll(intPart);
    } catch (...) { return L""; }

    int jiao = 0, fen = 0;
    if (decPart.size() >= 1 && isdigit((unsigned char)decPart[0])) jiao = decPart[0] - '0';
    if (decPart.size() >= 2 && isdigit((unsigned char)decPart[1])) fen = decPart[1] - '0';

    std::wstring res;
    if (intVal > 0) {
        res += IntToChinese(intVal, true) + L"元";
        if (jiao == 0 && fen == 0) {
            res += L"整";
        } else {
            if (jiao > 0) {
                res += kDigitsUpper[jiao];
                res += L"角";
            } else if (fen > 0) {
                res += L"零";
            }
            if (fen > 0) {
                res += kDigitsUpper[fen];
                res += L"分";
            } else if (jiao > 0) {
                res += L"整";
            }
        }
    } else {
        // 零元或纯小数
        if (jiao == 0 && fen == 0) {
            res = L"零元整";
        } else {
            if (jiao > 0) {
                res += kDigitsUpper[jiao];
                res += L"角";
            }
            if (fen > 0) {
                res += kDigitsUpper[fen];
                res += L"分";
            } else if (jiao > 0) {
                res += L"整";
            }
        }
    }
    return res;
}

// 普通中文小数转换（如 1234.56 -> 一千二百三十四点五六）
inline std::wstring ToChineseDecimal(const std::string& numStr, bool upper) {
    size_t dot = numStr.find('.');
    std::string intPart = (dot == std::string::npos) ? numStr : numStr.substr(0, dot);
    std::string decPart = (dot == std::string::npos) ? "" : numStr.substr(dot + 1);

    long long intVal = 0;
    try {
        if (!intPart.empty()) intVal = std::stoll(intPart);
    } catch (...) { return L""; }

    std::wstring res = IntToChinese(intVal, upper);
    if (!decPart.empty()) {
        res += L"点";
        const wchar_t** digits = upper ? kDigitsUpper : kDigitsLower;
        for (char c : decPart) {
            if (c >= '0' && c <= '9') {
                res += digits[c - '0'];
            }
        }
    }
    return res;
}

// 年份读法（如 2026 -> 二〇二六年）
inline std::wstring ToYearText(long long val) {
    if (val < 100 || val > 9999) return L"";
    static const wchar_t* kYearDigits[] = { L"〇", L"一", L"二", L"三", L"四", L"五", L"六", L"七", L"八", L"九" };
    std::string s = std::to_string(val);
    std::wstring res;
    for (char c : s) {
        if (c >= '0' && c <= '9') res += kYearDigits[c - '0'];
    }
    res += L"年";
    return res;
}

// 特殊数字符号（如 1~20 -> ①~⑳, ⒈~⒛）
inline std::vector<std::wstring> ToSpecialNumberForms(long long val) {
    std::vector<std::wstring> res;
    if (val >= 1 && val <= 20) {
        // ①: 0x2460 + val - 1
        wchar_t cCirc = (wchar_t)(0x2460 + (val - 1));
        res.push_back(std::wstring(1, cCirc));
        // ⒈: 0x2488 + val - 1
        wchar_t cDot = (wchar_t)(0x2488 + (val - 1));
        res.push_back(std::wstring(1, cDot));
        // ⑴: 0x2474 + val - 1
        wchar_t cParen = (wchar_t)(0x2474 + (val - 1));
        res.push_back(std::wstring(1, cParen));
    }
    // 罗马数字 (1 ~ 12)
    static const wchar_t* kRoman[] = { L"", L"Ⅰ", L"Ⅱ", L"Ⅲ", L"Ⅳ", L"Ⅴ", L"Ⅵ", L"Ⅶ", L"Ⅷ", L"Ⅸ", L"Ⅹ", L"Ⅺ", L"Ⅻ" };
    if (val >= 1 && val <= 12) {
        res.push_back(kRoman[val]);
    }
    return res;
}

// 高级数学表达式求值 (支持 + - * / ^ % 以及带括号嵌套求值)
inline int GetOpPrecedence(char op) {
    if (op == '+' || op == '-') return 1;
    if (op == '*' || op == '/' || op == '%') return 2;
    if (op == '^') return 3;
    return 0;
}

inline bool ApplyOp(char op, double b, double a, double& out) {
    switch (op) {
    case '+': out = a + b; return true;
    case '-': out = a - b; return true;
    case '*': out = a * b; return true;
    case '/': 
        if (std::abs(b) < 1e-12) return false;
        out = a / b; return true;
    case '%':
        if (std::abs(b) < 1e-12) return false;
        out = std::fmod(a, b); return true;
    case '^': out = std::pow(a, b); return true;
    default: return false;
    }
}

inline bool EvaluateMathExpression(const std::string& expr, double& outVal) {
    if (expr.empty()) return false;
    std::vector<double> values;
    std::vector<char> ops;

    bool expectUnary = true; // 是否处于可能是一元负号的位置
    size_t i = 0;
    while (i < expr.size()) {
        char c = expr[i];
        if (isspace((unsigned char)c)) {
            ++i;
            continue;
        }

        if (c == '(') {
            ops.push_back('(');
            expectUnary = true;
            ++i;
        } else if (c == ')') {
            while (!ops.empty() && ops.back() != '(') {
                if (values.size() < 2) return false;
                double val2 = values.back(); values.pop_back();
                double val1 = values.back(); values.pop_back();
                char op = ops.back(); ops.pop_back();
                double res = 0;
                if (!ApplyOp(op, val2, val1, res)) return false;
                values.push_back(res);
            }
            if (ops.empty() || ops.back() != '(') return false; // 括号不匹配
            ops.pop_back(); // 弹出 '('
            expectUnary = false;
            ++i;
        } else if (isdigit((unsigned char)c) || c == '.' || (c == '-' && expectUnary)) {
            // 解析数字（包括前置一元负号）
            size_t start = i;
            if (c == '-') ++i;
            bool hasDigit = false;
            bool hasDot = false;
            while (i < expr.size()) {
                if (isdigit((unsigned char)expr[i])) {
                    hasDigit = true;
                    ++i;
                } else if (expr[i] == '.' && !hasDot) {
                    hasDot = true;
                    ++i;
                } else {
                    break;
                }
            }
            if (!hasDigit) return false;
            try {
                double val = std::stod(expr.substr(start, i - start));
                values.push_back(val);
                expectUnary = false;
            } catch (...) {
                return false;
            }
        } else if (c == '+' || c == '-' || c == '*' || c == '/' || c == '^' || c == '%') {
            if (expectUnary) return false; // 连续二元运算符非法
            int currPrec = GetOpPrecedence(c);
            while (!ops.empty() && ops.back() != '(') {
                int topPrec = GetOpPrecedence(ops.back());
                // ^ 是右结合，其它为左结合
                if ((c != '^' && topPrec >= currPrec) || (c == '^' && topPrec > currPrec)) {
                    if (values.size() < 2) return false;
                    double val2 = values.back(); values.pop_back();
                    double val1 = values.back(); values.pop_back();
                    char op = ops.back(); ops.pop_back();
                    double res = 0;
                    if (!ApplyOp(op, val2, val1, res)) return false;
                    values.push_back(res);
                } else {
                    break;
                }
            }
            ops.push_back(c);
            expectUnary = true;
            ++i;
        } else {
            return false; // 非法字符
        }
    }

    while (!ops.empty()) {
        if (ops.back() == '(') return false; // 未闭合括号
        if (values.size() < 2) return false;
        double val2 = values.back(); values.pop_back();
        double val1 = values.back(); values.pop_back();
        char op = ops.back(); ops.pop_back();
        double res = 0;
        if (!ApplyOp(op, val2, val1, res)) return false;
        values.push_back(res);
    }

    if (values.size() != 1) return false;
    outVal = values.back();
    return true;
}

// 动态日期时间指令生成
inline std::vector<std::wstring> GetDateTimeCandidates(const std::string& cmd) {
    std::vector<std::wstring> res;
    time_t tNow = time(nullptr);
    tm localTm;
#ifdef _WIN32
    localtime_s(&localTm, &tNow);
#else
    localtime_r(&tNow, &localTm);
#endif
    int year = localTm.tm_year + 1900;
    int mon  = localTm.tm_mon + 1;
    int day  = localTm.tm_mday;
    int hour = localTm.tm_hour;
    int min  = localTm.tm_min;
    int sec  = localTm.tm_sec;
    int wday = localTm.tm_wday; // 0=周日, 1=周一...

    wchar_t buf[128];
    if (cmd == "rq" || cmd == "date") {
        // 1. 2026年10月9日
        swprintf_s(buf, 128, L"%04d年%d月%d日", year, mon, day);
        res.push_back(buf);
        // 2. 2026-10-09
        swprintf_s(buf, 128, L"%04d-%02d-%02d", year, mon, day);
        res.push_back(buf);
        // 3. 2026/10/09
        swprintf_s(buf, 128, L"%04d/%02d/%02d", year, mon, day);
        res.push_back(buf);
        // 4. 2026.10.09
        swprintf_s(buf, 128, L"%04d.%02d.%02d", year, mon, day);
        res.push_back(buf);
        // 5. 二〇二六年十月九日
        std::wstring yrText = ToYearText(year);
        static const wchar_t* kCnMonths[] = { L"", L"一月", L"二月", L"三月", L"四月", L"五月", L"六月", L"七月", L"八月", L"九月", L"十月", L"十一月", L"十二月" };
        std::wstring dayCn = SectionToText(day, false);
        if (day == 10) dayCn = L"十";
        else if (day > 10 && day < 20) dayCn = L"十" + SectionToText(day % 10, false);
        std::wstring cnDate = yrText + kCnMonths[mon] + dayCn + L"日";
        res.push_back(cnDate);
        // 6. 20261009
        swprintf_s(buf, 128, L"%04d%02d%02d", year, mon, day);
        res.push_back(buf);
    } else if (cmd == "sj" || cmd == "time") {
        // 1. 17:28:45
        swprintf_s(buf, 128, L"%02d:%02d:%02d", hour, min, sec);
        res.push_back(buf);
        // 2. 17时28分45秒
        swprintf_s(buf, 128, L"%d时%02d分%02d秒", hour, min, sec);
        res.push_back(buf);
        // 3. 17:28
        swprintf_s(buf, 128, L"%02d:%02d", hour, min);
        res.push_back(buf);
        // 4. 17时28分
        swprintf_s(buf, 128, L"%d时%02d分", hour, min);
        res.push_back(buf);
        // 5. 下午5点28分
        const wchar_t* ampm = (hour < 12) ? L"上午" : L"下午";
        int h12 = hour % 12;
        if (h12 == 0) h12 = 12;
        swprintf_s(buf, 128, L"%ls%d点%02d分", ampm, h12, min);
        res.push_back(buf);
    } else if (cmd == "now" || cmd == "dt") {
        // 1. 2026年10月9日 17:28:45
        swprintf_s(buf, 128, L"%04d年%d月%d日 %02d:%02d:%02d", year, mon, day, hour, min, sec);
        res.push_back(buf);
        // 2. 2026-10-09 17:28:45
        swprintf_s(buf, 128, L"%04d-%02d-%02d %02d:%02d:%02d", year, mon, day, hour, min, sec);
        res.push_back(buf);
        // 3. 2026/10/09 17:28
        swprintf_s(buf, 128, L"%04d/%02d/%02d %02d:%02d", year, mon, day, hour, min);
        res.push_back(buf);
        // 4. 时间戳 (Unix Timestamp)
        swprintf_s(buf, 128, L"%lld", (long long)tNow);
        res.push_back(buf);
    } else if (cmd == "xq" || cmd == "week") {
        static const wchar_t* kWeekCn[]   = { L"星期日", L"星期一", L"星期二", L"星期三", L"星期四", L"星期五", L"星期六" };
        static const wchar_t* kWeekZhou[] = { L"周日", L"周一", L"周二", L"周三", L"周四", L"周五", L"周六" };
        static const wchar_t* kWeekLibai[]= { L"礼拜天", L"礼拜一", L"礼拜二", L"礼拜三", L"礼拜四", L"礼拜五", L"礼拜六" };
        static const wchar_t* kWeekEn[]   = { L"Sunday", L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday" };
        if (wday >= 0 && wday <= 6) {
            res.push_back(kWeekCn[wday]);
            res.push_back(kWeekZhou[wday]);
            res.push_back(kWeekLibai[wday]);
            res.push_back(kWeekEn[wday]);
        }
    }
    return res;
}

} // namespace vmode_detail

// 判断是否激活 v 模式
inline bool IsVMode(const std::string& raw) {
    if (raw.size() < 2) return false;
    if (raw[0] != 'v' && raw[0] != 'V') return false;
    char c = raw[1];
    if (isdigit((unsigned char)c) || c == '+' || c == '-' || c == '*' || c == '/' || c == '.' || c == '(' || c == ')') {
        return true;
    }
    // 扩展日期时间指令
    std::string sub = raw.substr(1);
    for (char& ch : sub) ch = (char)tolower((unsigned char)ch);
    if (sub == "rq" || sub == "date" || sub == "sj" || sub == "time" ||
        sub == "now" || sub == "dt" || sub == "xq" || sub == "week") {
        return true;
    }
    return false;
}

// 获取 v 模式候选词
inline std::vector<std::wstring> GetVModeCandidates(const std::string& raw) {
    std::vector<std::wstring> cands;
    if (!IsVMode(raw)) return cands;
    std::string body = raw.substr(1);
    if (body.empty()) return cands;

    std::string lowerBody = body;
    for (char& ch : lowerBody) ch = (char)tolower((unsigned char)ch);

    // 1. 动态日期时间扩展 (vrq, vsj, vnow, vxq 等)
    if (lowerBody == "rq" || lowerBody == "date" || lowerBody == "sj" || lowerBody == "time" ||
        lowerBody == "now" || lowerBody == "dt" || lowerBody == "xq" || lowerBody == "week") {
        return vmode_detail::GetDateTimeCandidates(lowerBody);
    }

    // 2. 检查是否为算式（包含 + - * / ^ % ( )）
    bool hasOp = false;
    for (size_t i = 0; i < body.size(); ++i) {
        if (body[i] == '+' || (body[i] == '-' && i > 0) || body[i] == '*' || body[i] == '/' ||
            body[i] == '^' || body[i] == '%' || body[i] == '(' || body[i] == ')') {
            hasOp = true; break;
        }
    }

    if (hasOp) {
        double mathResult = 0;
        if (vmode_detail::EvaluateMathExpression(body, mathResult)) {
            // 格式化计算结果
            std::wostringstream wossResult, wossFull;
            if (std::abs(mathResult - std::round(mathResult)) < 1e-9) {
                long long intAns = (long long)std::round(mathResult);
                wossResult << intAns;
                wossFull << std::wstring(body.begin(), body.end()) << L"=" << intAns;
            } else {
                wossResult << std::fixed << std::setprecision(4) << mathResult;
                wossFull << std::wstring(body.begin(), body.end()) << L"=" << wossResult.str();
            }
            cands.push_back(wossResult.str()); // 候选 1: 纯结果
            cands.push_back(wossFull.str());   // 候选 2: 完整等式
        }
    }

    // 3. 纯数字 / 小数转换
    bool isPureNumber = true;
    int dotCount = 0;
    for (size_t i = 0; i < body.size(); ++i) {
        if (body[i] == '.') {
            if (++dotCount > 1) { isPureNumber = false; break; }
        } else if (!isdigit((unsigned char)body[i])) {
            isPureNumber = false; break;
        }
    }

    if (isPureNumber) {
        // 人民币大写（金额规范）
        std::wstring rmb = vmode_detail::ToRmbUpper(body);
        if (!rmb.empty()) cands.push_back(rmb);

        // 中文小写数字
        std::wstring cnLower = vmode_detail::ToChineseDecimal(body, false);
        if (!cnLower.empty()) cands.push_back(cnLower);

        // 中文大写数字（无货币单位）
        std::wstring cnUpper = vmode_detail::ToChineseDecimal(body, true);
        if (!cnUpper.empty()) cands.push_back(cnUpper);

        // 若为纯整数
        if (dotCount == 0) {
            long long v = 0;
            try { v = std::stoll(body); } catch (...) {}
            // 年份（如 v2026 -> 二〇二六年）
            std::wstring yr = vmode_detail::ToYearText(v);
            if (!yr.empty()) cands.push_back(yr);

            // 序号数字（①, ⒈, ⑴, Ⅰ）
            std::vector<std::wstring> sp = vmode_detail::ToSpecialNumberForms(v);
            for (const auto& s : sp) cands.push_back(s);
        }
    }

    // 原始输入作为候补兜底
    std::wstring rawW;
    for (char c : body) rawW += (wchar_t)c;
    if (!rawW.empty()) cands.push_back(rawW);

    return cands;
}

} // namespace py

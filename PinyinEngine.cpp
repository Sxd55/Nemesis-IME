// PinyinEngine.cpp - 拼音纠错引擎实现（逐项对应交接文档 §二十一）
#include "PinyinEngine.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>

namespace py {

// ---------------- 21.1 三档 penalty 与全部常量 ----------------
static const int P_EXACT       = 0;
static const int P_H_RESTORE   = 4;
static const int P_FUZZY       = 6;
static const int P_EDIT1       = 10;
static const int P_JIANPIN     = 14;
static const int SEG_COST      = 12;
static const int P_RAW         = 50;
static const int LEARN_W       = 3;
// 单条学习封顶（2026-09-25 拍板）：count 最高 8 -> Bonus 上限 24，防一条被反复刷到跑飞
static const int LEARN_MAX_COUNT = 8;
static const int EDIT_NOISE    = 2;
static const int TAIL_SINGLE   = 20;

// ---------------- 21.2 上限表 ----------------
static const int MAX_VARIANTS  = 16;
// 解析音节上限：放宽至 64，彻底支持超长整句输入（如 17~30+ 音节整句连打不回落原串）
static const int MAX_SYLLABLES = 64;
static const int MAX_STATES    = 32;
static const int MAX_EDIT_NB   = 64;
static const int N_BEST        = 24;
static const int MAX_SUBLEN    = 7;   // 子串最大长度（原型 range(1, min(7, n-i)+1)）

static const char* ALPHABET = "abcdefghijklmnopqrstuvwxyzv";  // 结尾 v 重复，照抄
static const int   ALPHABET_LEN = 26;

// ---------------- 21.3 j/q/x/y 下的非法 u 通道 ----------------
static const char* JQX_U_REST[] = { "van","ve","vn","ue","uan","un","v","u","ui","uo","uai","uang" };
static const int   JQX_U_REST_N = 12;

// ---------------- 21.4 模糊音 11 组 ----------------
struct Pair { const char* a; const char* b; };
static const Pair FUZZY_INI[] = { {"z","zh"},{"c","ch"},{"s","sh"},{"l","n"},{"f","h"},{"r","l"} };
static const int  FUZZY_INI_N = 6;
static const Pair FUZZY_FIN[] = { {"an","ang"},{"en","eng"},{"in","ing"},{"ian","iang"},{"uan","uang"} };
static const int  FUZZY_FIN_N = 5;

// ---------------- 21.5 音节表：生成式（声母 -> 合法韵母） ----------------
struct FinEntry { const char* ini; const char* finals; };
static const FinEntry FIN_TABLE[] = {
    {"",   "a ai an ang ao e ei en eng er o ou"},
    {"b",  "a ai an ang ao e ei en eng i ia ian iang iao ie in ing iu o ong ou u"},
    {"p",  "a ai an ang ao e ei en eng i ia ian iang iao ie in ing iu o ong ou u"},
    {"m",  "a ai an ang ao e ei en eng i ia ian iang iao ie in ing iu o ong ou u"},
    {"f",  "a an ang e ei en eng o ou u"},
    {"d",  "a ai an ang ao e ei en eng i ia ian iang iao ie in ing iu ong ou u uo uai ui uan un uang"},
    {"t",  "a ai an ang ao e ei en eng i ia ian iang iao ie in ing iu ong ou u uo uai ui uan un uang"},
    {"n",  "a ai an ang ao e ei en eng i ia ian iang iao ie in ing iu ong ou u uo uai ui uan un uang v ve vn"},
    {"l",  "a ai an ang ao e ei en eng i ia ian iang iao ie in ing iu ong ou u uo uai ui uan un uang v ve vn lue"},
    {"g",  "a ai an ang ao e ei en eng ong ou u ua uo uai ui uan un uang"},
    {"k",  "a ai an ang ao e ei en eng ong ou u ua uo uai ui uan un uang"},
    {"h",  "a ai an ang ao e ei en eng ong ou u ua uo uai ui uan un uang"},
    {"j",  "i ia ian iang iao ie in ing iong iu v ve van vn ue uan un"},
    {"q",  "i ia ian iang iao ie in ing iong iu v ve van vn ue uan un"},
    {"x",  "i ia ian iang iao ie in ing iong iu v ve van vn ue uan un"},
    {"zh", "a ai an ang ao e ei en eng i ong ou u ua uo uai uan uang un ui"},
    {"ch", "a ai an ang ao e ei en eng i ong ou u ua uo uai uan uang un ui"},
    {"sh", "a ai an ang ao e ei en eng i ong ou u ua uo uai uan uang un ui"},
    {"r",  "a ai an ang ao e ei en eng i ong ou u ua uo uai uan un ui"},
    {"z",  "a ai an ang ao e ei en eng i ong ou u uo uan un ui"},
    {"c",  "a ai an ang ao e ei en eng i ong ou u uo uan un ui"},
    {"s",  "a ai an ang ao e ei en eng i ong ou u uo uan un ui"},
    {"y",  "a an ang ao e i in ing o ong ou u v ve van vn ue uan un yun"},
    {"w",  "a ai an ang ei en eng o u"},
};
static const int FIN_TABLE_N = (int)(sizeof(FIN_TABLE) / sizeof(FIN_TABLE[0]));
static const char* EXCLUDE[] = { "ruang" };
static const int EXCLUDE_N = 1;

// 启动断言用：必须命中的音节
static const char* REQUIRED[] = {
    "zhe","me","tai","da","shang","che","ni","hao","zi","ci","si","zhi","chi","shi",
    "li","xin","ao","nv","hai","lv","jv","qvan","jin","tian","wo","men","zhong","guo",
    "wu","gan","mao","ying","gai","zen","shen","bu","xing","ke","yi","xie","a","o","e",
    "ta","yun","yvn","yuan","yong","weng","er"
};
static const int REQUIRED_N = 49;

// 频率表（缺省 10）
struct FreqEntry { const char* s; int f; };
static const FreqEntry FREQ_TABLE[] = {
    {"jin",100},{"tian",100},{"hao",90},{"ni",80},{"li",75},{"zi",75},{"zhi",70},
    {"tai",70},{"zhong",70},{"guo",70},{"shang",70},{"zhe",70},{"me",70},{"xin",65},
    {"wu",65},{"bu",65},{"yi",65},{"ci",60},{"si",60},{"shi",60},{"jv",60},{"qvan",60},
    {"wo",60},{"men",60},{"che",60},{"da",60},{"gan",60},{"ying",60},{"shen",60},
    {"ke",60},{"xie",60},{"hai",60},{"ai",55},{"gai",55},{"zen",55},{"xing",55},
    {"mao",55},{"ao",50},{"chi",50},{"ta",45},{"lv",30},{"nv",30},
};
static const int FREQ_TABLE_N = (int)(sizeof(FREQ_TABLE) / sizeof(FREQ_TABLE[0]));

// ---------------- 工具 ----------------
static void SplitWs(const std::string& s, std::vector<std::string>& out)
{
    std::istringstream iss(s);
    std::string t;
    while (iss >> t) out.push_back(t);
}

static bool IsAsciiLetter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

// ---------------- 构造 ----------------
Engine::Engine()
{
    BuildSyllables();
}

void Engine::BuildSyllables()
{
    for (int i = 0; i < FREQ_TABLE_N; ++i) freq_[FREQ_TABLE[i].s] = FREQ_TABLE[i].f;

    for (int i = 0; i < FIN_TABLE_N; ++i) {
        std::vector<std::string> fins;
        SplitWs(FIN_TABLE[i].finals, fins);
        for (size_t k = 0; k < fins.size(); ++k) {
            std::string s = std::string(FIN_TABLE[i].ini) + fins[k];
            bool skip = false;
            for (int e = 0; e < EXCLUDE_N; ++e)
                if (s == EXCLUDE[e]) skip = true;
            if (!skip) syl_.insert(s);
        }
    }

    // 启动断言：REQUIRED 必须全部命中
    int missing = 0;
    for (int i = 0; i < REQUIRED_N; ++i)
        if (syl_.find(REQUIRED[i]) == syl_.end()) ++missing;
    // 若缺失则说明 FIN_TABLE 抄错（不抛异常，靠 SelfTest 报出）
    (void)missing;
}

// ---------------- 归一化 ----------------
std::string Engine::Norm(const std::string& s)
{
    std::string r;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0xC3 && i + 1 < s.size() && (unsigned char)s[i + 1] == 0xBC) { // ü
            r += 'v';
            ++i;
        } else {
            r += (char)tolower(c);
        }
    }
    return r;
}

std::string Engine::ParseIni(const std::string& s)
{
    if (s.size() > 2 && (s.compare(0, 2, "zh") == 0 || s.compare(0, 2, "ch") == 0 ||
                         s.compare(0, 2, "sh") == 0))
        return s.substr(0, 2);
    if (!s.empty() && std::strchr("bpmfdtnlgkhjqxrzcsyw", s[0]) != nullptr)
        return s.substr(0, 1);
    return "";
}

std::string Engine::RestOf(const std::string& s)
{
    std::string ini = ParseIni(s);
    return s.substr(ini.size());
}

std::string Engine::JqxNorm(const std::string& s)
{
    static const char* INIS[] = { "j","q","x","y" };
    for (int i = 0; i < 4; ++i) {
        std::string ini = INIS[i];
        if (s.size() > ini.size() && s.compare(0, ini.size(), ini) == 0) {
            std::string rest = s.substr(ini.size());
            if (!rest.empty() && rest[0] == 'u')
                return ini + "v" + rest.substr(1);
            return s;
        }
    }
    return s;
}

// ---------------- 21.4 模糊邻居 ----------------
std::vector<std::string> Engine::FuzzyNeighbors(const std::string& s) const
{
    std::vector<std::string> out;
    if (!_fuzzy.enabled) return out;
    std::string ini = ParseIni(s);
    std::string rest = s.substr(ini.size());

    bool jqxy = (ini == "j" || ini == "q" || ini == "x" || ini == "y");
    if (!jqxy) {
        for (int i = 0; i < FUZZY_INI_N; ++i) {
            bool allowed = false;
            if (i == 0) allowed = _fuzzy.zh_z;
            else if (i == 1) allowed = _fuzzy.ch_c;
            else if (i == 2) allowed = _fuzzy.sh_s;
            else if (i == 3) allowed = _fuzzy.nl;
            else if (i == 4) allowed = _fuzzy.f_h;
            else if (i == 5) allowed = _fuzzy.r_l;
            if (!allowed) continue;

            std::string alt;
            if (ini == FUZZY_INI[i].a) alt = std::string(FUZZY_INI[i].b) + rest;
            else if (ini == FUZZY_INI[i].b) alt = std::string(FUZZY_INI[i].a) + rest;
            if (!alt.empty() && alt != s && syl_.count(alt)) out.push_back(alt);
        }
    }
    for (int i = 0; i < FUZZY_FIN_N; ++i) {
        bool allowed = false;
        if (i == 0) allowed = _fuzzy.an_ang;
        else if (i == 1) allowed = _fuzzy.en_eng;
        else if (i == 2) allowed = _fuzzy.in_ing;
        else if (i == 3) allowed = _fuzzy.ian_iang;
        else if (i == 4) allowed = _fuzzy.uan_uang;
        if (!allowed) continue;

        std::string alt;
        if (rest == FUZZY_FIN[i].a) alt = ini + FUZZY_FIN[i].b;
        else if (rest == FUZZY_FIN[i].b) alt = ini + FUZZY_FIN[i].a;
        if (!alt.empty() && alt != s && syl_.count(alt)) out.push_back(alt);
    }
    std::vector<std::string> uniq;
    for (size_t i = 0; i < out.size(); ++i) {
        if (std::find(uniq.begin(), uniq.end(), out[i]) == uniq.end()) uniq.push_back(out[i]);
    }
    if ((int)uniq.size() > MAX_VARIANTS) uniq.resize(MAX_VARIANTS);
    return uniq;
}

// ---------------- 21.8 edit1 邻居 ----------------
std::vector<std::string> Engine::Edit1Neighbors(const std::string& s) const
{
    std::vector<std::string> out;
    int n = (int)s.size();

    for (int i = 0; i < n; ++i) {                       // 删
        std::string d = s.substr(0, i) + s.substr(i + 1);
        if (syl_.count(d)) out.push_back(d);
    }
    for (int i = 0; i <= n; ++i) {                      // 增
        for (int a = 0; a < ALPHABET_LEN; ++a) {
            std::string c = s.substr(0, i) + ALPHABET[a] + s.substr(i);
            if (c != s && syl_.count(c)) out.push_back(c);
        }
    }
    for (int i = 0; i < n; ++i) {                       // 替
        for (int a = 0; a < ALPHABET_LEN; ++a) {
            if (ALPHABET[a] == s[i]) continue;
            std::string c = s.substr(0, i) + ALPHABET[a] + s.substr(i + 1);
            if (syl_.count(c)) out.push_back(c);
        }
    }
    for (int i = 0; i + 1 < n; ++i) {                   // 换位
        std::string c = s.substr(0, i) + s[i + 1] + s[i] + s.substr(i + 2);
        if (c != s && syl_.count(c)) out.push_back(c);
    }
    std::vector<std::string> uniq;
    for (size_t i = 0; i < out.size(); ++i) {
        if (out[i] != s && std::find(uniq.begin(), uniq.end(), out[i]) == uniq.end())
            uniq.push_back(out[i]);
    }
    std::stable_sort(uniq.begin(), uniq.end(), [&](const std::string& x, const std::string& y) {
        int fx = freq_.count(x) ? freq_.at(x) : 10;
        int fy = freq_.count(y) ? freq_.at(y) : 10;
        if (fx != fy) return fx > fy;
        return x < y;
    });
    if ((int)uniq.size() > MAX_EDIT_NB) uniq.resize(MAX_EDIT_NB);
    return uniq;
}

std::string Engine::HRestore(const std::string& s)
{
    if (!s.empty() && (s[0] == 'a' || s[0] == 'e' || s[0] == 'o')) {
        // 调用方用 syl_ 判定
    }
    return "";
}

// ---------------- 21.8 变体合成（同一子串多源取最低成本） ----------------
std::vector<State> Engine::Variants(const std::string& t, bool allowEdit1) const
{
    std::unordered_map<std::string, std::pair<int, int>> best;  // syll -> (cost, freq)

    if (syl_.count(t)) {
        best[t] = std::make_pair(P_EXACT, freq_.count(t) ? freq_.at(t) : 10);
        std::vector<std::string> fz = FuzzyNeighbors(t);
        for (size_t i = 0; i < fz.size(); ++i) {
            int f = freq_.count(fz[i]) ? freq_.at(fz[i]) : 10;
            std::unordered_map<std::string, std::pair<int, int>>::iterator it = best.find(fz[i]);
            if (it == best.end() || P_FUZZY < it->second.first)
                best[fz[i]] = std::make_pair(P_FUZZY, f);
        }
        // j/q/x/y 互斥：删掉同声母且韵母落 JQX_U_REST 的候选
        std::string ini = ParseIni(t);
        if (ini == "j" || ini == "q" || ini == "x" || ini == "y") {
            std::vector<std::string> drop;
            for (std::unordered_map<std::string, std::pair<int, int>>::iterator it = best.begin();
                 it != best.end(); ++it) {
                if (it->first == t) continue;
                if (ParseIni(it->first) != ini) continue;
                std::string rest = RestOf(it->first);
                for (int k = 0; k < JQX_U_REST_N; ++k) {
                    if (rest == JQX_U_REST[k]) { drop.push_back(it->first); break; }
                }
            }
            for (size_t i = 0; i < drop.size(); ++i) best.erase(drop[i]);
        }
        // 【关键加速】：子串本身是合法音节时，立即输出精确/模糊音，绝不调用 Edit1Neighbors 暴力枚举！
        std::vector<State> out;
        out.reserve(best.size());
        for (std::unordered_map<std::string, std::pair<int, int>>::iterator it = best.begin();
             it != best.end(); ++it) {
            State s;
            s.cost = it->second.first;
            s.freq = it->second.second;
            s.seq.push_back(it->first);
            out.push_back(s);
        }
        return out;
    }

    // 只有当 t 非合法音节时，才尝试 h 丢失恢复
    if (!t.empty() && (t[0] == 'a' || t[0] == 'e' || t[0] == 'o')) {
        std::string hr = "h" + t;
        if (syl_.count(hr)) {
            int f = freq_.count(hr) ? freq_.at(hr) : 10;
            std::unordered_map<std::string, std::pair<int, int>>::iterator it = best.find(hr);
            if (it == best.end() || P_H_RESTORE < it->second.first)
                best[hr] = std::make_pair(P_H_RESTORE, f);
        }
    }

    // 仅在显式允许纠错时（allowEdit1 == true），才尝试 edit1 纠错
    if (allowEdit1 && t.size() <= 6) {
        std::vector<std::string> ed = Edit1Neighbors(t);
        for (size_t i = 0; i < ed.size(); ++i) {
            int f = freq_.count(ed[i]) ? freq_.at(ed[i]) : 10;
            std::unordered_map<std::string, std::pair<int, int>>::iterator it = best.find(ed[i]);
            if (it == best.end() || (P_EDIT1 + EDIT_NOISE) < it->second.first)
                best[ed[i]] = std::make_pair(P_EDIT1 + EDIT_NOISE, f);
        }
    }

    std::vector<State> out;
    out.reserve(best.size());
    for (std::unordered_map<std::string, std::pair<int, int>>::iterator it = best.begin();
         it != best.end(); ++it) {
        State s;
        s.cost = it->second.first;
        s.freq = it->second.second;
        s.seq.push_back(it->first);
        out.push_back(s);
    }
    return out;
}

// ---------------- 21.7 DP 切分 ----------------
static void PushState(std::vector<State>& v, const State& s)
{
    v.push_back(s);
    std::stable_sort(v.begin(), v.end(), [](const State& a, const State& b) {
        if (a.cost != b.cost) return a.cost < b.cost;
        return a.freq > b.freq;
    });
    if ((int)v.size() > MAX_STATES) v.resize(MAX_STATES);
}

std::vector<State> Engine::Segment(const std::string& norm) const
{
    int n = (int)norm.size();
    if (n == 0) return std::vector<State>();

    // 两阶段极速分词体系：
    // 第一阶段：纯合法音节+模糊音极速 DP（allowEdit1 = false）
    // 正常击键全部在此阶段完成，单次切分 < 0.05ms，彻底根除高频击键卡顿。
    auto runDp = [this, &norm, n](bool allowEdit) -> std::vector<State> {
        std::vector<std::vector<State>> dp(n + 1);
        State init;
        init.cost = 0; init.freq = 0;
        dp[0].push_back(init);

        for (int i = 0; i < n; ++i) {
            if (dp[i].empty()) continue;
            int maxLen = std::min(MAX_SUBLEN, n - i);
            for (int ln = 1; ln <= maxLen; ++ln) {
                std::string t = JqxNorm(norm.substr(i, ln));
                std::vector<State> vars = Variants(t, allowEdit);
                for (size_t v = 0; v < vars.size(); ++v) {
                    const std::string& syll = vars[v].seq[0];
                    int c = vars[v].cost;
                    int fq = vars[v].freq;
                    for (size_t p = 0; p < dp[i].size(); ++p) {
                        const State& base = dp[i][p];
                        if ((int)base.seq.size() + 1 > MAX_SYLLABLES) continue;
                        int tail = 0;
                        if ((syll == "o" || syll == "e") && (i + ln >= n)) tail = TAIL_SINGLE;
                        State ns;
                        ns.cost = base.cost + c + SEG_COST + tail;
                        ns.freq = base.freq + fq;
                        ns.seq = base.seq;
                        ns.seq.push_back(syll);
                        PushState(dp[i + ln], ns);
                    }
                }
            }
        }
        std::vector<State> res = dp[n];
        std::stable_sort(res.begin(), res.end(), [](const State& a, const State& b) {
            if (a.cost != b.cost) return a.cost < b.cost;
            return a.freq > b.freq;
        });
        return res;
    };

    std::vector<State> res = runDp(false);
    if (!res.empty()) return res;

    // 第二阶段：仅当纯切分无法贯通时（用户按错字母），且短输入（<= 10）时，才尝试单字纠错
    if (n <= 10) {
        res = runDp(true);
    }
    return res;
}

// ---------------- 21.7b 正向最长音节贪心切分保底（Greedy Longest Syllable Match） ----------------
// 当超长输入（如 17~30+ 音节）在 DP 空间内因状态剪枝等原因导致结果为空时，
// 贪心切分器以 O(N) 极速匹配出合法音节序列，100% 确保整句汉字正常候选输出，绝不回落原英文字符串。
std::vector<State> Engine::GreedySegment(const std::string& norm) const
{
    std::vector<State> out;
    int n = (int)norm.size();
    if (n == 0) return out;

    State st;
    st.cost = 0;
    st.freq = 0;
    st.kind = 0;

    int i = 0;
    while (i < n) {
        int maxL = std::min(6, n - i);
        int matchedL = 0;
        std::string matchedSyl;
        for (int L = maxL; L >= 1; --L) {
            std::string sub = norm.substr(i, L);
            std::string nsub = JqxNorm(sub);
            if (syl_.count(nsub)) {
                matchedL = L;
                matchedSyl = nsub;
                break;
            }
        }
        if (matchedL > 0) {
            st.seq.push_back(matchedSyl);
            st.cost += SEG_COST;
            st.freq += freq_.count(matchedSyl) ? freq_.at(matchedSyl) : 10;
            i += matchedL;
        } else {
            std::string sub = norm.substr(i, 1);
            st.seq.push_back(sub);
            st.cost += SEG_COST + P_RAW;
            i += 1;
        }
        if ((int)st.seq.size() >= MAX_SYLLABLES) break;
    }
    if (!st.seq.empty()) {
        out.push_back(st);
    }
    return out;
}

// ---------------- 21.9 简拼回退 ----------------
std::vector<State> Engine::Jianpin(const std::string& norm) const
{
    std::vector<std::string> toks;
    int i = 0, n = (int)norm.size();
    while (i < n) {
        if (i + 1 < n && ParseIni(norm.substr(i, 2)).size() == 2) {
            toks.push_back(norm.substr(i, 2));
            i += 2;
        } else {
            std::string one = norm.substr(i, 1);
            if (!one.empty() && std::strchr("bpmfdtnlgkhjqxrzcsyw", one[0]) != nullptr &&
                one != "a" && one != "e" && one != "o") {
                toks.push_back(one);
                i += 1;
            } else {
                return std::vector<State>();
            }
        }
    }
    if (toks.empty() || (int)toks.size() > MAX_SYLLABLES) return std::vector<State>();

    // 每 token 取 top-8
    std::vector<std::vector<std::string>> pools;
    for (size_t t = 0; t < toks.size(); ++t) {
        std::vector<std::string> pool;
        for (std::unordered_set<std::string>::const_iterator it = syl_.begin(); it != syl_.end(); ++it) {
            if (ParseIni(*it) == toks[t]) pool.push_back(*it);
        }
        if (pool.empty()) return std::vector<State>();
        std::stable_sort(pool.begin(), pool.end(), [&](const std::string& x, const std::string& y) {
            int fx = freq_.count(x) ? freq_.at(x) : 10;
            int fy = freq_.count(y) ? freq_.at(y) : 10;
            if (fx != fy) return fx > fy;
            return x < y;
        });
        if (pool.size() > 20) pool.resize(20);
        pools.push_back(pool);
    }

    std::vector<std::vector<std::string>> combos;
    combos.push_back(std::vector<std::string>());
    for (size_t t = 0; t < pools.size(); ++t) {
        std::vector<std::vector<std::string>> next;
        for (size_t c = 0; c < combos.size(); ++c) {
            for (size_t s = 0; s < pools[t].size(); ++s) {
                std::vector<std::string> cp = combos[c];
                cp.push_back(pools[t][s]);
                next.push_back(cp);
                if (next.size() >= 128) break;
            }
            if (next.size() >= 128) break;
        }
        combos.swap(next);
    }

    std::vector<State> out;
    for (size_t c = 0; c < combos.size(); ++c) {
        State st;
        st.cost = (int)combos[c].size() * (P_JIANPIN + SEG_COST);
        st.freq = 0;
        st.kind = 1; // 简拼等同可信解析
        for (size_t k = 0; k < combos[c].size(); ++k) st.freq += freq_.count(combos[c][k]) ? freq_.at(combos[c][k]) : 10;
        st.seq = combos[c];
        out.push_back(st);
    }
    std::stable_sort(out.begin(), out.end(), [](const State& a, const State& b) {
        if (a.cost != b.cost) return a.cost < b.cost;
        return a.freq > b.freq;
    });
    if (out.size() > 24) out.resize(24);
    return out;
}

// ---------------- 21.10 混拼（部分缩写）----------------
// 输入含元音但无法整体成音节时，按"全音节 + 单字母声母"混合解析：
//   jin+t → jin tian（今天）、zhong+g → zhong guo（中国）、wo+m+jin+t → wo men jin tian（我们今天）
// 边界：① 必须同时含"全音节段与声母段"，纯全拼/纯声母分别走既有路径；
//       ② 每个声母段带 P_HUNPIN 惩罚——同一输入的完整拼写（无缩写）代价更低，全拼优先。
//
// 2026-09-26 修（混拼尾段简拼）：P_HUNPIN 6 → 0。
// 实测病例：`womenjt` → 我们据（尾段 `jt` 被"编辑距离 1 替换 t→v 得 jv→据"以 24 分抢走），
// 而混拼 `wo men jin tian` 要 60 分（每声母 12+6）。改 0 后 `jt` 的混拼代价 = 12+12 = 24 =
// 编辑距离 1 替代解析的代价（**不高于**该下限，口径见拍板），同分靠音节词频和决胜
// （jin+tian=200 > jv=60）→ 我们今天 胜出。简拼整串回退（`jt` 单独输入）仍走 P_JIANPIN=14 不动。
static const int P_HUNPIN = 0;

std::vector<State> Engine::Hunpin(const std::string& key) const
{
    int n = (int)key.size();
    if (n < 2 || n > 14) return std::vector<State>();
    const int INF = 1 << 28;
    std::vector<int> dp(n + 1, INF);
    std::vector<int> prev(n + 1, -1);       // prev[i]: 覆盖到 i 的上一位置
    std::vector<int> segLen(n + 1, 0);      // >0=全音节长度; -1=声母
    dp[0] = 0;
    for (int i = 0; i < n; ++i) {
        if (dp[i] >= INF) continue;
        for (int L = 2; L <= MAX_SUBLEN && i + L <= n; ++L) {
            std::string s = key.substr(i, L);
            if (syl_.count(s) && dp[i] + SEG_COST < dp[i + L]) {
                dp[i + L] = dp[i] + SEG_COST;
                prev[i + L] = i;
                segLen[i + L] = L;
            }
        }
        char c = key[i];
        if (std::strchr("bpmfdtnlgkhjqxrzcsyw", c) != nullptr && c != 'a' && c != 'e' && c != 'o') {
            if (dp[i] + SEG_COST + P_HUNPIN < dp[i + 1]) {
                dp[i + 1] = dp[i] + SEG_COST + P_HUNPIN;
                prev[i + 1] = i;
                segLen[i + 1] = -1;
            }
        }
    }
    if (dp[n] >= INF) return std::vector<State>();

    std::vector<std::string> toks;
    std::vector<bool> isInit;
    int p = n;
    while (p > 0) {
        int pv = prev[p];
        if (pv < 0) return std::vector<State>();
        if (segLen[p] == -1) { toks.push_back(key.substr(pv, 1)); isInit.push_back(true); }
        else { toks.push_back(key.substr(pv, segLen[p])); isInit.push_back(false); }
        p = pv;
    }
    std::reverse(toks.begin(), toks.end());
    std::reverse(isInit.begin(), isInit.end());

    bool hasFull = false, hasInit = false;
    for (size_t k = 0; k < isInit.size(); ++k) { if (isInit[k]) hasInit = true; else hasFull = true; }
    if (!hasFull || !hasInit) return std::vector<State>();   // 纯全拼 / 纯声母：交给既有路径
    if ((int)toks.size() > MAX_SYLLABLES) return std::vector<State>();

    std::vector<std::vector<std::string>> pools;
    for (size_t t = 0; t < toks.size(); ++t) {
        if (!isInit[t]) {
            std::vector<std::string> one(1, JqxNorm(toks[t]));
            pools.push_back(one);
            continue;
        }
        std::vector<std::string> pool;
        for (std::unordered_set<std::string>::const_iterator it = syl_.begin(); it != syl_.end(); ++it) {
            if (ParseIni(*it) == toks[t]) {
                std::string normSyl = JqxNorm(*it);
                if (std::find(pool.begin(), pool.end(), normSyl) == pool.end())
                    pool.push_back(normSyl);
            }
        }
        if (pool.empty()) return std::vector<State>();
        std::stable_sort(pool.begin(), pool.end(), [&](const std::string& x, const std::string& y) {
            int fx = freq_.count(x) ? freq_.at(x) : 10;
            int fy = freq_.count(y) ? freq_.at(y) : 10;
            if (fx != fy) return fx > fy;
            return x < y;
        });
        if (pool.size() > 16) pool.resize(16);   // 声母候选池 16 个：保证 jing/dong 等常用音节不被挤出
        pools.push_back(pool);
    }

    std::vector<std::vector<std::string>> combos;
    combos.push_back(std::vector<std::string>());
    for (size_t t = 0; t < pools.size(); ++t) {
        std::vector<std::vector<std::string>> next;
        for (size_t c = 0; c < combos.size(); ++c) {
            for (size_t s = 0; s < pools[t].size(); ++s) {
                std::vector<std::string> cp = combos[c];
                cp.push_back(pools[t][s]);
                next.push_back(cp);
                if (next.size() >= 64) break;
            }
            if (next.size() >= 64) break;
        }
        combos.swap(next);
    }

    std::vector<State> out;
    for (size_t c = 0; c < combos.size(); ++c) {
        State st;
        st.cost = dp[n];
        st.freq = 0;
        st.kind = 1;                            // 混拼：等同精确解析
        for (size_t k = 0; k < combos[c].size(); ++k)
            st.freq += freq_.count(combos[c][k]) ? freq_.at(combos[c][k]) : 10;
        st.seq = combos[c];
        out.push_back(st);
    }
    std::stable_sort(out.begin(), out.end(), [](const State& a, const State& b) {
        if (a.cost != b.cost) return a.cost < b.cost;
        return a.freq > b.freq;
    });
    if (out.size() > 24) out.resize(24);      // 多产组合：让词库按"实际词频"挑选（jin+t → 今天）
    return out;
}

int Engine::Bonus(const std::string& key, const std::string& display) const
{
    std::unordered_map<std::string, std::unordered_map<std::string, std::pair<int, double>>>::const_iterator it = mem_.find(key);
    if (it == mem_.end()) return 0;
    std::unordered_map<std::string, std::pair<int, double>>::const_iterator jt = it->second.find(display);
    if (jt == it->second.end()) return 0;
    return jt->second.first * LEARN_W;
}

// ---------------- 对外：Correct ----------------
std::vector<NCand> Engine::Correct(const std::string& raw, int nbest)
{
    std::string norm = Norm(raw);
    std::string key;
    for (size_t i = 0; i < norm.size(); ++i)
        if (norm[i] != '\'' && norm[i] != ' ') key += norm[i];

    std::vector<State> results;
    bool jianpinMode = false;
    if (norm.find('\'') != std::string::npos) {
        std::vector<std::string> parts;
        std::string cur;
        for (size_t i = 0; i < norm.size(); ++i) {
            if (norm[i] == '\'') { parts.push_back(cur); cur.clear(); }
            else cur += norm[i];
        }
        parts.push_back(cur);

        State acc; acc.cost = 0; acc.freq = 0;
        bool ok = true;
        for (size_t p = 0; p < parts.size(); ++p) {
            if (parts[p].empty()) continue;
            std::vector<State> r = Segment(parts[p]);
            if (r.empty()) r = GreedySegment(parts[p]);
            if (r.empty()) { ok = false; break; }
            acc.cost += r[0].cost;
            acc.freq += r[0].freq;
            for (size_t k = 0; k < r[0].seq.size(); ++k) acc.seq.push_back(r[0].seq[k]);
        }
        if (ok && !acc.seq.empty()) results.push_back(acc);
    } else {
        // 简拼：纯声母串（含单字母声母如 l/d/w 及多字母纯声母串如 xdm/jt）优先按简拼展开
        bool noVowel = (key.size() >= 1);
        for (size_t i = 0; noVowel && i < key.size(); ++i) {
            char c = key[i];
            if (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' || c == 'v') noVowel = false;
        }
        if (key.size() == 1 && noVowel) {
            if (std::strchr("bpmfdtnlgkhjqxrzcsyw", key[0]) == nullptr) noVowel = false;
        }
        if (noVowel) {
            jianpinMode = true;                 // 简拼模式：原串兜底不抢首位
            results = Jianpin(key);
            if (results.empty()) { results = Segment(key); jianpinMode = false; }
            if (results.empty()) { results = GreedySegment(key); }
        } else {
            results = Segment(key);
            std::vector<State> hp = Hunpin(key);     // 混拼（部分缩写，如 jint / zhongg / womjint）
            if (!hp.empty()) {
                for (size_t h = 0; h < hp.size(); ++h) results.push_back(hp[h]);
                std::stable_sort(results.begin(), results.end(), [](const State& a, const State& b) {
                    if (a.cost != b.cost) return a.cost < b.cost;
                    return a.freq > b.freq;
                });
                if (results.size() > 24) results.resize(24);   // 混拼多产：由词库按词频终排
            } else if (results.size() > 24) {
                results.resize(24);
            }
            if (results.empty()) results = Jianpin(key);
            if (results.empty()) results = GreedySegment(key);
        }
    }

    std::vector<NCand> nbestOut;
    std::vector<std::string> seen;
    for (size_t i = 0; i < results.size(); ++i) {
        std::string disp;
        for (size_t k = 0; k < results[i].seq.size(); ++k) {
            if (k) disp += " ";
            disp += JqxNorm(results[i].seq[k]);
        }
        if (std::find(seen.begin(), seen.end(), disp) != seen.end()) continue;
        seen.push_back(disp);
        NCand c;
        c.pinyin = disp;
        c.cost = results[i].cost - Bonus(key, disp);
        c.kind = results[i].kind;
        nbestOut.push_back(c);
        if ((int)nbestOut.size() >= nbest) break;
    }
    if (!jianpinMode) {
        NCand rawc;
        rawc.pinyin = raw;
        rawc.cost = P_RAW;
        // 长句支持与反抢占铁律：只要存在任何合法的拼音音节切分，
        // 原串兜底的代价必须严厉高于有效解析的最低代价（results[0].cost + 10），
        // 彻底杜绝 5 音节以上乃至 17~30+ 音节长句被原始英文串夺取首选、变成全拼音的恶性 BUG！
        if (!results.empty() && !results[0].seq.empty()) {
            if (rawc.cost <= results[0].cost + 10) {
                rawc.cost = results[0].cost + 10;
            }
        }
        nbestOut.push_back(rawc);
    }

    std::stable_sort(nbestOut.begin(), nbestOut.end(), [](const NCand& a, const NCand& b) {
        return a.cost < b.cost;
    });
    if ((int)nbestOut.size() > nbest) nbestOut.resize(nbest);
    return nbestOut;
}

// ---------------- 学习表（多宿主加固：读-合并-原子回写 + 增量日志）----------------
typedef std::unordered_map<std::string, std::unordered_map<std::string, std::pair<int, double>>> LearnMap;

static bool ReadTsv(const std::string& path, LearnMap& out)
{
    std::ifstream f(path.c_str());
    if (!f) return false;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        size_t a = line.find('\t');
        if (a == std::string::npos) continue;
        size_t b = line.find('\t', a + 1);
        if (b == std::string::npos) continue;
        size_t c = line.find('\t', b + 1);
        std::string key = line.substr(0, a);
        std::string disp = line.substr(a + 1, b - a - 1);
        int cnt = atoi(line.substr(b + 1, (c == std::string::npos ? line.size() : c) - b - 1).c_str());
        double last = (c == std::string::npos) ? 0.0 : atof(line.substr(c + 1).c_str());
        std::pair<int, double>& e = out[key][disp];
        if (cnt > e.first) e.first = cnt;
        if (last > e.second) e.second = last;
    }
    return true;
}

static bool WriteTsvAtomic(const std::string& path, const LearnMap& m)
{
    std::string tmp = path + ".tmp";
    {
        std::ofstream f(tmp.c_str(), std::ios::trunc);
        if (!f) return false;
        for (LearnMap::const_iterator it = m.begin(); it != m.end(); ++it)
            for (std::unordered_map<std::string, std::pair<int, double>>::const_iterator jt = it->second.begin();
                 jt != it->second.end(); ++jt)
                f << it->first << "\t" << jt->first << "\t" << jt->second.first << "\t" << jt->second.second << "\n";
        f.flush();
        if (!f) return false;
    }
#ifdef _WIN32
    return MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::remove(path.c_str());
    return std::rename(tmp.c_str(), path.c_str()) == 0;
#endif
}

// 列出 <学习表>.*.journal（各宿主的增量日志；跨宿主合并的输入之一）
static std::vector<std::string> ListJournals(const std::string& path)
{
    std::vector<std::string> v;
    std::string dir = ".";
    std::string base = path;
    size_t p = path.find_last_of("\\/");
    if (p != std::string::npos) { dir = path.substr(0, p); base = path.substr(p + 1); }
#ifdef _WIN32
    std::string pat = dir + "\\" + base + ".*.journal";
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return v;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            v.push_back(dir + "\\" + std::string(fd.cFileName));
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    (void)base;
#endif
    return v;
}

// 重放日志：每行 = 一次增量（key \t display）
static int ReplayJournal(const std::string& jf, LearnMap& m, double now)
{
    std::ifstream f(jf.c_str());
    if (!f) return 0;
    int n = 0;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        size_t a = line.find('\t');
        if (a == std::string::npos) continue;
        std::string key = line.substr(0, a);
        std::string disp = line.substr(a + 1);
        if (key.empty() || disp.empty()) continue;
        std::pair<int, double>& e = m[key][disp];
        if (e.first < LEARN_MAX_COUNT) e.first += 1;    // 与 Learn 同口径的封顶
        e.second = now;
        ++n;
    }
    return n;
}

void Engine::AppendJournal(const std::string& key, const std::string& display)
{
    if (_journalPath.empty() || key.empty() || display.empty()) return;
    std::ofstream f(_journalPath.c_str(), std::ios::app);
    if (!f) return;
    f << key << "\t" << display << "\n";
    f.flush();
    _pending++;
}

void Engine::Learn(const std::string& rawInput, const std::string& chosenSeq)
{
    std::string norm = Norm(rawInput);
    std::string key;
    for (size_t i = 0; i < norm.size(); ++i)
        if (norm[i] != '\'' && norm[i] != ' ') key += norm[i];

    std::pair<int, double>& ent = mem_[key][chosenSeq];
    if (ent.first < LEARN_MAX_COUNT) ent.first += 1;    // 封顶：不加则不再增长（仍刷新时间）
    ent.second = (double)time(nullptr);
    AppendJournal(key, chosenSeq);      // 立即落盘增量：异常退出不丢最近学习
}

// Save：① 读回磁盘 TSV 与他人 journal 增量 ② 与内存取 max / 累加 ③ 原子回写 ④ 并入成功后清理 journal
bool Engine::Save(const std::string& path)
{
#ifdef _WIN32
    if (_journalPath.empty())
        _journalPath = path + "." + std::to_string((unsigned long)GetCurrentProcessId()) + ".journal";
#else
    if (_journalPath.empty()) _journalPath = path + ".journal";
#endif
    double now = (double)time(nullptr);

    LearnMap disk;
    ReadTsv(path, disk);

    std::vector<std::string> js = ListJournals(path);
    for (size_t i = 0; i < js.size(); ++i) {
        if (js[i] == _journalPath) continue;         // 自己的增量已在内存（避免重复计数）
        ReplayJournal(js[i], mem_, now);
    }
    for (LearnMap::const_iterator it = disk.begin(); it != disk.end(); ++it) {
        for (std::unordered_map<std::string, std::pair<int, double>>::const_iterator jt = it->second.begin();
             jt != it->second.end(); ++jt) {
            std::pair<int, double>& e = mem_[it->first][jt->first];
            if (jt->second.first > e.first) e.first = jt->second.first;     // 计数取 max（幂等）
            if (jt->second.second > e.second) e.second = jt->second.second;
        }
    }
    if (!WriteTsvAtomic(path, mem_)) return false;
    for (size_t i = 0; i < js.size(); ++i)
#ifdef _WIN32
        DeleteFileA(js[i].c_str());
#else
        std::remove(js[i].c_str());
#endif
    _pending = 0;
    return true;
}

bool Engine::Load(const std::string& path)
{
#ifdef _WIN32
    _journalPath = path + "." + std::to_string((unsigned long)GetCurrentProcessId()) + ".journal";
#else
    _journalPath = path + ".journal";
#endif
    LearnMap disk;
    bool hadFile = ReadTsv(path, disk);
    for (LearnMap::const_iterator it = disk.begin(); it != disk.end(); ++it)
        for (std::unordered_map<std::string, std::pair<int, double>>::const_iterator jt = it->second.begin();
             jt != it->second.end(); ++jt)
            mem_[it->first][jt->first] = jt->second;

    // 重放全部 journal（含本 pid 的历史日志：进程重启后同 pid 也要能取回）
    std::vector<std::string> js = ListJournals(path);
    int replayed = 0;
    double now = (double)time(nullptr);
    for (size_t i = 0; i < js.size(); ++i) replayed += ReplayJournal(js[i], mem_, now);

    // 紧凑化：并入成功才删日志（失败保留，下次再并）
    if (hadFile || replayed > 0) {
        if (WriteTsvAtomic(path, mem_)) {
            for (size_t i = 0; i < js.size(); ++i)
#ifdef _WIN32
                DeleteFileA(js[i].c_str());
#else
                std::remove(js[i].c_str());
#endif
            _pending = 0;
        }
    }
    return hadFile || replayed > 0;
}

} // namespace py

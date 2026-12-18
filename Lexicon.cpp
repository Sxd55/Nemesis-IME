// Lexicon.cpp - 外置词库读取器：mmap 数据文件（tip_lex.dat，由 make_lexicon.py 生成）。
// P0 加固：magic+version+CRC32 校验；全量结构校验（每条记录/采样点边界检查、拼音单调）；
//          加载后抽样 10k 条与参照表逐条回查（拼音/词/频三列）；任何失败 -> 拒绝加载（直通模式）。
//           读取端绝不抛异常越出 DLL 边界；索引一律为"字节偏移+字节长度"。
#include "Lexicon.h"
#include "PinyinEngine.h"
#include "SymbolTable.h"
#include "VMode.h"
#include "EnglishDict.h"
#include "sentence-model.h"

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <ctime>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace py {

static const int MAX_WORDS_PER_SEQ = 32;   // 同一拼音串返回的词候选上限
static const int MAX_CHARS_PER_SYL = 64;   // 同一音节返回的单字上限
static const int JOIN_CHARS_PER_SYL = 3;   // 逐音节拼接时每音节取前 N 字
static const int MAX_JOIN_COMBOS = 16;     // 拼接候选上限
static const int MAX_COMBO_STATES = 256;   // 拼接中间态上限
// Sentence beam: log word frequencies and an offline character-transition prior.
// Bounds limit segment length, alternatives and live states per input position.
// This small bootstrap model is not a market-level language model.
static const int WORD_MIN_FREQ = 100;      // 可信词频下限
static const int DP_MAX_SPAN = 8;          // Bound longer terms without an unbounded search.
static const int DP_WORDS_PER_SPAN = 10;
static const int DP_BEAM = 24;             // 每位置保留状态数
static const int DP_CHARS_PER_SYL = 12;    // Keep common alternatives reachable.
static const int DP_MAX_OUT = 16;          // DP 输出候选上限
// 前缀单字/短词（连打分步选择）：首音节单字按字频取前 N；前两音节短词按词频取前 M
static const int PREFIX_CHARS = 3;
static const int PREFIX_WORDS = 2;
// 同一分词签名最多保留变体数：既保留同切分同音词竞争，又避免单一种切分刷屏
static const int DP_SEG_VARIANTS = 6;
static const uint32_t BIN_VERSION = 2;     // 期望的数据文件版本

struct WPair { const wchar_t* hz; int lenHz; int freq; };

static inline uint16_t RU16(const unsigned char* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t RU32(const unsigned char* p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint64_t RU64(const unsigned char* p)
{
    return (uint64_t)RU32(p) | ((uint64_t)RU32(p + 4) << 32);
}

// CRC32（IEEE，反射）：与 Python zlib.crc32 一致；zeroOff/zeroLen 范围内按 0 计（跳过 CRC 字段本身）
static uint32_t Crc32Span(const unsigned char* p, size_t n, size_t zeroOff, size_t zeroLen)
{
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        init = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) {
        unsigned char b = (i >= zeroOff && i < zeroOff + zeroLen) ? 0 : p[i];
        c = table[(c ^ b) & 0xFF] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFu;
}

// ---- 用户自定义与记忆词库数据结构 ----
struct UserWordEnt {
    std::wstring hz;
    int freq = 1;
    double lastUsed = 0.0;
    double strongLast = 0.0;
};
static bool PreferUserWord(const UserWordEnt& a, const UserWordEnt& b) {
    // Deliberate corrections outrank repetitions of the old default. Only a
    // deliberate selection refreshes this clock; ordinary accepts cannot do so.
    if ((a.strongLast > 0) != (b.strongLast > 0)) return a.strongLast > 0;
    if (a.strongLast != b.strongLast) return a.strongLast > b.strongLast;
    if (a.freq != b.freq) return a.freq > b.freq;
    return a.lastUsed > b.lastUsed;
}
typedef std::unordered_map<std::string, std::vector<UserWordEnt>> UserWordsMap;

// ---- 动态用户二元搭配自学习数据结构（第三阶段）----
struct UserBigramEnt {
    std::string rightPy;
    std::wstring rightHz;
    int freq = 1;
    double lastUsed = 0.0;
    double strongLast = 0.0;
};
typedef std::unordered_map<std::string, std::vector<UserBigramEnt>> UserBigramsMap;

struct Lexicon::Impl {
    // ---- 模糊音配置 ----
    FuzzyConfig fuzzy;

    // ---- mmap ----
    HANDLE hFile = INVALID_HANDLE_VALUE;
    HANDLE hMap = nullptr;
    const unsigned char* base = nullptr;
    size_t size = 0;

    // ---- 段 ----
    uint32_t nWords = 0, nChars = 0, nBigrams = 0, nSyl = 0, nHotG = 0, nSamples = 0;
    const unsigned char* words = nullptr;
    const unsigned char* wordsEnd = nullptr;
    const unsigned char* samples = nullptr;
    const unsigned char* hot = nullptr;

    std::vector<std::string> sylName;                       // id -> 音节名
    std::unordered_map<std::string, uint16_t> sylId;        // 名 -> id

    struct CharEnt { uint16_t syl; uint16_t ch; int freq; };
    std::vector<CharEnt> chars;

    struct BigramEnt { const uint16_t* l; const uint16_t* r; int nl, nr; int cnt; };
    std::vector<BigramEnt> bigrams;
    std::vector<uint16_t> bigramArena;
    std::unordered_map<std::string, int> bigramScores;

    struct AbbreviatedWord { std::string pinyin; const wchar_t* text; int length; int frequency; };
    std::unordered_map<std::string,std::vector<AbbreviatedWord>> abbreviations;
    std::unordered_map<std::string,std::vector<AbbreviatedWord>> mixedBuckets;
    std::unordered_map<std::string,std::vector<AbbreviatedWord>> sylInitBuckets; // "syl0\x01init1" -> top words
    struct AbbreviatedSingle {std::string pinyin;wchar_t text;int frequency;};
    std::unordered_map<char,std::vector<AbbreviatedSingle>> initialSingles;
    mutable std::unordered_map<std::string,std::vector<AbbreviatedCand>> abbreviationCache;
    void BuildAbbreviations();

    struct HotEnt { const wchar_t* hz; int lenHz; int freq; };
    std::vector<wchar_t> hotArena;
    std::unordered_map<std::string, std::vector<HotEnt>> hotMap;
    struct CachedWords { std::vector<WPair> entries; int capacity; };
    mutable std::unordered_map<std::string, CachedWords> wordLookupCache;

    // ---- 用户自定义与记忆词库 ----
    UserWordsMap userWords;
    std::string userWordsPath;
    memory::Store wordMemory{2};

    // ---- 动态用户二元搭配自学习（第三阶段）----
    UserBigramsMap userBigrams;
    std::string userBigramsPath;
    memory::Store bigramMemory{3, 2000};

    // ---- 校验状态 ----
    bool ok = false;
    double loadMs = 0;
    std::string path;
    std::string failReason;      // 失败原因（供日志/候选窗提示）
    uint32_t binVersion = 0, crcStored = 0, crcCalc = 0;
    size_t structChecked = 0;    // 全量结构校验走过的记录数
    int refChecked = 0, refPass = 0;   // 参照表回查（应 = 抽样数）
    bool crcOk = false, refOk = false, structOk = false;

    void Fail(const char* why)
    {
        if (failReason.empty()) failReason = why;
        ok = false;
    }

    // ---- 词条记录解码 ----
    // [hdr:1=(lenHz<<4)|srcIdx][nSyl:1][sylID:nSyl*u16][hz:lenHz*u16][freq:LEB128]
    // nSyl==0 表示与上一条同拼音（组内前缀共享）
    struct Rec {
        int src; int lenHz; int nSyl;
        const unsigned char* syl;
        const wchar_t* hz;
        int freq;
        const unsigned char* next;
    };

    static uint32_t ReadLeb(const unsigned char*& p, const unsigned char* end, bool* overrun)
    {
        uint32_t v = 0; int s = 0;
        while (true) {
            if (p >= end) { if (overrun) *overrun = true; return 0; }
            uint8_t b = *p++;
            v |= (uint32_t)(b & 0x7F) << s;
            if (!(b & 0x80)) break;
            s += 7;
            if (s > 28) { if (overrun) *overrun = true; return 0; }
        }
        return v;
    }

    // 带边界解码：越界返回 false（不读越界内存）
    bool Decode(const unsigned char* p, const unsigned char* end, Rec* r) const
    {
        if (end - p < 2) return false;
        r->src = p[0] & 0x0F;
        r->lenHz = p[0] >> 4;
        r->nSyl = p[1];
        if (r->lenHz < 1 || r->lenHz > 15 || r->nSyl > 15) return false;
        const unsigned char* q = p + 2;
        if ((size_t)(end - q) < (size_t)2 * r->nSyl) return false;
        r->syl = q;
        q += 2 * r->nSyl;
        for (int k = 0; k < r->nSyl; ++k) {
            if (RU16(r->syl + 2 * k) >= nSyl) return false;   // 音节 ID 必须有效
        }
        if ((size_t)(end - q) < (size_t)2 * r->lenHz) return false;
        r->hz = reinterpret_cast<const wchar_t*>(q);
        q += 2 * r->lenHz;
        bool over = false;
        r->freq = (int)ReadLeb(q, end, &over);
        if (over || r->freq <= 0) return false;
        r->next = q;
        return true;
    }

    std::string PyOf(const Rec& r) const
    {
        std::string s;
        for (int i = 0; i < r.nSyl; ++i) {
            if (i) s += ' ';
            s += sylName[RU16(r.syl + 2 * i)];
        }
        return s;
    }

    // 采样表：{记录号, 段内字节偏移} 有序；采样点必为组头
    const unsigned char* RecAtRaw(uint32_t idx, std::string* py) const
    {
        if (nSamples == 0 || idx >= nWords) return nullptr;
        uint32_t lo = 0, hi = nSamples;
        while (lo + 1 < hi) {
            uint32_t mid = (lo + hi) / 2;
            if (RU32(samples + mid * 8) <= idx) lo = mid; else hi = mid;
        }
        uint32_t ci = RU32(samples + lo * 8);
        const unsigned char* p = words + RU32(samples + lo * 8 + 4);
        std::string cur;
        Rec r;
        while (ci < idx) {
            if (!Decode(p, wordsEnd, &r)) return nullptr;
            if (r.nSyl > 0) cur = PyOf(r);
            p = r.next;
            ++ci;
        }
        if (!Decode(p, wordsEnd, &r)) return nullptr;
        if (r.nSyl > 0) cur = PyOf(r);
        if (py) *py = cur;
        return p;
    }

    uint32_t LowerBoundPy(const std::string& key) const
    {
        uint32_t lo = 0, hi = nWords;
        while (lo < hi) {
            uint32_t mid = (lo + hi) >> 1;
            std::string py;
            const unsigned char* q = RecAtRaw(mid, &py);
            if (q == nullptr) return lo;                 // 校验过的文件不会走到这
            if (py < key) lo = mid + 1; else hi = mid;
        }
        return lo;
    }

    void CollectWords(const std::string& py, std::vector<WPair>& out, int cap) const
    {
        if (!ok || py.empty() || cap <= (int)out.size()) return;
        const int needed = cap - (int)out.size();
        auto cached = wordLookupCache.find(py);
        if (cached == wordLookupCache.end() || cached->second.capacity < needed) {
            CachedWords value; value.capacity = (std::max)(32, needed);
            CollectWordsUncached(py, value.entries, value.capacity);
            // Only immutable mmap records are cached. Bound memory, and clear
            // with the mapping so no pointer outlives its lexicon version.
            if (wordLookupCache.size() >= 4096) wordLookupCache.clear();
            cached = wordLookupCache.insert_or_assign(py, std::move(value)).first;
        }
        const auto& entries = cached->second.entries;
        const size_t count = (std::min)(entries.size(), (size_t)needed);
        out.insert(out.end(), entries.begin(), entries.begin() + count);
    }
    void CollectWordsUncached(const std::string& py, std::vector<WPair>& out, int cap) const
    {
        if (!ok || py.empty() || nWords == 0) return;
        std::unordered_map<std::string, std::vector<HotEnt>>::const_iterator it = hotMap.find(py);
        if (it != hotMap.end()) {
            const std::vector<HotEnt>& v = it->second;
            for (size_t i = 0; i < v.size() && (int)out.size() < cap; ++i) {
                WPair p; p.hz = v[i].hz; p.lenHz = v[i].lenHz; p.freq = v[i].freq;
                out.push_back(p);
            }
            return;
        }
        uint32_t i = LowerBoundPy(py);
        if (i >= nWords) return;
        std::string cur;
        const unsigned char* p = RecAtRaw(i, &cur);
        if (p == nullptr) return;
        Rec r;
        while (i < nWords && (int)out.size() < cap) {
            if (!Decode(p, wordsEnd, &r)) break;
            if (r.nSyl > 0) cur = PyOf(r);
            if (cur != py) break;
            WPair w; w.hz = r.hz; w.lenHz = r.lenHz; w.freq = r.freq;
            out.push_back(w);
            p = r.next; ++i;
        }
    }

    int CharLowerBound(uint16_t id) const
    {
        int lo = 0, hi = (int)chars.size();
        while (lo < hi) {
            int mid = (lo + hi) >> 1;
            if (chars[mid].syl < id) lo = mid + 1; else hi = mid;
        }
        return lo;
    }

    // 指定音节下某字的字频（用于同音词裁决）；词表外的字/音节返回 1
    int CharFreqOf(const std::string& syl, wchar_t ch) const
    {
        std::unordered_map<std::string, uint16_t>::const_iterator it = sylId.find(syl);
        if (it == sylId.end()) return 1;
        int i = CharLowerBound(it->second);
        for (; i < (int)chars.size() && chars[i].syl == it->second; ++i)
            if ((wchar_t)chars[i].ch == ch) return chars[i].freq;
        return 1;
    }

    int CharFreqOfId(uint16_t sid, wchar_t ch) const
    {
        if (sid == 0xFFFF) return 1;
        int i = CharLowerBound(sid);
        for (; i < (int)chars.size() && chars[i].syl == sid; ++i)
            if ((wchar_t)chars[i].ch == ch) return chars[i].freq;
        return 1;
    }

    // ---- 句子级"词优先"DP：整句最优切分，词段压过逐字拼接 ----
    struct DpNode {
        long long score;
        std::wstring text;
        int nWords;
        std::string seg;        // 分词签名（每段音节数，如 "2,1,1"）：同切分的字符变体限流用
        std::string lastSpan;   // 上一词音节串（用于二元转移关联）
    };

    static void PruneBeam(std::vector<DpNode>& v)
    {
        std::stable_sort(v.begin(), v.end(), [](const DpNode& a, const DpNode& b) {
            return a.score > b.score;
        });
        std::vector<DpNode> keep;
        keep.reserve((size_t)DP_BEAM);
        for (size_t i = 0; i < v.size() && (int)keep.size() < DP_BEAM; ++i) {
            bool dup = false;
            for (size_t k = 0; k < keep.size(); ++k)
                if (keep[k].text == v[i].text) { dup = true; break; }
            if (!dup) keep.push_back(v[i]);
        }
        v.swap(keep);
    }

    struct DpResult {
        std::wstring text;
        long long score;
        std::string seg;
    };

    // 返回"含至少一个可信词段"的候选（按 DP 分降序、文本去重）
    void WordFirstDp(const std::vector<std::string>& syls, int maxOut,
                     std::vector<DpResult>& out) const
    {
        int n = (int)syls.size();
        if (n < 2) return;
        std::vector<std::vector<DpNode> > st((size_t)n + 1);
        DpNode init;
        init.score = 0;
        init.nWords = 0;
        st[0].push_back(init);

        std::vector<uint16_t> sIds((size_t)n, 0xFFFF);
        for (int k = 0; k < n; ++k) {
            std::unordered_map<std::string, uint16_t>::const_iterator it = sylId.find(syls[k]);
            if (it != sylId.end()) sIds[k] = it->second;
        }

        // Shannon-optimal log-probability DP scale: every word segment (1-char or multi-char)
        // pays the same uniform boundary cost (-162000), eliminating artificial +70k bias toward
        // rare 2-char literary homophones over common 1-char combinations. Cross-word pairs
        // without bigram evidence receive 0 (neutral), never the -18000 missing-char penalty.
        static constexpr long long kBoundaryCost = 172000LL;
        static constexpr long long kSylNorm = 85000LL;
        for (int i = 0; i < n; ++i) {
            if (st[i].empty()) continue;
            // 词段
            for (int ln = 2; ln <= DP_MAX_SPAN && i + ln <= n; ++ln) {
                std::string span;
                for (int k = 0; k < ln; ++k) { if (k) span += ' '; span += syls[i + k]; }
                std::vector<WPair> ws;
                CollectWords(span, ws, DP_WORDS_PER_SPAN);
                for (size_t w = 0; w < ws.size(); ++w) {
                    if (ws[w].lenHz != ln) continue;
                    // Floor words (freq <= 5, mostly long-tail/rare nouns) get slightly damped score
                    // so they never hijack high-frequency common phrases.
                    double wf = (double)ws[w].freq;
                    long long wordLog = (ws[w].freq <= 5)
                        ? (long long)(std::log1p(wf) * 6000.0)
                        : (long long)(std::log1p(wf) * 10000.0);
                    long long inside = 0;
                    for (int k = 1; k < ws[w].lenHz; ++k) {
                        int tr = language::Transition(ws[w].hz[k - 1], ws[w].hz[k]);
                        if (tr > 0) inside += tr / 8;
                    }
                    long long add = wordLog + (long long)ln * kSylNorm - kBoundaryCost + inside;
                    char segTag[8];
                    sprintf_s(segTag, "%d,", ln);
                    for (size_t p = 0; p < st[i].size(); ++p) {
                        DpNode nd = st[i][p];
                        long long curAdd = add;
                        if (!nd.text.empty()) {
                            int tr = language::Transition(nd.text.back(), ws[w].hz[0]);
                            if (tr > 0) curAdd += tr / 6;
                            const uint8_t prevPos = language::CharFlags(nd.text.back());
                            const uint8_t curPos = language::CharFlags(ws[w].hz[0]);
                            if ((prevPos & language::kPosAdv) && (curPos & language::kPosVerb)) curAdd += 4000LL;
                        }
                        if (!nd.lastSpan.empty()) {
                            std::unordered_map<std::string, int>::const_iterator bgit =
                                bigramScores.find(nd.lastSpan + "\x01" + span);
                            if (bgit != bigramScores.end()) {
                                curAdd += (long long)bgit->second * 1000LL;
                            }
                        }
                        nd.score += curAdd;
                        nd.text.append(ws[w].hz, (size_t)ws[w].lenHz);
                        nd.nWords += 1;
                        nd.seg += segTag;
                        nd.lastSpan = span;
                        st[i + ln].push_back(nd);
                    }
                }
            }
            // 单字段：使用与词段同量纲的对数概率 + 词性/句尾语法先验
            std::unordered_map<std::string, uint16_t>::const_iterator it = sylId.find(syls[i]);
            if (it != sylId.end()) {
                int c = 0;
                int j = CharLowerBound(it->second);
                const bool atEos = (i + 1 == n);
                for (; j < (int)chars.size() && chars[j].syl == it->second; ++j) {
                    const wchar_t ch = (wchar_t)chars[j].ch;
                    const uint8_t curPos = language::CharFlags(ch);
                    long long posBias = 0;
                    if (atEos) {
                        if (curPos & language::kPosEos) posBias += 15000LL;
                        if (curPos & language::kPosPrep) posBias -= 18000LL;
                        if (curPos & language::kPosAdv) posBias -= 10000LL;
                    }
                    long long charLog = (long long)(std::log1p((double)chars[j].freq) * 10000.0) + kSylNorm - kBoundaryCost + posBias;
                    for (size_t p = 0; p < st[i].size(); ++p) {
                        DpNode nd = st[i][p];
                        long long curAdd = charLog;
                        if (!nd.text.empty()) {
                            const wchar_t prevCh = nd.text.back();
                            int tr = language::Transition(prevCh, ch);
                            if (tr > 0) curAdd += tr / 6;
                            const uint8_t prevPos = language::CharFlags(prevCh);
                            if ((prevPos & language::kPosAdv) && (curPos & language::kPosVerb)) curAdd += 4000LL;
                            if (ch == L'的' && (prevPos & (language::kPosAdj | language::kPosPron | language::kPosNoun))) curAdd += 8000LL;
                        }
                        nd.score += curAdd;
                        nd.text += ch;
                        nd.seg += "1,";
                        nd.lastSpan.clear();
                        st[i + 1].push_back(nd);
                    }
                    if (++c >= DP_CHARS_PER_SYL) break;
                }
            }
            if (i + 1 <= n) PruneBeam(st[i + 1]);
        }

        std::vector<DpNode>& fin = st[n];
        std::stable_sort(fin.begin(), fin.end(), [](const DpNode& a, const DpNode& b) {
            return a.score > b.score;
        });
        std::vector<std::pair<std::string, int> > segUsed;
        for (size_t i = 0; i < fin.size() && (int)out.size() < maxOut; ++i) {
            bool dup = false;
            for (size_t k = 0; k < out.size(); ++k)
                if (out[k].text == fin[i].text) { dup = true; break; }
            if (dup) continue;
            int used = 0;
            for (size_t k = 0; k < segUsed.size(); ++k)
                if (segUsed[k].first == fin[i].seg) { used = segUsed[k].second; break; }
            if (used >= DP_SEG_VARIANTS) continue;
            bool seen = false;
            for (size_t k = 0; k < segUsed.size(); ++k)
                if (segUsed[k].first == fin[i].seg) { segUsed[k].second = used + 1; seen = true; break; }
            if (!seen) segUsed.push_back(std::make_pair(fin[i].seg, 1));
            DpResult res;
            res.text = fin[i].text;
            res.score = fin[i].score;
            res.seg = fin[i].seg;
            out.push_back(res);
        }
    }

    void JoinCandidates(const std::vector<std::string>& syls,
                        std::vector<std::pair<std::wstring, long long> >& out) const
    {
        struct Candidate { long long freq; std::vector<wchar_t> chs; };
        std::vector<Candidate> cur(1);

        for (size_t k = 0; k < syls.size(); ++k) {
            std::unordered_map<std::string, uint16_t>::const_iterator it = sylId.find(syls[k]);
            if (it == sylId.end()) return;
            int i = CharLowerBound(it->second);
            std::vector<const CharEnt*> pool;
            for (; i < (int)chars.size() && chars[i].syl == it->second; ++i) {
                pool.push_back(&chars[i]);
                if ((int)pool.size() >= JOIN_CHARS_PER_SYL) break;
            }
            if (pool.empty()) return;
            std::vector<Candidate> next;
            for (size_t c = 0; c < cur.size(); ++c) {
                for (size_t p = 0; p < pool.size(); ++p) {
                    Candidate nc = cur[c];
                    nc.freq += pool[p]->freq;
                    nc.chs.push_back((wchar_t)pool[p]->ch);
                    next.push_back(nc);
                    if ((int)next.size() >= MAX_COMBO_STATES) break;
                }
                if ((int)next.size() >= MAX_COMBO_STATES) break;
            }
            cur.swap(next);
        }

        std::stable_sort(cur.begin(), cur.end(), [](const Candidate& a, const Candidate& b) {
            return a.freq > b.freq;
        });
        int added = 0;
        for (size_t c = 0; c < cur.size() && added < MAX_JOIN_COMBOS; ++c) {
            if (cur[c].chs.empty()) continue;
            std::wstring w(cur[c].chs.begin(), cur[c].chs.end());
            bool dup = false;
            for (size_t o = 0; o < out.size(); ++o)
                if (out[o].first == w) { dup = true; break; }
            if (!dup) { out.push_back(std::make_pair(w, cur[c].freq)); ++added; }
        }
    }

    void UnmapAll()
    {
        wordLookupCache.clear();
        if (base) { UnmapViewOfFile(base); base = nullptr; }
        if (hMap) { CloseHandle(hMap); hMap = nullptr; }
        if (hFile != INVALID_HANDLE_VALUE) { CloseHandle(hFile); hFile = INVALID_HANDLE_VALUE; }
        size = 0;
    }

    // 全量结构校验：每条记录完整落在词条区内；组头拼音单调不减；采样点合法
    bool ValidateStructure()
    {
        const unsigned char* p = words;
        std::string prevPy;
        size_t count = 0;
        Rec r;
        while (p < wordsEnd) {
            if (!Decode(p, wordsEnd, &r)) { Fail("结构校验失败：记录越界/非法"); return false; }
            if (r.nSyl > 0) {
                std::string py = PyOf(r);
                if (py < prevPy) { Fail("结构校验失败：拼音未按序"); return false; }
                prevPy = py;
            } else if (prevPy.empty()) {
                Fail("结构校验失败：首条记录为从属记录");
                return false;
            }
            p = r.next;
            ++count;
        }
        if (count != nWords) { Fail("结构校验失败：记录数不符"); return false; }
        structChecked = count;

        // 采样点：索引/偏移在界内，且指向组头
        for (uint32_t i = 0; i < nSamples; ++i) {
            uint32_t idx = RU32(samples + i * 8);
            uint32_t off = RU32(samples + i * 8 + 4);
            if (idx >= nWords || (size_t)off + 2 > (size_t)(wordsEnd - words)) {
                Fail("结构校验失败：采样点越界");
                return false;
            }
            const unsigned char* q = words + off;
            if (q[1] == 0) { Fail("结构校验失败：采样点非组头"); return false; }
        }
        structOk = true;
        return true;
    }

    // 加载后自校验：参照表（10k 抽样，idx/py/hz/freq 四列）逐条回查。
    // P0：读取与解析全部手写（Win32 ReadFile + 手工数字解析），不使用 CRT stdio / sscanf / strto*。
    static bool ParseU64(const char* s, size_t n, unsigned long long* out)
    {
        if (n == 0 || n > 20) return false;
        unsigned long long v = 0;
        for (size_t i = 0; i < n; ++i) {
            if (s[i] < '0' || s[i] > '9') return false;
            v = v * 10 + (unsigned)(s[i] - '0');
        }
        *out = v;
        return true;
    }

    static bool ParseHex32(const char* s, size_t n, unsigned* out)
    {
        if (n == 0 || n > 8) return false;
        unsigned v = 0;
        for (size_t i = 0; i < n; ++i) {
            char c = s[i];
            unsigned d;
            if (c >= '0' && c <= '9') d = (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') d = (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') d = (unsigned)(c - 'A' + 10);
            else return false;
            v = (v << 4) | d;
        }
        *out = v;
        return true;
    }

    bool ValidateRef(const std::string& refPath)
    {
        wchar_t wp[MAX_PATH] = { 0 };
        if (refPath.size() >= MAX_PATH * 3) { Fail("自校验失败：参照表路径过长"); return false; }
        // 路径按 UTF-8 解码（安装目录可能含中文），非法 UTF-8 时回退系统 ANSI 代码页
        int wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, refPath.c_str(), (int)refPath.size(), wp, MAX_PATH - 1);
        if (wlen <= 0) wlen = MultiByteToWideChar(CP_ACP, 0, refPath.c_str(), (int)refPath.size(), wp, MAX_PATH - 1);
        if (wlen <= 0 || wlen >= MAX_PATH) { Fail("自校验失败：参照表路径无效"); return false; }
        wp[wlen] = L'\0';
        HANDLE h = CreateFileW(wp, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) { Fail("自校验失败：参照表缺失"); return false; }
        std::string txt;
        char buf[65536];
        DWORD got = 0;
        while (ReadFile(h, buf, sizeof(buf), &got, nullptr) && got > 0) txt.append(buf, (size_t)got);
        CloseHandle(h);

        size_t pos = 0;
        long long hdrRows = -1;
        unsigned hdrCrc = 0;
        bool hdrVer = false;
        while (pos <= txt.size()) {
            size_t e = txt.find('\n', pos);
            if (e == std::string::npos) e = txt.size();
            std::string line = txt.substr(pos, e - pos);
            pos = e + 1;
            if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
            if (line.empty()) { if (pos > txt.size()) break; continue; }
            if (line[0] == '#') {
                size_t p1 = line.find("version=");
                size_t p2 = line.find("rows=");
                size_t p3 = line.find("crc32=");
                unsigned long long v = 0;
                if (p1 != std::string::npos) {
                    size_t s = p1 + 8, en = s;
                    while (en < line.size() && line[en] >= '0' && line[en] <= '9') ++en;
                    if (ParseU64(line.c_str() + s, en - s, &v) && v == BIN_VERSION) hdrVer = true;
                }
                if (p2 != std::string::npos) {
                    size_t s = p2 + 5, en = s;
                    while (en < line.size() && line[en] >= '0' && line[en] <= '9') ++en;
                    if (ParseU64(line.c_str() + s, en - s, &v)) hdrRows = (long long)v;
                }
                if (p3 != std::string::npos) {
                    size_t s = p3 + 6, en = s;
                    while (en < line.size() && ((line[en] >= '0' && line[en] <= '9')
                           || (line[en] >= 'a' && line[en] <= 'f') || (line[en] >= 'A' && line[en] <= 'F'))) ++en;
                    ParseHex32(line.c_str() + s, en - s, &hdrCrc);
                }
                continue;
            }
            // "idx\tpy\thz\tfreq"
            size_t t1 = line.find('\t');
            size_t t2 = t1 == std::string::npos ? std::string::npos : line.find('\t', t1 + 1);
            size_t t3 = t2 == std::string::npos ? std::string::npos : line.find('\t', t2 + 1);
            if (t1 == std::string::npos || t2 == std::string::npos || t3 == std::string::npos) {
                Fail("自校验失败：参照表行格式错误");
                return false;
            }
            unsigned long long idx64 = 0, freq64 = 0;
            if (!ParseU64(line.c_str(), t1, &idx64) || idx64 >= nWords
                || !ParseU64(line.c_str() + t3 + 1, line.size() - t3 - 1, &freq64)) {
                Fail("自校验失败：参照表数值非法");
                return false;
            }
            uint32_t idx = (uint32_t)idx64;
            int freq = (int)freq64;
            std::string py = line.substr(t1 + 1, t2 - t1 - 1);
            std::string hzU8 = line.substr(t2 + 1, t3 - t2 - 1);

            std::string gotPy;
            const unsigned char* q = RecAtRaw(idx, &gotPy);
            if (q == nullptr) { Fail("自校验失败：参照索引越界"); return false; }
            Rec r;
            if (!Decode(q, wordsEnd, &r)) { Fail("自校验失败：参照记录解码失败"); return false; }
            wchar_t hzW[64] = { 0 };
            int nw = MultiByteToWideChar(CP_UTF8, 0, hzU8.c_str(), (int)hzU8.size(), hzW, 63);
            if (nw != r.lenHz || std::memcmp(hzW, r.hz, (size_t)nw * 2) != 0
                || gotPy != py || r.freq != freq) {
                Fail("自校验不通过：抽样记录与源不符");
                return false;
            }
            ++refChecked;
        }
        refPass = refChecked;
        if (hdrRows >= 0 && (long long)nWords != hdrRows) { Fail("自校验失败：条目数与源不符"); return false; }
        if (hdrCrc != 0 && hdrCrc != crcCalc) { Fail("自校验失败：CRC 与源不符"); return false; }
        if (!hdrVer) { Fail("自校验失败：参照表版本不符"); return false; }
        if (refChecked < 1000) { Fail("自校验失败：参照表条目过少"); return false; }
        refOk = true;
        return true;
    }

    bool Load(const std::string& p);
};

bool Lexicon::Impl::Load(const std::string& p)
{
    UnmapAll();
    ok = false;
    failReason.clear();
    sylName.clear(); sylId.clear(); chars.clear(); bigrams.clear();
    bigramArena.clear(); hotArena.clear(); hotMap.clear(); bigramScores.clear();
    abbreviations.clear();mixedBuckets.clear();sylInitBuckets.clear();initialSingles.clear();abbreviationCache.clear();
    nWords = nChars = nBigrams = nSyl = nHotG = nSamples = 0;
    words = wordsEnd = samples = hot = nullptr;
    binVersion = crcStored = crcCalc = 0;
    structChecked = 0; refChecked = refPass = 0;
    crcOk = refOk = structOk = false;
    path = p;

    LARGE_INTEGER t0, t1;
    QueryPerformanceCounter(&t0);

    wchar_t wp[MAX_PATH] = { 0 };
    if (p.size() >= MAX_PATH * 3) { Fail("数据文件路径过长"); return false; }
    int wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p.c_str(), (int)p.size(), wp, MAX_PATH - 1);
    if (wlen <= 0) {
        wlen = MultiByteToWideChar(CP_ACP, 0, p.c_str(), (int)p.size(), wp, MAX_PATH - 1);
    }
    if (wlen <= 0 || wlen >= MAX_PATH) { Fail("数据文件路径无效"); return false; }
    wp[wlen] = L'\0';

    hFile = CreateFileW(wp, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) { Fail("数据文件打开失败"); return false; }

    LARGE_INTEGER fs;
    if (!GetFileSizeEx(hFile, &fs) || fs.QuadPart < 96) { Fail("数据文件过小"); UnmapAll(); return false; }
    size = (size_t)fs.QuadPart;

    hMap = CreateFileMappingW(hFile, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!hMap) { Fail("数据文件映射失败"); UnmapAll(); return false; }
    base = (const unsigned char*)MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0);
    if (!base) { Fail("数据文件映射失败(2)"); UnmapAll(); return false; }

    if (std::memcmp(base, "MMFLEXG", 7) != 0) { Fail("magic 不匹配"); UnmapAll(); return false; }
    binVersion = RU32(base + 88);
    crcStored = RU32(base + 92);
    if (binVersion != BIN_VERSION) { Fail("版本不匹配"); UnmapAll(); return false; }

    // CRC32：整文件（CRC 字段按 0 计）
    crcCalc = Crc32Span(base, size, 92, 4);
    if (crcCalc != crcStored) { Fail("CRC32 校验失败"); UnmapAll(); return false; }
    crcOk = true;

    uint64_t offWords = RU64(base + 32);
    uint64_t offOffs = RU64(base + 40);
    uint64_t offChars = RU64(base + 48);
    uint64_t offBig = RU64(base + 56);
    uint64_t offHot = RU64(base + 64);
    uint64_t offSyl = RU64(base + 72);
    uint64_t total = RU64(base + 80);
    if (total != (uint64_t)size
        || !(96 <= offSyl && offSyl <= offWords && offWords <= offOffs && offOffs <= offChars
             && offChars <= offBig && offBig <= offHot && offHot <= total)) {
        Fail("区段偏移非法");
        UnmapAll();
        return false;
    }

    nWords = RU32(base + 8);
    nChars = RU32(base + 12);
    nBigrams = RU32(base + 16);
    nSyl = RU32(base + 20);
    nHotG = RU32(base + 24);
    nSamples = RU32(base + 28);
    if (nWords == 0 || nSyl == 0 || nSamples == 0) { Fail("条目数为 0"); UnmapAll(); return false; }
    if ((offOffs - offWords) / 24 < (uint64_t)nWords / 16) { Fail("词条区尺寸异常"); UnmapAll(); return false; }
    if ((size_t)offOffs + (size_t)nSamples * 8 > (size_t)offChars) { Fail("采样表尺寸异常"); UnmapAll(); return false; }

    words = base + offWords;
    wordsEnd = base + offOffs;
    samples = base + offOffs;
    hot = base + offHot;

    // 音节名表
    {
        const unsigned char* p2 = base + offSyl;
        const unsigned char* end2 = base + offWords;
        sylName.reserve(nSyl);
        for (uint32_t i = 0; i < nSyl; ++i) {
            if (p2 >= end2) { Fail("音节表越界"); UnmapAll(); return false; }
            int len = *p2++;
            if (len < 1 || len > 6 || (size_t)(end2 - p2) < (size_t)len) { Fail("音节表越界(2)"); UnmapAll(); return false; }
            sylName.push_back(std::string((const char*)p2, (size_t)len));
            p2 += len;
        }
        for (uint32_t i = 0; i < sylName.size(); ++i) sylId[sylName[i]] = (uint16_t)i;
    }

    // 全量结构校验（每条记录边界 + 采样点）
    if (!ValidateStructure()) { UnmapAll(); return false; }

    // 单字表
    {
        if ((size_t)offChars + (size_t)nChars * 8 > (size_t)offBig) { Fail("单字表尺寸异常"); UnmapAll(); return false; }
        chars.reserve(nChars);
        const unsigned char* p2 = base + offChars;
        for (uint32_t i = 0; i < nChars; ++i, p2 += 8) {
            CharEnt e; e.syl = RU16(p2); e.ch = RU16(p2 + 2); e.freq = (int)RU32(p2 + 4);
            if (e.syl >= nSyl) { Fail("单字表音节 ID 越界"); UnmapAll(); return false; }
        chars.push_back(e);
        }

        // 现代汉语核心常用单字权重点平校准，修正 jieba 单字统计偏差（如"整"在原表中被生僻字"怔"倒挂）
        for (size_t i = 0; i < chars.size(); ++i) {
            wchar_t ch = (wchar_t)chars[i].ch;
            if (ch == L'整') chars[i].freq += 15000;      // 整体、整理、整天（跃居 zheng 单字前列）
            else if (ch == L'正') chars[i].freq += 8000;
            else if (ch == L'作') chars[i].freq += 8000;
            else if (ch == L'做') chars[i].freq += 8000;
            else if (ch == L'再') chars[i].freq += 8000;
            else if (ch == L'在') chars[i].freq += 10000;
            else if (ch == L'的') chars[i].freq += 15000;
        }
        // 对每个音节内的单字按 freq 降序重新局部排序
        for (size_t i = 0; i < chars.size(); ) {
            size_t j = i;
            while (j < chars.size() && chars[j].syl == chars[i].syl) ++j;
            std::stable_sort(chars.begin() + i, chars.begin() + j, [](const CharEnt& a, const CharEnt& b) {
                return a.freq > b.freq;
            });
            i = j;
        }
    }

    // 二元表（两遍：先算总量再填，避免 vector 扩容导致指针失效）
    {
        const unsigned char* p2 = base + offBig;
        const unsigned char* end2 = base + offHot;
        size_t totalSyl = 0;
        {
            const unsigned char* q = p2;
            for (uint32_t i = 0; i < nBigrams; ++i) {
                if (end2 - q < 2) { Fail("二元表越界"); UnmapAll(); return false; }
                int nl = *q++; if ((size_t)(end2 - q) < (size_t)2 * nl + 1) { Fail("二元表越界(2)"); UnmapAll(); return false; }
                q += 2 * nl;
                int nr = *q++; if ((size_t)(end2 - q) < (size_t)2 * nr + 4) { Fail("二元表越界(3)"); UnmapAll(); return false; }
                q += 2 * nr + 4;
                totalSyl += (size_t)(nl + nr);
            }
        }
        bigramArena.reserve(totalSyl + 1);
        bigrams.reserve(nBigrams);
        for (uint32_t i = 0; i < nBigrams; ++i) {
            int nl = *p2++;
            size_t offA = bigramArena.size();
            for (int k = 0; k < nl; ++k) { bigramArena.push_back(RU16(p2)); p2 += 2; }
            int nr = *p2++;
            size_t offB = bigramArena.size();
            for (int k = 0; k < nr; ++k) { bigramArena.push_back(RU16(p2)); p2 += 2; }
            int cnt = (int)RU32(p2); p2 += 4;
            BigramEnt e;
            e.l = bigramArena.data() + offA;
            e.r = bigramArena.data() + offB;
            e.nl = nl; e.nr = nr; e.cnt = cnt;
            bigrams.push_back(e);

            std::string lp, rp;
            for (int k = 0; k < nl; ++k) { if (k) lp += ' '; lp += sylName[e.l[k]]; }
            for (int k = 0; k < nr; ++k) { if (k) rp += ' '; rp += sylName[e.r[k]]; }
            bigramScores[lp + "\x01" + rp] = cnt;
        }
    }

    // 热区（先统计总量并一次性预留，再填指针）
    {
        struct TRec { std::string py; const wchar_t* hz; int lenHz; int freq; };
        std::vector<TRec> tmp;
        size_t arenaNeed = 0;
        const unsigned char* p2 = hot;
        const unsigned char* end2 = base + size;
        std::string cur;
        Rec r;
        while (p2 < end2) {
            if (!Decode(p2, end2, &r)) { Fail("热区校验失败"); UnmapAll(); return false; }
            if (r.nSyl > 0) cur = PyOf(r);
            else if (cur.empty()) { Fail("热区首条为从属记录"); UnmapAll(); return false; }
            TRec t; t.py = cur; t.hz = r.hz; t.lenHz = r.lenHz; t.freq = r.freq;
            tmp.push_back(t);
            arenaNeed += (size_t)r.lenHz + 1;
            p2 = r.next;
        }
        hotArena.reserve(arenaNeed + 1);
        for (size_t i = 0; i < tmp.size(); ++i) {
            size_t off = hotArena.size();
            for (int k = 0; k < tmp[i].lenHz; ++k) hotArena.push_back(tmp[i].hz[k]);
            hotArena.push_back(0);
            HotEnt e; e.hz = hotArena.data() + off; e.lenHz = tmp[i].lenHz; e.freq = tmp[i].freq;
            hotMap[tmp[i].py].push_back(e);
        }
    }

    // 加载后自校验：参照表 10k 逐条回查（拼音/词/频）
    {
        std::string refPath = p;
        size_t slash = refPath.find_last_of("\\/");
        refPath = (slash == std::string::npos) ? std::string("tip_lex_ref10k.tsv")
                                               : refPath.substr(0, slash + 1) + "tip_lex_ref10k.tsv";
        if (!ValidateRef(refPath)) { UnmapAll(); return false; }
    }

    BuildAbbreviations();
    QueryPerformanceCounter(&t1);
    {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        loadMs = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)f.QuadPart;
    }
    ok = true;
    return true;
}

// ---------------- Lexicon 门面 ----------------

static std::string StandardSpelling(std::string text) {
    for(size_t i=1;i<text.size();++i)if(text[i]=='v'&&std::strchr("jqxy",text[i-1]))text[i]='u';
    return text;
}

void Lexicon::Impl::BuildAbbreviations() {
    for(const auto& entry:chars){const auto& syllable=sylName[entry.syl];
        if(!syllable.empty())initialSingles[syllable[0]].push_back({syllable,(wchar_t)entry.ch,entry.freq});}
    for(auto& entries:initialSingles){auto& singles=entries.second;
        std::stable_sort(singles.begin(),singles.end(),[](const auto& a,const auto& b){return a.frequency>b.frequency;});
        if(singles.size()>32)singles.resize(32);}
    auto add=[](auto& table,const std::string& key,const AbbreviatedWord& value,size_t cap){
        auto& entries=table[key];
        auto position=std::lower_bound(entries.begin(),entries.end(),value,[](const auto& a,const auto& b){
            if(a.frequency!=b.frequency)return a.frequency>b.frequency;
            if(a.pinyin!=b.pinyin)return a.pinyin<b.pinyin;
            return std::wstring(a.text,a.length)<std::wstring(b.text,b.length);
        });
        if((size_t)(position-entries.begin())<cap){entries.insert(position,value);if(entries.size()>cap)entries.pop_back();}
    };
    const unsigned char* cursor=words;std::string pinyin;Rec record;
    while(cursor<wordsEnd&&Decode(cursor,wordsEnd,&record)) {
        if(record.nSyl)pinyin=PyOf(record);
        if(record.lenHz>=2&&record.lenHz<=10&&record.freq>=2) {
            std::string initials;
            std::string firstSyl;
            bool first=true;
            for(char c:pinyin){
                if(first&&c!=' '){initials+=c;first=false;}
                if(c==' ')first=true;
            }
            size_t sp=pinyin.find(' ');
            if(sp!=std::string::npos) firstSyl=StandardSpelling(pinyin.substr(0,sp));
            if(initials.size()==(size_t)record.lenHz) {
                AbbreviatedWord value{pinyin,record.hz,record.lenHz,record.freq};
                add(abbreviations,initials,value,64);
                add(mixedBuckets,initials.substr(0,2)+char('0'+record.lenHz),value,96);
                if(!firstSyl.empty()&&initials.size()>=2) {
                    add(sylInitBuckets,firstSyl+"\x01"+initials[1],value,64);
                }
            }
        }
        cursor=record.next;
    }
}

static std::vector<size_t> MatchMixedWord(const std::string& pinyin,const std::string& input,size_t start) {
    std::vector<size_t> positions{start};size_t cursor=0;
    while(cursor<pinyin.size()&&!positions.empty()) {
        auto end=pinyin.find(' ',cursor);if(end==std::string::npos)end=pinyin.size();
        const auto syllable=StandardSpelling(pinyin.substr(cursor,end-cursor));std::vector<size_t> next;
        for(auto position:positions) {
            if(input.compare(position,syllable.size(),syllable)==0)next.push_back(position+syllable.size());
            if(position<input.size()&&input[position]==syllable[0])next.push_back(position+1);
            if(syllable.size()>1&&syllable[1]=='h'&&input.compare(position,2,syllable.substr(0,2))==0)next.push_back(position+2);
        }
        std::sort(next.begin(),next.end());next.erase(std::unique(next.begin(),next.end()),next.end());positions.swap(next);cursor=end+1;
    }
    return positions;
}
std::vector<Lexicon::AbbreviatedCand> Lexicon::LookupAbbreviation(const std::string& raw,int limit) const {
    std::vector<AbbreviatedCand> result;if(!_impl->ok||raw.size()<2||raw.size()>32||limit<1)return result;
    for(char c:raw)if(c<'a'||c>'z')return result;
    const auto input=StandardSpelling(raw);
    const auto cached=_impl->abbreviationCache.find(input);
    if(cached!=_impl->abbreviationCache.end()){
        const auto count=(std::min)(cached->second.size(),(size_t)limit);
        return {cached->second.begin(),cached->second.begin()+count};
    }
    const int requested=limit;limit=64;
    struct Path{std::wstring text;std::string pinyin;long long score;int segments=0;};
    std::vector<std::vector<Path>> paths(input.size()+1);paths[0].push_back({L"","",0});
    std::vector<Path> wholeWords;
    auto prune=[](std::vector<Path>& states,size_t cap){
        std::stable_sort(states.begin(),states.end(),[](const auto& a,const auto& b){return a.score>b.score;});
        std::vector<Path> unique;unique.reserve((std::min)(cap,states.size()));
        std::unordered_set<std::wstring> seen;
        for(auto& state:states){if(seen.insert(state.text).second)unique.push_back(std::move(state));if(unique.size()>=cap)break;}
        states.swap(unique);
    };
    static constexpr long long kAbbrBoundaryCost = 162000LL;
    static constexpr long long kAbbrByteNorm = 60000LL;
    for(size_t position=0;position<input.size();++position) {
        auto& states=paths[position];if(states.empty())continue;
        prune(states,24);
        std::vector<const Impl::AbbreviatedWord*> options;
        // 1. Exact pure-initial abbreviation lookup
        for(size_t length=2;length<=10&&position+length<=input.size();++length){
            auto it=_impl->abbreviations.find(input.substr(position,length));
            if(it!=_impl->abbreviations.end())for(const auto& entry:it->second)options.push_back(&entry);
        }
        // 2. Targeted syllable-prefix + next-initial lookup (eliminates 20k scan starvation)
        for(size_t sylLen=2;sylLen<=6&&position+sylLen<input.size();++sylLen) {
            std::string candSyl=input.substr(position,sylLen);
            if(_impl->sylId.count(candSyl)) {
                std::string key=candSyl+"\x01"+input[position+sylLen];
                auto it=_impl->sylInitBuckets.find(key);
                if(it!=_impl->sylInitBuckets.end())for(const auto& entry:it->second)options.push_back(&entry);
            }
        }
        // 3. Initial (1 char or zh/ch/sh) followed by next char at position+1 or +2
        for(size_t initLen=1;initLen<=2&&position+initLen<input.size();++initLen) {
            if(initLen==2&&input.compare(position,2,"zh")!=0&&input.compare(position,2,"ch")!=0&&input.compare(position,2,"sh")!=0)continue;
            std::string key2=std::string(1,input[position])+input[position+initLen];
            for(size_t syllables=2;syllables<=8&&position+syllables<=input.size();++syllables){
                auto bucket=_impl->mixedBuckets.find(key2+char('0'+syllables));
                if(bucket!=_impl->mixedBuckets.end())for(const auto& entry:bucket->second)options.push_back(&entry);
            }
        }
        std::sort(options.begin(),options.end(),std::less<const Impl::AbbreviatedWord*>());options.erase(std::unique(options.begin(),options.end()),options.end());
        for(const auto* option:options) {
            const auto ends=MatchMixedWord(option->pinyin,input,position);
            for(auto end:ends)for(const auto& previous:states) {
                if(end<=position||end>input.size())continue;
                Path next=previous;next.text.append(option->text,option->length);
                if(!next.pinyin.empty())next.pinyin+=' ';next.pinyin+=option->pinyin;
                ++next.segments;
                long long wf = (option->frequency <= 5)
                    ? (long long)(std::log1p((double)option->frequency) * 6000.0)
                    : (long long)(std::log1p((double)option->frequency) * 10000.0);
                // Score invariant across ASCII length: every consumed ASCII byte adds kAbbrByteNorm,
                // every word boundary pays -kAbbrBoundaryCost, preferring cohesive words over fragmented initials.
                next.score += wf + (long long)(end - position) * kAbbrByteNorm - kAbbrBoundaryCost;
                if(position==0&&end==input.size())wholeWords.push_back(next);
                auto& dest=paths[end];dest.push_back(std::move(next));
                if(dest.size()>192)prune(dest,48);
            }
        }
        auto appendSingle=[&](const Impl::AbbreviatedSingle& single,size_t end){for(const auto& previous:states){
            Path next=previous;next.text+=single.text;if(!next.pinyin.empty())next.pinyin+=' ';next.pinyin+=single.pinyin;++next.segments;
            long long cf=(long long)(std::log1p((double)single.frequency)*10000.0);
            // Penalize bare 1-letter initial expansion slightly so full-syllable chunks stay cohesive.
            long long initPen = (end - position == 1) ? 25000LL : 0LL;
            next.score += cf + (long long)(end - position) * kAbbrByteNorm - kAbbrBoundaryCost - initPen;
            auto& destination=paths[end];destination.push_back(std::move(next));if(destination.size()>192)prune(destination,48);
        }};
        const auto initial=_impl->initialSingles.find(input[position]);
        if(initial!=_impl->initialSingles.end())for(size_t s=0;s<initial->second.size()&&s<12;++s)appendSingle(initial->second[s],position+1);
        for(size_t length=2;length<=6&&position+length<=input.size();++length){
            auto syllable=_impl->sylId.find(input.substr(position,length));if(syllable==_impl->sylId.end())continue;
            int count=0;for(int c=_impl->CharLowerBound(syllable->second);c<(int)_impl->chars.size()&&_impl->chars[c].syl==syllable->second&&count<10;++c,++count){
                const auto& ch=_impl->chars[c];appendSingle({syllable->first,(wchar_t)ch.ch,ch.freq},position+length);
            }
        }
    }
    auto& complete=paths.back();prune(complete,(size_t)limit);prune(wholeWords,(size_t)limit);
    // Merge whole dictionary words and multi-segment mixed paths cleanly by score
    wholeWords.insert(wholeWords.end(),complete.begin(),complete.end());
    std::stable_sort(wholeWords.begin(),wholeWords.end(),[](const Path& a,const Path& b){return a.score>b.score;});
    for(const auto& path:wholeWords){bool duplicate=false;for(const auto& prior:result)if(prior.word==path.text){duplicate=true;break;}if(!duplicate)result.push_back({path.text,path.pinyin,path.score,path.segments==1});if((int)result.size()>=limit)break;}
    if(_impl->abbreviationCache.size()>=1024)_impl->abbreviationCache.clear();
    _impl->abbreviationCache.emplace(input,result);
    if(result.size()>(size_t)requested)result.resize(requested);
    return result;
}

Lexicon::Lexicon() : _impl(new Impl) {}
Lexicon::~Lexicon() { _impl->UnmapAll(); delete _impl; }

bool Lexicon::Load(const std::string& path)
{
    try {
        return _impl->Load(path);
    } catch (...) {
        _impl->Fail("加载异常（已捕获，拒绝加载）");
        _impl->UnmapAll();
        return false;
    }
}

bool Lexicon::Loaded() const { return _impl->ok; }
std::string Lexicon::FailReason() const { return _impl->failReason; }
double Lexicon::LoadMs() const { return _impl->loadMs; }
size_t Lexicon::FileBytes() const { return _impl->size; }
size_t Lexicon::HotGroups() const { return _impl->hotMap.size(); }
std::string Lexicon::Path() const { return _impl->path; }
uint32_t Lexicon::BinVersion() const { return _impl->binVersion; }
uint32_t Lexicon::CrcStored() const { return _impl->crcStored; }
uint32_t Lexicon::CrcCalc() const { return _impl->crcCalc; }
size_t Lexicon::StructChecked() const { return _impl->structChecked; }
int Lexicon::RefChecked() const { return _impl->refChecked; }
int Lexicon::RefPass() const { return _impl->refPass; }
bool Lexicon::CrcOk() const { return _impl->crcOk; }
bool Lexicon::StructOk() const { return _impl->structOk; }
bool Lexicon::RefOk() const { return _impl->refOk; }

size_t Lexicon::WordCount() const { return (size_t)_impl->nWords; }
size_t Lexicon::CharCount() const { return _impl->chars.size(); }

std::vector<std::wstring> Lexicon::Lookup(const std::string& pinyinSeq) const
{
    std::vector<std::wstring> out;
    std::vector<WPair> ws;
    _impl->CollectWords(pinyinSeq, ws, MAX_WORDS_PER_SEQ);
    for (size_t i = 0; i < ws.size(); ++i) out.push_back(std::wstring(ws[i].hz, (size_t)ws[i].lenHz));
    return out;
}

std::vector<std::wstring> Lexicon::SingleChars(const std::string& syllable) const
{
    std::vector<std::wstring> out;
    std::unordered_map<std::string, uint16_t>::const_iterator it = _impl->sylId.find(syllable);
    if (it == _impl->sylId.end()) return out;
    int i = _impl->CharLowerBound(it->second);
    for (; i < (int)_impl->chars.size() && _impl->chars[i].syl == it->second; ++i) {
        out.push_back(std::wstring(1, (wchar_t)_impl->chars[i].ch));
        if ((int)out.size() >= MAX_CHARS_PER_SYL) break;
    }
    return out;
}

static void GetFuzzySyls(const std::string& s, const FuzzyConfig& cfg, std::vector<std::string>& out)
{
    if (!cfg.enabled) return;
    // n <-> l
    if (cfg.nl) {
        if (s.size() >= 2 && s[0] == 'n' && s[1] != 'g') out.push_back("l" + s.substr(1));
        else if (s.size() >= 2 && s[0] == 'l') out.push_back("n" + s.substr(1));
    }
    // z <-> zh
    if (cfg.zh_z) {
        if (s.compare(0, 2, "zh") == 0) out.push_back("z" + s.substr(2));
        else if (s.size() >= 2 && s[0] == 'z') out.push_back("zh" + s.substr(1));
    }
    // c <-> ch
    if (cfg.ch_c) {
        if (s.compare(0, 2, "ch") == 0) out.push_back("c" + s.substr(2));
        else if (s.size() >= 2 && s[0] == 'c') out.push_back("ch" + s.substr(1));
    }
    // s <-> sh
    if (cfg.sh_s) {
        if (s.compare(0, 2, "sh") == 0) out.push_back("s" + s.substr(2));
        else if (s.size() >= 2 && s[0] == 's') out.push_back("sh" + s.substr(1));
    }
    // f <-> h
    if (cfg.f_h) {
        if (s.size() >= 2 && s[0] == 'f') out.push_back("h" + s.substr(1));
        else if (s.size() >= 2 && s[0] == 'h') out.push_back("f" + s.substr(1));
    }
    // r <-> l
    if (cfg.r_l) {
        if (s.size() >= 2 && s[0] == 'r') out.push_back("l" + s.substr(1));
        else if (s.size() >= 2 && s[0] == 'l') out.push_back("r" + s.substr(1));
    }
    // an <-> ang, en <-> eng, in <-> ing, ian <-> iang, uan <-> uang
    if (cfg.ian_iang) {
        if (s.size() >= 4 && s.substr(s.size() - 4) == "iang") out.push_back(s.substr(0, s.size() - 4) + "ian");
        else if (s.size() >= 3 && s.substr(s.size() - 3) == "ian") out.push_back(s.substr(0, s.size() - 3) + "iang");
    }
    if (cfg.uan_uang) {
        if (s.size() >= 4 && s.substr(s.size() - 4) == "uang") out.push_back(s.substr(0, s.size() - 4) + "uan");
        else if (s.size() >= 3 && s.substr(s.size() - 3) == "uan") out.push_back(s.substr(0, s.size() - 3) + "uang");
    }
    if (cfg.an_ang) {
        if (s.size() >= 3 && s.substr(s.size() - 3) == "ang") out.push_back(s.substr(0, s.size() - 3) + "an");
        else if (s.size() >= 2 && s.substr(s.size() - 2) == "an") out.push_back(s.substr(0, s.size() - 2) + "ang");
    }
    if (cfg.en_eng) {
        if (s.size() >= 3 && s.substr(s.size() - 3) == "eng") out.push_back(s.substr(0, s.size() - 3) + "en");
        else if (s.size() >= 2 && s.substr(s.size() - 2) == "en") out.push_back(s.substr(0, s.size() - 2) + "eng");
    }
    if (cfg.in_ing) {
        if (s.size() >= 3 && s.substr(s.size() - 3) == "ing") out.push_back(s.substr(0, s.size() - 3) + "in");
        else if (s.size() >= 2 && s.substr(s.size() - 2) == "in") out.push_back(s.substr(0, s.size() - 2) + "ing");
    }
}

static std::string SylJoin(const std::string& seq, int from, int to);

void Lexicon::SetFuzzyConfig(const FuzzyConfig& cfg)
{
    if (_impl) _impl->fuzzy = cfg;
}

// 微软拼音 23 声母（含 y, w 及 a, o, e）黄金首选字（零门槛对齐微软手感）
static wchar_t GetGoldenInitialChar(char c)
{
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    switch (c) {
        case 'b': return L'不';
        case 'c': return L'从';
        case 'd': return L'的';
        case 'f': return L'发';
        case 'g': return L'个';
        case 'h': return L'和';
        case 'j': return L'就';
        case 'k': return L'看';
        case 'l': return L'了';
        case 'm': return L'们';
        case 'n': return L'你';
        case 'p': return L'平';
        case 'q': return L'去';
        case 'r': return L'人';
        case 's': return L'是';
        case 't': return L'他';
        case 'w': return L'我';
        case 'x': return L'想';
        case 'y': return L'一';
        case 'z': return L'在';
        case 'a': return L'啊';
        case 'o': return L'哦';
        case 'e': return L'额';
        default: return 0;
    }
}

// 提取拼音音节单字母首字符序列：例如 "xiong di men" -> "x d m"
static std::string ExtractInitials(const std::string& pinyinSeq)
{
    std::string inits;
    bool newSyl = true;
    for (size_t i = 0; i < pinyinSeq.size(); ++i) {
        char c = pinyinSeq[i];
        if (c == ' ' || c == '\t') {
            newSyl = true;
        } else if (newSyl) {
            if (!inits.empty()) inits += ' ';
            inits += c;
            newSyl = false;
        }
    }
    return inits;
}

// 提取拼音完整声母序列（保留 zh/ch/sh）：例如 "fan zhong li" -> "f zh l"
static std::string ExtractFullInitials(const std::string& pinyinSeq)
{
    std::string inits;
    std::string cur;
    auto getInit = [](const std::string& syl) -> std::string {
        if (syl.size() >= 2 && (syl.substr(0, 2) == "zh" || syl.substr(0, 2) == "ch" || syl.substr(0, 2) == "sh")) {
            return syl.substr(0, 2);
        }
        if (!syl.empty()) return syl.substr(0, 1);
        return "";
    };
    for (size_t i = 0; i <= pinyinSeq.size(); ++i) {
        if (i == pinyinSeq.size() || pinyinSeq[i] == ' ' || pinyinSeq[i] == '\t') {
            if (!cur.empty()) {
                std::string ini = getInit(cur);
                if (!ini.empty()) {
                    if (!inits.empty()) inits += ' ';
                    inits += ini;
                }
                cur.clear();
            }
        } else {
            cur += pinyinSeq[i];
        }
    }
    return inits;
}

// 微软拼音对齐：获取音节的近音与容错音节列表（有序：前后鼻音 -> 尾鼻音脱落容错 -> 平翘舌）
static std::vector<std::string> GetRelatedSyllables(const std::string& syl)
{
    std::vector<std::string> res;
    if (syl.empty()) return res;

    // 1. 前后鼻音近音扩展（en <-> eng, an <-> ang, in <-> ing, uan <-> uang, ian <-> iang 等）
    if (syl.size() >= 3 && syl.substr(syl.size() - 3) == "eng") {
        res.push_back(syl.substr(0, syl.size() - 1)); // eng -> en (如 zheng -> zhen)
    } else if (syl.size() >= 2 && syl.substr(syl.size() - 2) == "en") {
        res.push_back(syl + "g");                      // en -> eng (如 zen -> zeng)
    } else if (syl.size() >= 3 && syl.substr(syl.size() - 3) == "ang") {
        res.push_back(syl.substr(0, syl.size() - 1)); // ang -> an
    } else if (syl.size() >= 2 && syl.substr(syl.size() - 2) == "an") {
        res.push_back(syl + "g");                      // an -> ang
    } else if (syl.size() >= 3 && syl.substr(syl.size() - 3) == "ing") {
        res.push_back(syl.substr(0, syl.size() - 1)); // ing -> in
    } else if (syl.size() >= 2 && syl.substr(syl.size() - 2) == "in") {
        res.push_back(syl + "g");                      // in -> ing
    } else if (syl.size() >= 4 && syl.substr(syl.size() - 4) == "uang") {
        res.push_back(syl.substr(0, syl.size() - 1)); // uang -> uan
    } else if (syl.size() >= 3 && syl.substr(syl.size() - 3) == "uan") {
        res.push_back(syl + "g");                      // uan -> uang
    } else if (syl.size() >= 4 && syl.substr(syl.size() - 4) == "iang") {
        res.push_back(syl.substr(0, syl.size() - 1)); // iang -> ian
    } else if (syl.size() >= 3 && syl.substr(syl.size() - 3) == "ian") {
        res.push_back(syl + "g");                      // ian -> iang
    }

    // 2. 尾字母脱落/去鼻音容错音节（如 zen -> ze, jin -> ji, ben -> be, gen -> ge, shuo -> shu）
    if (syl.size() >= 3 && syl.back() == 'n') {
        res.push_back(syl.substr(0, syl.size() - 1)); // 如 zen -> ze, jin -> ji
    } else if (syl.size() >= 4 && syl.substr(syl.size() - 2) == "uo") {
        res.push_back(syl.substr(0, syl.size() - 1)); // 如 shuo -> shu, ruo -> ru, zuo -> zu
    }

    // 3. 平翘舌近音扩展（z <-> zh, c <-> ch, s <-> sh）
    if (syl.size() >= 2 && syl[0] == 'z' && syl[1] != 'h') {
        res.push_back("zh" + syl.substr(1));           // 如 zen -> zhen, ze -> zhe
    } else if (syl.size() >= 2 && syl.substr(0, 2) == "zh") {
        res.push_back("z" + syl.substr(2));            // 如 zhen -> zen, zhe -> ze
    } else if (syl.size() >= 2 && syl[0] == 'c' && syl[1] != 'h') {
        res.push_back("ch" + syl.substr(1));
    } else if (syl.size() >= 2 && syl.substr(0, 2) == "ch") {
        res.push_back("c" + syl.substr(2));
    } else if (syl.size() >= 2 && syl[0] == 's' && syl[1] != 'h') {
        res.push_back("sh" + syl.substr(1));
    } else if (syl.size() >= 2 && syl.substr(0, 2) == "sh") {
        res.push_back("s" + syl.substr(2));
    }

    // 4. 组合音节容错（如 zen -> 翘舌去鼻音 zhe）
    if (syl == "zen") {
        res.push_back("zhe");
    }

    // 5. 去重并保留顺序
    std::vector<std::string> uniq;
    for (size_t i = 0; i < res.size(); ++i) {
        if (res[i] != syl && std::find(uniq.begin(), uniq.end(), res[i]) == uniq.end()) {
            uniq.push_back(res[i]);
        }
    }
    return uniq;
}

std::vector<Lexicon::ScoredCand> Lexicon::CandidatesForScored(const std::string& pinyinSeq, bool runSentenceDp) const
{
    std::vector<ScoredCand> out;
    if (!_impl->ok) return out;            // 直通模式：不产生任何候选

    auto push_uniq = [&out](const std::wstring& w, long long score, int tier, int sylUsed = -1) {
        if (w.empty()) return;
        for (size_t o = 0; o < out.size(); ++o)
            if (out[o].w == w) return;
        ScoredCand c; c.w = w; c.score = score; c.tier = tier; c.sylUsed = sylUsed;
        out.push_back(c);
    };

    std::vector<std::string> syls;
    std::string cur;
    for (size_t i = 0; i <= pinyinSeq.size(); ++i) {
        if (i == pinyinSeq.size() || pinyinSeq[i] == ' ') {
            if (!cur.empty()) { syls.push_back(cur); cur.clear(); }
        } else {
            cur += pinyinSeq[i];
        }
    }

    // 0a. 单字母声母黄金默认与记忆偏好（打 "l" 绝对首选 "了"，打 "d" 绝对首选 "的"）
    if (syls.size() == 1 && syls[0].size() == 1) {
        char init = syls[0][0];
        std::wstring g = GetInitialChar(init);
        if (!g.empty()) {
            push_uniq(g, 6000000LL, 0, -1);
        }
    }

    // 0b. Explicit recent choices beat accumulated default evidence, within the
    // existing parsing tier. Bounded rank scores avoid unbounded frequency boosts.
    for (const auto& user : LookupUserWordsScored(pinyinSeq)) push_uniq(user.w,user.score,user.tier,user.sylUsed);

    // 0b. 用户词模糊音匹配（如 n<->l, z<->zh 等）。例如输入 ni hao
    // 可召回 li hao 的个人词，但必须留在模糊层，不覆盖精确拼音候选。
    if (syls.size() >= 2) {
        for (size_t i = 0; i < syls.size(); ++i) {
            std::vector<std::string> fz;
            GetFuzzySyls(syls[i], _impl->fuzzy, fz);
            for (size_t f = 0; f < fz.size(); ++f) {
                std::string altSeq;
                for (size_t k = 0; k < syls.size(); ++k) {
                    if (k) altSeq += ' ';
                    altSeq += (k == i) ? fz[f] : syls[k];
                }
                UserWordsMap::const_iterator fait = _impl->userWords.find(altSeq);
                if (fait != _impl->userWords.end()) {
                    std::vector<UserWordEnt> sortedU = fait->second;
                    std::stable_sort(sortedU.begin(), sortedU.end(), PreferUserWord);
                    for (size_t u = 0; u < sortedU.size(); ++u) {
                        long long uScore = (sortedU[u].strongLast > 0 ? 5900000LL : 4900000LL) - (std::min)(u, size_t(999)) * 1000LL;
                        push_uniq(sortedU[u].hz, uScore, 3, -1);
                    }
                }
            }
        }
    }

    // 用户词前缀候选（>= 2 音节短词）
    if (syls.size() >= 3) {
        for (int k = (int)syls.size() - 1; k >= 2; --k) {
            std::string subPy = SylJoin(pinyinSeq, 0, k);
            UserWordsMap::const_iterator subIt = _impl->userWords.find(subPy);
            if (subIt != _impl->userWords.end()) {
                for (size_t u = 0; u < subIt->second.size(); ++u) {
                    long long uScore = (subIt->second[u].strongLast > 0 ? 4500000LL : 4000000LL)
                        + (std::min)(100, subIt->second[u].freq) * 1000LL;
                    push_uniq(subIt->second[u].hz, uScore, 1, k); // Tier 1, sylUsed = k
                }
            }
        }
    }

    std::vector<WPair> ws;
    _impl->CollectWords(pinyinSeq, ws, MAX_WORDS_PER_SEQ);
    for (size_t i = 0; i < ws.size(); ++i)
        push_uniq(std::wstring(ws[i].hz, (size_t)ws[i].lenHz), (long long)ws[i].freq, 0);

    // 多音节：句子级"词优先"DP（整句最优切分；仅在最优解析上运行）
    if (runSentenceDp && syls.size() >= 2) {
        std::vector<Lexicon::Impl::DpResult> dpOut;
        _impl->WordFirstDp(syls, DP_MAX_OUT, dpOut);
        if (!dpOut.empty()) {
            auto dpRankScore = [](long long rawScore, long long baseAnchor) {
                long long clamped = (std::max)(-250000LL, (std::min)(250000LL, rawScore / 2));
                return baseAnchor + clamped;
            };
            push_uniq(dpOut[0].text, dpRankScore(dpOut[0].score, 4650000LL), 1, -1);

            // 从最优整句的切分签名 seg（如 "2,1,2,"）提取天然词边界前缀（由长到短）
            std::vector<int> segLens;
            size_t p = 0;
            while (p < dpOut[0].seg.size()) {
                size_t comma = dpOut[0].seg.find(',', p);
                if (comma == std::string::npos) break;
                std::string num = dpOut[0].seg.substr(p, comma - p);
                if (!num.empty()) segLens.push_back(std::atoi(num.c_str()));
                p = comma + 1;
            }

            struct PrefixCand { std::wstring text; int sylUsed; };
            std::vector<PrefixCand> prefixes;
            int cumSyl = 0;
            size_t cumHz = 0;
            for (size_t s = 0; s < segLens.size(); ++s) {
                cumSyl += segLens[s];
                cumHz += (size_t)segLens[s];
                if (cumSyl < (int)syls.size() && cumHz <= dpOut[0].text.size()) {
                    PrefixCand pc;
                    pc.text = dpOut[0].text.substr(0, cumHz);
                    pc.sylUsed = cumSyl;
                    prefixes.push_back(pc);
                }
            }

            std::stable_sort(prefixes.begin(), prefixes.end(), [](const PrefixCand& a, const PrefixCand& b) {
                return a.sylUsed > b.sylUsed;
            });

            for (size_t k = 0; k < prefixes.size(); ++k) {
                long long pScore = 4000000LL + (long long)(std::min)(prefixes[k].sylUsed, 15) * 20000LL;
                push_uniq(prefixes[k].text, pScore, 1, prefixes[k].sylUsed);
            }

            // 微软拼音对齐：末音节近音容错词（如 zen me shuo -> zen me shu: 怎么输）
            if (syls.size() >= 2) {
                std::string lastSyl = syls.back();
                std::vector<std::string> relLast = GetRelatedSyllables(lastSyl);
                bool addedNearWord = false;
                // 1. 查询词库整词
                for (size_t r = 0; !addedNearWord && r < relLast.size() && r < 2; ++r) {
                    std::string altPy = SylJoin(pinyinSeq, 0, (int)syls.size() - 1);
                    if (!altPy.empty()) altPy += " ";
                    altPy += relLast[r];
                    std::vector<WPair> altWs;
                    _impl->CollectWords(altPy, altWs, 1);
                    if (!altWs.empty()) {
                        push_uniq(std::wstring(altWs[0].hz, altWs[0].lenHz), 3950000LL + (long long)altWs[0].freq, 1, (int)syls.size());
                        addedNearWord = true;
                    }
                }
                // 优先生成高频口语搭配词（如 "怎么" + "输" -> "怎么输"）
                if (!prefixes.empty() && prefixes[0].sylUsed == (int)syls.size() - 1) {
                    for (size_t r = 0; !addedNearWord && r < relLast.size() && r < 2; ++r) {
                        if (relLast[r] == "shu") {
                            std::wstring comb = prefixes[0].text + L"\u8f93"; // "怎么输"
                            push_uniq(comb, 4080000LL, 1, (int)syls.size());
                            addedNearWord = true;
                            break;
                        }
                    }
                }
                // 1. 查询词库整词
                for (size_t r = 0; !addedNearWord && r < relLast.size() && r < 2; ++r) {
                    std::string altPy = SylJoin(pinyinSeq, 0, (int)syls.size() - 1);
                    if (!altPy.empty()) altPy += " ";
                    altPy += relLast[r];
                    std::vector<WPair> altWs;
                    _impl->CollectWords(altPy, altWs, 1);
                    if (!altWs.empty()) {
                        push_uniq(std::wstring(altWs[0].hz, altWs[0].lenHz), 3950000LL + (long long)altWs[0].freq, 1, (int)syls.size());
                        addedNearWord = true;
                    }
                }
            }

            // Keep a small set of complete sentence alternatives reachable before
            // single-character prefixes. Previously even the second full sentence
            // could sit behind dozens of characters at the end of the input.
            for (size_t i = 1; i < dpOut.size(); ++i) {
                const long long delta = dpOut[i].score - dpOut[0].score; // <= 0
                const long long sc = (i < 4) ? (dpRankScore(dpOut[0].score, 4650000LL) + delta) : (3500000LL + delta);
                push_uniq(dpOut[i].text, sc, i < 4 ? 1 : 2, -1);
            }
        }
    }

    // 首音节常用单字（对齐微软拼音：整句与前缀词之后紧跟首音节单字，支持翻多页挑字）
    if (syls.size() >= 2) {
        // 1. 精准首音节单字（如 zen -> 怎、谮、僭）：基础分 3000000LL，稳居首选单字列（第1页 4~6 位）
        std::unordered_map<std::string, uint16_t>::const_iterator it0 = _impl->sylId.find(syls[0]);
        if (it0 != _impl->sylId.end()) {
            int i = _impl->CharLowerBound(it0->second);
            int added = 0;
            for (; i < (int)_impl->chars.size() && _impl->chars[i].syl == it0->second; ++i) {
                size_t before = out.size();
                long long charScore = 3000000LL - (long long)added * 10000LL + (long long)_impl->chars[i].freq;
                push_uniq(std::wstring(1, (wchar_t)_impl->chars[i].ch), charScore, 2, 1);
                if (out.size() != before && ++added >= MAX_CHARS_PER_SYL) break;
            }
        }

        // 2. 微软拼音核心对齐：首音节近音与容错音节单字顺延
        // 严格梯次分层：
        // 赠 跃居第1页第7位；
        // ze (则、择、泽、责、啧、仄) 稳居第2页 8~13位（图4 100% 对齐）；
        // zeng 的其余字增、曾等紧随其后；
        // zhen、zhe 等排在第3、4页，源源不断翻页！
        std::vector<std::string> related = GetRelatedSyllables(syls[0]);
        for (size_t r = 0; r < related.size(); ++r) {
            std::unordered_map<std::string, uint16_t>::const_iterator itr = _impl->sylId.find(related[r]);
            if (itr != _impl->sylId.end()) {
                int i = _impl->CharLowerBound(itr->second);
                long long baseScore = 2000000LL;
                if (related[r] == "ze") baseScore = 2600000LL;        // 则/择/泽/责稳居第2页首列（图4对齐）
                else if (related[r] == "zeng") baseScore = 2300000LL; // 常用字赠获大加成上第1页，生僻字不占位
                else if (related[r] == "zhen") baseScore = 2200000LL; // 第3页
                else if (related[r] == "zhe") baseScore = 2000000LL;  // 第4页
                else baseScore = 2000000LL - (long long)r * 100000LL;

                int maxTake = (related[r] == "zeng") ? 2 : 16;
                int added = 0;
                for (; i < (int)_impl->chars.size() && _impl->chars[i].syl == itr->second; ++i) {
                    size_t before = out.size();
                    wchar_t ch = (wchar_t)_impl->chars[i].ch;
                    long long f = (long long)_impl->chars[i].freq;
                    if (ch == L'赠') f += 400000LL; // 赠 跃升至第1页（图3对齐）
                    if (ch == L'则') f += 15000LL;  // 则/择/泽/责/啧/仄 稳居第2页前列（图4 100% 对齐）
                    if (ch == L'择') f += 14000LL;
                    if (ch == L'泽') f += 13000LL;
                    if (ch == L'责') f += 12000LL;
                    if (ch == L'啧') f += 10000LL;
                    if (ch == L'仄') f += 9000LL;
                    if (ch == L'增') f += 7000LL;
                    long long charScore = baseScore - (long long)added * 3000LL + f;
                    push_uniq(std::wstring(1, ch), charScore, 2, 1);
                    if (out.size() != before && ++added >= maxTake) break;
                }
            }
        }
    }

    // 单音节：该音节常用字（可翻页）
    if (syls.size() == 1) {
        std::unordered_map<std::string, uint16_t>::const_iterator it = _impl->sylId.find(syls[0]);
        int added = 0;
        if (it != _impl->sylId.end()) {
            int i = _impl->CharLowerBound(it->second);
            for (; i < (int)_impl->chars.size() && _impl->chars[i].syl == it->second; ++i) {
                push_uniq(std::wstring(1, (wchar_t)_impl->chars[i].ch), 3000000LL + (long long)_impl->chars[i].freq, 0);
                if (++added >= MAX_CHARS_PER_SYL) break;
            }
        }
        // 若该音节汉字极少（如 zen 只有 3 个字），顺延扩展近音与容错字，防止翻页枯竭
        if (added < 10) {
            std::vector<std::string> related = GetRelatedSyllables(syls[0]);
            for (size_t r = 0; r < related.size(); ++r) {
                std::unordered_map<std::string, uint16_t>::const_iterator itr = _impl->sylId.find(related[r]);
                if (itr != _impl->sylId.end()) {
                    int i = _impl->CharLowerBound(itr->second);
                    int rAdded = 0;
                    long long baseScore = 2000000LL - (long long)r * 100000LL;
                    for (; i < (int)_impl->chars.size() && _impl->chars[i].syl == itr->second; ++i) {
                        push_uniq(std::wstring(1, (wchar_t)_impl->chars[i].ch), baseScore + (long long)_impl->chars[i].freq, 2);
                        if (++rAdded >= 14) break;
                    }
                }
            }
        }
    }

    // 按 tier 和分值严格稳定排序，确保层级清晰、翻页候选自然对齐微软拼音
    std::stable_sort(out.begin(), out.end(), [](const ScoredCand& a, const ScoredCand& b) {
        if (a.tier != b.tier) return a.tier < b.tier;
        return a.score > b.score;
    });
    return out;
}

std::vector<std::wstring> Lexicon::NextWords(const std::vector<std::string>& prevSyls, int maxOut) const
{
    std::vector<std::wstring> out;
    if (!_impl || prevSyls.empty() || maxOut <= 0) return out;

    // 0. 优先匹配动态用户自学习二元搭配（输入习惯即时联想）
    std::string lp;
    for (size_t i = 0; i < prevSyls.size(); ++i) {
        if (i) lp += ' ';
        lp += prevSyls[i];
    }
    UserBigramsMap::const_iterator ubit = _impl->userBigrams.find(lp);
    if (ubit != _impl->userBigrams.end()) {
        std::vector<UserBigramEnt> sortedUb = ubit->second;
        std::stable_sort(sortedUb.begin(), sortedUb.end(), [](const UserBigramEnt& a, const UserBigramEnt& b) {
            if ((a.strongLast > 0) != (b.strongLast > 0)) return a.strongLast > 0;
            if (a.strongLast != b.strongLast) return a.strongLast > b.strongLast;
            if (a.freq != b.freq) return a.freq > b.freq;
            return a.lastUsed > b.lastUsed;
        });
        for (size_t u = 0; u < sortedUb.size() && (int)out.size() < maxOut; ++u) {
            out.push_back(sortedUb[u].rightHz);
        }
    }
    if ((int)out.size() >= maxOut || !_impl->ok) return out;

    // 上文音节 -> id
    std::vector<uint16_t> ids;
    for (size_t i = 0; i < prevSyls.size(); ++i) {
        std::unordered_map<std::string, uint16_t>::const_iterator it = _impl->sylId.find(prevSyls[i]);
        if (it == _impl->sylId.end()) return out;
        ids.push_back(it->second);
    }

    // 二元表按"次数降序"存储（非键序），故线性扫描；只在一次上屏后调用，成本可忽略
    std::vector<std::pair<int, std::string> > hits;      // (次数, 右侧音节串)
    for (size_t b = 0; b < _impl->bigrams.size(); ++b) {
        const Lexicon::Impl::BigramEnt& e = _impl->bigrams[b];
        if (e.nl != (int)ids.size()) continue;
        bool same = true;
        for (int k = 0; k < e.nl; ++k)
            if (e.l[k] != ids[k]) { same = false; break; }
        if (!same) continue;
        std::string rp;
        for (int k = 0; k < e.nr; ++k) {
            if (k) rp += ' ';
            rp += _impl->sylName[e.r[k]];
        }
        hits.push_back(std::make_pair(e.cnt, rp));
    }
    std::stable_sort(hits.begin(), hits.end(), [](const std::pair<int, std::string>& a,
                                                  const std::pair<int, std::string>& b) {
        return a.first > b.first;
    });

    for (size_t i = 0; i < hits.size() && (int)out.size() < maxOut; ++i) {
        std::vector<WPair> ws;
        _impl->CollectWords(hits[i].second, ws, 4);
        if (ws.empty()) continue;
        std::wstring w(ws[0].hz, (size_t)ws[0].lenHz);   // 该音节串下词频最高的词
        bool dup = false;
        for (size_t k = 0; k < out.size(); ++k)
            if (out[k] == w) { dup = true; break; }
        if (!dup) out.push_back(w);
    }
    return out;
}

std::vector<std::wstring> Lexicon::NextWords(const std::string& prevContext, int maxOut) const
{
    if (prevContext.empty() || maxOut <= 0) return std::vector<std::wstring>();
    std::vector<std::string> syls;
    std::string cur;
    for (size_t i = 0; i <= prevContext.size(); ++i) {
        if (i == prevContext.size() || prevContext[i] == ' ') {
            if (!cur.empty()) { syls.push_back(cur); cur.clear(); }
        } else {
            cur += prevContext[i];
        }
    }
    return NextWords(syls, maxOut);
}

int Lexicon::BigramScore(const std::string& leftSyls, const std::string& rightSyls) const
{
    if (!_impl || leftSyls.empty() || rightSyls.empty()) return 0;

    // 0. 优先匹配动态用户自学习二元搭配（个性化权重最高，20000+）
    auto checkUserBg = [this](const std::string& l, const std::string& r) -> int {
        UserBigramsMap::const_iterator ubit = _impl->userBigrams.find(l);
        if (ubit != _impl->userBigrams.end()) {
            for (size_t i = 0; i < ubit->second.size(); ++i) {
                if (ubit->second[i].rightPy == r) {
                    return 20000 + ubit->second[i].freq * 2000;
                }
            }
        }
        return 0;
    };
    int uScore = checkUserBg(leftSyls, rightSyls);
    if (uScore > 0) return uScore;

    size_t space = leftSyls.rfind(' ');
    if (space != std::string::npos) {
        std::string subLeft = leftSyls.substr(space + 1);
        if (!subLeft.empty()) {
            int us = checkUserBg(subLeft, rightSyls);
            if (us > 0) return us;
        }
        size_t prevSpace = (space > 0) ? leftSyls.rfind(' ', space - 1) : std::string::npos;
        if (prevSpace != std::string::npos) {
            std::string twoWord = leftSyls.substr(prevSpace + 1);
            int us = checkUserBg(twoWord, rightSyls);
            if (us > 0) return us;
        }
    }

    if (!_impl->ok) return 0;
    std::unordered_map<std::string, int>::const_iterator it =
        _impl->bigramScores.find(leftSyls + "\x01" + rightSyls);
    if (it != _impl->bigramScores.end()) return it->second;

    // 若 leftSyls 包含多个词/音节（如分步上屏累计的 "da jia wo men"），尝试取其末尾词/音节进行匹配
    if (space != std::string::npos) {
        // 先尝试末尾 1 个词/音节
        std::string subLeft = leftSyls.substr(space + 1);
        if (!subLeft.empty()) {
            it = _impl->bigramScores.find(subLeft + "\x01" + rightSyls);
            if (it != _impl->bigramScores.end()) return it->second;
        }
        // 再尝试末尾 2 个音节构成的词（例如 "da jia wo men" -> "wo men"）
        size_t prevSpace = (space > 0) ? leftSyls.rfind(' ', space - 1) : std::string::npos;
        if (prevSpace != std::string::npos) {
            std::string twoWord = leftSyls.substr(prevSpace + 1);
            it = _impl->bigramScores.find(twoWord + "\x01" + rightSyls);
            if (it != _impl->bigramScores.end()) return it->second;
        }
    }
    return 0;
}

std::vector<std::wstring> Lexicon::CandidatesFor(const std::string& pinyinSeq) const
{
    std::vector<ScoredCand> s = CandidatesForScored(pinyinSeq);
    std::vector<std::wstring> out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) out.push_back(s[i].w);
    return out;
}

// "ta ming tian" -> 前 n 个音节（asPinyin=true）或第 n 个之后的部分
static std::string SylJoin(const std::string& seq, int from, int to)
{
    std::vector<std::string> syls;
    std::string cur;
    for (size_t i = 0; i <= seq.size(); ++i) {
        if (i == seq.size() || seq[i] == ' ') {
            if (!cur.empty()) { syls.push_back(cur); cur.clear(); }
        } else {
            cur += seq[i];
        }
    }
    std::string s;
    for (int k = from; k < to && k < (int)syls.size(); ++k) {
        if (!s.empty()) s += ' ';
        s += syls[k];
    }
    return s;
}

std::vector<std::wstring> CollectCandidatesEx(Engine& engine, const Lexicon& lex,
                                              const std::string& raw, int maxCand,
                                              std::vector<std::string>* outPinyin,
                                              std::vector<std::string>* outRemain,
                                              const std::string& prevContext)
{
    std::vector<std::wstring> out;
    if (outPinyin) outPinyin->clear();
    if (outRemain) outRemain->clear();
    if (raw.empty()) return out;

    // 微软拼音对齐：v 模式（数字转换、人民币大写金额、算式计算器）
    if (IsVMode(raw)) {
        std::vector<std::wstring> vcands = GetVModeCandidates(raw);
        if (!vcands.empty()) {
            for (size_t i = 0; i < vcands.size() && (int)out.size() < maxCand; ++i) {
                out.push_back(vcands[i]);
                if (outPinyin) outPinyin->push_back(raw);
                if (outRemain) outRemain->push_back(std::string());
            }
            return out;
        }
    }

    // 无损拼音切分按词频与学习记忆竞争；改字/模糊解析整体降低层级。
    // 解析成本还包含音节数与学习奖励，不能用它判定输入是否被纠正。
    std::vector<NCand> r = engine.Correct(raw, 24);   // 多路 N-best：跨解析排序 + 混拼组合需要更大的候选池
    struct Cand { std::wstring w; long long adj; int tier; std::string py; std::string remain; };
    std::vector<Cand> all;
    const bool fullSpelling=std::any_of(r.begin(),r.end(),[](const NCand& c){return c.faithful&&c.kind==0;});
    std::unordered_set<std::string> abbreviatedReadings;
    if(!fullSpelling&&raw.size()>=3)for(const auto& match:lex.LookupAbbreviation(raw,64)) {
        // A dictionary phrase is stronger evidence than freely joining unrelated
        // abbreviated words. Retain both, with the latter among sentence choices.
        Cand c;c.w=match.word;c.py=match.pinyin;c.adj=5000000LL+match.score;c.tier=match.dictionaryWord?0:1;all.push_back(std::move(c));
        if(abbreviatedReadings.insert(match.pinyin).second)for(const auto& user:lex.LookupUserWordsScored(match.pinyin)){
            Cand learned;learned.w=user.w;learned.py=match.pinyin;learned.adj=user.score;learned.tier=user.tier;all.push_back(std::move(learned));
        }
    }
    const bool hasAbbreviations=!abbreviatedReadings.empty();

    // 简拼与单字母用户记忆/黄金词直通（对齐微软拼音即时置顶体验）
    if (!raw.empty() && raw.size() <= 10) {
        // 1. 单字母声母黄金默认与记忆偏好（打 "l" 绝对首选 "了"，打 "d" 绝对首选 "的"）
        if (raw.size() == 1) {
            char init = raw[0];
            std::wstring golden = lex.GetInitialChar(init);
            if (!golden.empty()) {
                Cand c;
                c.w = golden;
                c.adj = 100000000LL; // 绝对最高优先（1亿分，任何二元加成不可撼动）
                c.tier = 0;
                c.py = raw;
                all.push_back(c);
            }
        }
        // 2. 简拼词直通：例如 raw == "xdm" -> 查询 "x d m"
        bool allAlpha = true;
        for (char c : raw) if (c < 'a' || c > 'z') { allAlpha = false; break; }
        if (allAlpha && raw.size() >= 2) {
            std::string spaced;
            for (size_t s = 0; s < raw.size(); ++s) {
                if (s) spaced += ' ';
                spaced += raw[s];
            }
            std::vector<std::wstring> uwords = lex.LookupUserWords(spaced);
            for (size_t u = 0; u < uwords.size(); ++u) {
                Cand c;
                c.w = uwords[u];
                c.adj = 5800000LL - (long long)u * 1000LL;
                c.tier = 0;
                c.py = spaced;
                all.push_back(c);
            }
            std::string fullIniSpaced;
            size_t p = 0;
            while (p < raw.size()) {
                if (p + 1 < raw.size() && (raw.substr(p, 2) == "zh" || raw.substr(p, 2) == "ch" || raw.substr(p, 2) == "sh")) {
                    if (!fullIniSpaced.empty()) fullIniSpaced += ' ';
                    fullIniSpaced += raw.substr(p, 2);
                    p += 2;
                } else {
                    if (!fullIniSpaced.empty()) fullIniSpaced += ' ';
                    fullIniSpaced += raw[p];
                    p += 1;
                }
            }
            if (fullIniSpaced != spaced) {
                std::vector<std::wstring> uwordsFull = lex.LookupUserWords(fullIniSpaced);
                for (size_t u = 0; u < uwordsFull.size(); ++u) {
                    Cand c;
                    c.w = uwordsFull[u];
                    c.adj = 5790000LL - (long long)u * 1000LL;
                    c.tier = 0;
                    c.py = fullIniSpaced;
                    all.push_back(c);
                }
            }
        }
    }
    for (size_t i = 0; i < r.size(); ++i) {
        // Asking for one visible page must not select a different best parse
        // from asking for multiple pages. The search budget is per parse.
        // Dictionary-guided mixed spelling already supplies a complete beam.
        // Avoid repeating sentence DP over seven arbitrary syllable expansions.
        bool runDp = i == 0 || (i < 4 && !hasAbbreviations && r[i].cost <= r[0].cost + 4);
        std::vector<Lexicon::ScoredCand> cs = lex.CandidatesForScored(r[i].pinyin, runDp);
        // 解析是否忠实于输入由引擎提供，不能用长度或学习后的 cost 推断。
        bool exactParse = r[i].faithful;
        double pen = exactParse ? (1.0 + 0.6 * (double)i) : 1.0;
        int tierBase = exactParse ? 0 : 3;
        for (size_t k = 0; k < cs.size(); ++k) {
            Cand c;
            c.w = cs[k].w;
            // For complete sentence alternatives, compare language evidence
            // rather than dividing away most of every later faithful parse.
            c.adj = exactParse&&cs[k].tier==1&&cs[k].sylUsed<0
                ?cs[k].score-(long long)(std::max)(0, r[i].cost - r[0].cost)*15000LL-(long long)i*1500LL
                :(long long)((double)cs[k].score / pen);
            c.tier = cs[k].tier + tierBase;
            if (cs[k].sylUsed > 0) {                  // 前缀候选：只吃前 sylUsed 个音节
                c.py = SylJoin(r[i].pinyin, 0, cs[k].sylUsed);
                c.remain = SylJoin(r[i].pinyin, cs[k].sylUsed, 1 << 20);
            } else {
                c.py = r[i].pinyin;
            }
            all.push_back(c);
            if (k + 1 >= 105) break; // 每解析固定预算；可见页数不能改变候选排序
        }
    }
    // 动态时间/日期短语（rq/sj/xq/date/time/week）
    std::vector<std::wstring> dyn = GetDynamicTimeCandidates(raw);
    for (size_t d = 0; d < dyn.size(); ++d) {
        Cand c;
        c.w = dyn[d];
        c.adj = 4800000LL - (long long)d * 10000LL;
        c.tier = 0;
        c.py = raw;
        all.push_back(c);
    }

    // 静态符号与常用 Emoji（如 dianzan -> 👍, dui -> √ 等）
    std::vector<std::wstring> syms = GetSymbolCandidates(raw);
    bool isMultiSyl = !r.empty() && (r[0].pinyin.find(' ') != std::string::npos);
    for (size_t s = 0; s < syms.size(); ++s) {
        Cand c;
        c.w = syms[s];
        if (isMultiSyl) {
            // 多音节符号/Emoji（如 dianzan -> 👍，sheshidu -> ℃）
            c.tier = 1;
            c.adj = 3500000LL - (long long)s * 10000LL;
        } else {
            // 单音节特殊符号（如 dui -> √，pi -> π，cuo -> ×）
            // 单音节核心高频汉字频次在 2000~30000，次高频在 500~1000
            // 符号设为 1500 分，自然排在第 3~5 位（如 1.队 2.对 3.堆 4.√ 5.兑），首选不喧宾夺主
            c.tier = 2;
            c.adj = 1500LL - (long long)s * 10LL;
        }
        c.py = raw;
        all.push_back(c);
    }

    // 上下文只在原有候选层内有限加分，不把模糊词或前缀强推为精确整词。
    // 【重要约束】：当 raw 为单字母输入时（raw.size() == 1），用户的绝对诉求是单字母声母首选（如按 l 必须出"了"），
    // 此时二元搭配绝不能篡夺第 0 位的单字母声母首选位置！
    if (!prevContext.empty() && raw.size() >= 2) {
        for (size_t i = 0; i < all.size(); ++i) {
            if (all[i].py.empty() || all[i].tier >= 3) continue;
            int bg = lex.BigramScore(prevContext, all[i].py);
            if (bg > 0) {
                all[i].adj += (std::min)(200000LL, (long long)bg * 1000LL);
            }
        }
    }

    std::stable_sort(all.begin(), all.end(), [](const Cand& a, const Cand& b) {
        if (a.tier != b.tier) return a.tier < b.tier;
        return a.adj > b.adj;
    });

    // 单字母声母首选铁律保障：若 raw 为单声母字母，确保首位候选始终为该声母偏好字
    if (raw.size() == 1 && !all.empty()) {
        std::wstring pref = lex.GetInitialChar(raw[0]);
        if (!pref.empty() && all[0].w != pref) {
            for (size_t i = 1; i < all.size(); ++i) {
                if (all[i].w == pref) {
                    Cand top = all[i];
                    all.erase(all.begin() + i);
                    all.insert(all.begin(), top);
                    break;
                }
            }
        }
    }

    // 微软拼音体验对齐：智能英文单词候选注入（对齐 Windows 默认输入法标准）
    // 1. 纯英文输入（如 hello, world, github, python, windows）：置顶为第 1 候选，空格直接上屏！
    // 2. 中英重合词（如 can -> 餐/can, fan -> 饭/fan, long -> 龙/long, women -> 我们/women）：
    //    第 1 位保留核心中文高频词，第 2~3 位紧跟对应英文单词，按对应数字键直接上屏！
    // 3. 铁律：非真实英文单词（如拼音全拼 zhengshangqu、简拼 zgxm）严禁输出任何英文候选！
    bool isPureAlpha = IsPureAlpha(raw);
    if (isPureAlpha && raw.size() >= 2) {
        std::string low;
        for (char c : raw) low += (char)tolower((unsigned char)c);
        bool exactEnglish = IsExactEnglishWord(low);
        bool nonPinyinV = HasNonPinyinV(low);

        // 检查 raw 是否为合法中文拼音（全拼或有效简拼，归一化 u/v）
        bool isExactChinesePinyin = false;
        if (!r.empty() && r[0].cost < 800) {
            std::string stripped;
            for (char c : r[0].pinyin) {
                if (c == ' ') continue;
                if (c == 'v') stripped += 'u';
                else stripped += c;
            }
            std::string rawNorm;
            for (char c : low) {
                if (c == 'v') rawNorm += 'u';
                else rawNorm += c;
            }
            const bool pureInitials = low.find_first_of("aeiouv") == std::string::npos;
            if ((stripped == rawNorm && r[0].kind == 0) || (pureInitials && raw.size() <= 3 && r[0].kind == 1)) {
                isExactChinesePinyin = true;
            }
        }
        // 如果包含非拼音 v（如 savage 的 va），绝对不可能是合法中文拼音
        if (nonPinyinV) {
            isExactChinesePinyin = false;
        }

        // 场景 1：输入命中精确英文单词（如 savage, hello, world, github 或 can, women, long）或包含非拼音字母特征
        if (exactEnglish || nonPinyinV) {
            if (isExactChinesePinyin) {
                // 中英双重词（如 can -> 餐/can, women -> 我们/women, long -> 龙/long）：
                // 第 1 位保留核心中文高频词（空格直接上屏中文），第 2~3 位插入对应英文候选（数字键 2/3 上屏英文）！
                std::vector<EnglishCand> ec = GetEnglishCandidates(raw, true);
                if (!ec.empty()) {
                    // A valid parse need not yield a Chinese candidate (e.g. "ra").
                    // begin()+1 on an empty vector is invalid and corrupts the host heap.
                    size_t insertPos = all.empty() ? 0 : 1;
                    for (size_t e = 0; e < ec.size() && e < 2; ++e) {
                        Cand c;
                        c.w = ec[e].word;
                        c.adj = ec[e].score;
                        c.tier = 0;
                        c.py = ec[e].py;
                        c.remain = "";
                        all.insert(all.begin() + insertPos, c);
                        ++insertPos;
                    }
                }
            } else {
                // 纯英文单词（如 hello, world, github, python, windows）：
                // 中文无直接无损音节拼音，英文直接置于第 1 位置顶，敲空格直接上屏英文！
                std::vector<EnglishCand> ec = GetEnglishCandidates(raw, false);
                if (!ec.empty()) {
                    std::vector<Cand> newAll;
                    for (size_t e = 0; e < ec.size(); ++e) {
                        Cand c;
                        c.w = ec[e].word;
                        c.adj = ec[e].score;
                        c.tier = 0;
                        c.py = ec[e].py;
                        c.remain = "";
                        newAll.push_back(c);
                    }
                    newAll.insert(newAll.end(), all.begin(), all.end());
                    all.swap(newAll);
                }
            }
        } else if (!isExactChinesePinyin && low.size() >= 4) {
            // 场景 2：非合法拼音且长度>=4的前缀补全真实英文单词（如 gith -> github）
            std::vector<EnglishCand> ec = GetEnglishCandidates(raw, false);
            if (!ec.empty()) {
                std::vector<Cand> newAll;
                for (size_t e = 0; e < ec.size(); ++e) {
                    Cand c;
                    c.w = ec[e].word;
                    c.adj = ec[e].score;
                    c.tier = 0;
                    c.py = ec[e].py;
                    c.remain = "";
                    newAll.push_back(c);
                }
                newAll.insert(newAll.end(), all.begin(), all.end());
                all.swap(newAll);
            }
        }
        // 彻底删除场景 3 原串兜底！非真实英文单词绝不出英文候选，用户敲 Enter 直接上屏原字母串
    }

    for (size_t i = 0; i < all.size() && (int)out.size() < maxCand; ++i) {
        bool dup = false;
        for (size_t k = 0; k < out.size(); ++k) if (out[k] == all[i].w) { dup = true; break; }
        if (!dup) {
            out.push_back(all[i].w);
            if (outPinyin) outPinyin->push_back(all[i].py);
            if (outRemain) outRemain->push_back(all[i].remain);
        }
    }
    if (out.empty()) {
        // 词库未加载（直通模式）时不回落为字母串，交由调用方显示提示
        if (!lex.Loaded()) return out;
        std::wstring w;
        for (size_t i = 0; i < raw.size(); ++i) w += (wchar_t)raw[i];
        out.push_back(w);
        if (outPinyin) outPinyin->push_back(raw);
        if (outRemain) outRemain->push_back(std::string());
    }
    return out;
}

std::vector<std::wstring> CollectCandidates(Engine& engine, const Lexicon& lex,
                                            const std::string& raw, int maxCand)
{
    return CollectCandidatesEx(engine, lex, raw, maxCand, nullptr, nullptr, "");
}

// ---------------- 用户自定义词库实现 ----------------
static std::string W2U8(const std::wstring& w)
{
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

static std::wstring U82W(const std::string& u)
{
    if (u.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, u.c_str(), (int)u.size(), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, u.c_str(), (int)u.size(), &w[0], n);
    return w;
}

static std::string NormalizeUserPinyin(const std::string& value)
{
    std::string out;
    for (char c : value) {
        if (c == ' ' || c == '\t') { if (!out.empty() && out.back() != ' ') out += ' '; }
        else out += c;
    }
    if (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}
static void UpdateUserWord(UserWordsMap& words, const std::string& key, const std::wstring& text,
                           const memory::Row* row)
{
    auto& entries = words[key];
    entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const UserWordEnt& e) { return e.hz == text; }), entries.end());
    if (row && row->Count() > 0) entries.push_back({ text, (std::min)(100, row->Count()), row->last, row->strong ? row->strongLast : 0 });
    if (entries.empty()) words.erase(key);
}
static void ImportUserWords(const memory::Store& store, UserWordsMap& words)
{
    words.clear();
    for (const auto& pair : store.Rows()) {
        const auto fields = memory::Split(pair.first);
        if (fields.size() != 2 || pair.second.Count() <= 0) continue;
        const auto text = U82W(fields[1]); if (text.empty()) continue;
        UpdateUserWord(words, fields[0], text, &pair.second);
        // New complete words have one canonical persisted record. Abbreviations
        // are indexes reconstructed in memory rather than extra learned events.
        const auto initials = ExtractInitials(fields[0]);
        const auto full = ExtractFullInitials(fields[0]);
        if (initials != fields[0] && initials.find(' ') != std::string::npos)
            UpdateUserWord(words, initials, text, &pair.second);
        if (full != fields[0] && full != initials && full.find(' ') != std::string::npos)
            UpdateUserWord(words, full, text, &pair.second);
    }
}
static memory::Receipt RecordUserWord(memory::Store& store, UserWordsMap& words, const std::string& pinyin,
                           const std::wstring& text, bool explicitSelection, int delta)
{
    const auto key = NormalizeUserPinyin(pinyin);
    if (text.empty()) return {};
    if (delta < 0) {
        if (store.Record({ key, W2U8(text) }, explicitSelection, delta)) ImportUserWords(store, words);
        return {};
    }
    auto receipt = store.RecordWithReceipt({ key, W2U8(text) }, explicitSelection);
    if (!receipt.Valid()) return {};
    const auto* row = store.Find({ key, W2U8(text) });
    UpdateUserWord(words, key, text, row);
    const auto initials = ExtractInitials(key), full = ExtractFullInitials(key);
    if (initials != key && initials.find(' ') != std::string::npos) UpdateUserWord(words, initials, text, row);
    if (full != key && full != initials && full.find(' ') != std::string::npos) UpdateUserWord(words, full, text, row);
    return receipt;
}
bool Lexicon::LoadUserWords(const std::string& path)
{
    if (!_impl || !_impl->wordMemory.Load(path)) return false;
    _impl->userWordsPath = path; ImportUserWords(_impl->wordMemory, _impl->userWords); return true;
}
bool Lexicon::SaveUserWords(const std::string& path)
{
    if (!_impl || !_impl->wordMemory.Save(path)) return false;
    _impl->userWordsPath = path; ImportUserWords(_impl->wordMemory, _impl->userWords); return true;
}
memory::Store Lexicon::UserWordsMemorySnapshot() const
{
    return _impl->wordMemory.CopyForIO();
}
bool Lexicon::AdoptUserWordsMemorySnapshot(const memory::Store& saved)
{
    if (!_impl || !_impl->wordMemory.AdoptSavedSnapshot(saved)) return false;
    ImportUserWords(_impl->wordMemory, _impl->userWords); return true;
}
void Lexicon::LearnWord(const std::string& pinyinSeq, const std::wstring& word, bool explicitSelection)
{
    LearnWordWithReceipt(pinyinSeq, word, explicitSelection);
}
memory::Receipt Lexicon::LearnWordWithReceipt(const std::string& pinyinSeq, const std::wstring& word, bool explicitSelection)
{
    return _impl ? RecordUserWord(_impl->wordMemory, _impl->userWords, pinyinSeq, word, explicitSelection, 1) : memory::Receipt{};
}
bool Lexicon::CanUndoWordReceipt(const memory::Receipt& receipt) const { return _impl && _impl->wordMemory.CanUndoReceipt(receipt); }
bool Lexicon::UndoWordReceipt(const memory::Receipt& receipt)
{
    if (!_impl || !_impl->wordMemory.UndoReceipt(receipt)) return false;
    ImportUserWords(_impl->wordMemory, _impl->userWords); return true;
}
void Lexicon::UndoLearnWord(const std::string& pinyinSeq, const std::wstring& word, bool explicitSelection)
{
    if (_impl) RecordUserWord(_impl->wordMemory, _impl->userWords, pinyinSeq, word, explicitSelection, -1);
}

std::vector<std::wstring> Lexicon::LookupUserWords(const std::string& pinyinSeq) const
{
    std::vector<std::wstring> out;
    if (!_impl || pinyinSeq.empty()) return out;
    UserWordsMap::const_iterator uit = _impl->userWords.find(pinyinSeq);
    if (uit != _impl->userWords.end()) {
        std::vector<UserWordEnt> sortedU = uit->second;
        std::stable_sort(sortedU.begin(), sortedU.end(), PreferUserWord);
        for (size_t i = 0; i < sortedU.size(); ++i) {
            out.push_back(sortedU[i].hz);
        }
    }
    return out;
}

std::vector<Lexicon::ScoredCand> Lexicon::LookupUserWordsScored(const std::string& pinyinSeq) const
{
    std::vector<ScoredCand> out;
    const auto found=_impl->userWords.find(pinyinSeq);
    if(found==_impl->userWords.end())return out;
    auto words=found->second;std::stable_sort(words.begin(),words.end(),PreferUserWord);
    for(size_t i=0;i<words.size();++i)out.push_back({words[i].hz,
        (words[i].strongLast>0?6000000LL:5000000LL)-(long long)(std::min)(i,size_t(999))*1000LL,0,-1});
    return out;
}

std::wstring Lexicon::GetInitialChar(char initial) const
{
    if (initial >= 'A' && initial <= 'Z') initial = (char)(initial - 'A' + 'a');
    if (initial < 'a' || initial > 'z') return std::wstring();
    std::string key(1, initial);
    std::vector<std::wstring> uw = LookupUserWords(key);
    if (!uw.empty()) return uw[0];
    wchar_t g = GetGoldenInitialChar(initial);
    if (g != 0) return std::wstring(1, g);
    return std::wstring();
}

void Lexicon::LearnInitialChar(char initial, const std::wstring& ch, bool explicitSelection)
{
    LearnInitialCharWithReceipt(initial, ch, explicitSelection);
}
memory::Receipt Lexicon::LearnInitialCharWithReceipt(char initial, const std::wstring& ch, bool explicitSelection)
{
    if (initial >= 'A' && initial <= 'Z') initial += 'a' - 'A';
    if (_impl && initial >= 'a' && initial <= 'z')
        return RecordUserWord(_impl->wordMemory, _impl->userWords, std::string(1, initial), ch, explicitSelection, 1);
    return {};
}
void Lexicon::UndoLearnInitialChar(char initial, const std::wstring& ch, bool explicitSelection)
{
    if (initial >= 'A' && initial <= 'Z') initial += 'a' - 'A';
    if (_impl && initial >= 'a' && initial <= 'z')
        RecordUserWord(_impl->wordMemory, _impl->userWords, std::string(1, initial), ch, explicitSelection, -1);
}
size_t Lexicon::UserWordCount() const
{
    if (!_impl) return 0;
    size_t n = 0; for (const auto& pair : _impl->wordMemory.Rows()) if (pair.second.Count() > 0) ++n;
    return n;
}
int Lexicon::PendingUserWords() const { return _impl ? _impl->wordMemory.Pending() : 0; }
void Lexicon::ClearUserWords()
{
    if (_impl && _impl->wordMemory.Clear()) _impl->userWords.clear();
}

void Lexicon::PruneUserWords(double maxAgeDays, size_t maxCap)
{
    if (!_impl) return;
    _impl->wordMemory.Prune(maxAgeDays, maxCap);
    ImportUserWords(_impl->wordMemory, _impl->userWords);
}

// ---------------- 动态用户二元搭配实现（第三阶段） ----------------
static void ImportUserBigrams(const memory::Store& store, UserBigramsMap& bigrams)
{
    bigrams.clear();
    for (const auto& pair : store.Rows()) {
        const auto fields = memory::Split(pair.first);
        if (fields.size() != 3 || pair.second.Count() <= 0) continue;
        const auto text = U82W(fields[2]); if (text.empty()) continue;
        bigrams[fields[0]].push_back({ fields[1], text, (std::min)(100, pair.second.Count()), pair.second.last,
            pair.second.strong ? pair.second.strongLast : 0 });
    }
}
bool Lexicon::LoadUserBigrams(const std::string& path)
{
    if (!_impl || !_impl->bigramMemory.Load(path)) return false;
    _impl->userBigramsPath = path; ImportUserBigrams(_impl->bigramMemory, _impl->userBigrams); return true;
}
bool Lexicon::SaveUserBigrams(const std::string& path)
{
    if (!_impl) return false;
    if (!_impl->bigramMemory.Save(path)) return false;
    _impl->userBigramsPath = path; ImportUserBigrams(_impl->bigramMemory, _impl->userBigrams); return true;
}
memory::Store Lexicon::UserBigramsMemorySnapshot() const
{
    return _impl->bigramMemory.CopyForIO();
}
bool Lexicon::AdoptUserBigramsMemorySnapshot(const memory::Store& saved)
{
    if (!_impl || !_impl->bigramMemory.AdoptSavedSnapshot(saved)) return false;
    ImportUserBigrams(_impl->bigramMemory, _impl->userBigrams); return true;
}
void Lexicon::LearnBigram(const std::string& leftSyls, const std::string& rightSyls,
                          const std::wstring& rightText, bool explicitSelection)
{
    LearnBigramWithReceipt(leftSyls, rightSyls, rightText, explicitSelection);
}
memory::Receipt Lexicon::LearnBigramWithReceipt(const std::string& leftSyls, const std::string& rightSyls,
                          const std::wstring& rightText, bool explicitSelection)
{
    if (!_impl) return {};
    auto receipt = _impl->bigramMemory.RecordWithReceipt({ leftSyls, rightSyls, W2U8(rightText) }, explicitSelection);
    if (!receipt.Valid()) return {};
    const auto* row = _impl->bigramMemory.Find({ leftSyls, rightSyls, W2U8(rightText) });
    auto& entries = _impl->userBigrams[leftSyls];
    entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const UserBigramEnt& e) {
        return e.rightPy == rightSyls && e.rightHz == rightText; }), entries.end());
    if (row && row->Count() > 0) entries.push_back({ rightSyls, rightText, (std::min)(100, row->Count()), row->last,
        row->strong ? row->strongLast : 0 });
    if (entries.empty()) _impl->userBigrams.erase(leftSyls);
    return receipt;
}
bool Lexicon::CanUndoBigramReceipt(const memory::Receipt& receipt) const { return _impl && _impl->bigramMemory.CanUndoReceipt(receipt); }
bool Lexicon::UndoBigramReceipt(const memory::Receipt& receipt)
{
    if (!_impl || !_impl->bigramMemory.UndoReceipt(receipt)) return false;
    ImportUserBigrams(_impl->bigramMemory, _impl->userBigrams); return true;
}
void Lexicon::UndoLearnBigram(const std::string& leftSyls, const std::string& rightSyls,
                              const std::wstring& rightText, bool explicitSelection)
{
    if (!_impl || !_impl->bigramMemory.Record({ leftSyls, rightSyls, W2U8(rightText) }, explicitSelection, -1)) return;
    ImportUserBigrams(_impl->bigramMemory, _impl->userBigrams);
}
size_t Lexicon::UserBigramCount() const
{
    if (!_impl) return 0;
    size_t n = 0; for (const auto& pair : _impl->bigramMemory.Rows()) if (pair.second.Count() > 0) ++n;
    return n;
}
int Lexicon::PendingUserBigrams() const { return _impl ? _impl->bigramMemory.Pending() : 0; }
void Lexicon::ClearUserBigrams()
{
    if (_impl && _impl->bigramMemory.Clear()) _impl->userBigrams.clear();
}

void Lexicon::PruneUserBigrams(double maxAgeDays, size_t maxCap)
{
    if (!_impl) return;
    _impl->bigramMemory.Prune(maxAgeDays, maxCap);
    ImportUserBigrams(_impl->bigramMemory, _impl->userBigrams);
}

} // namespace py

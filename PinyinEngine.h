// PinyinEngine.h - 拼音纠错引擎（§二十一 移植对照清单的 C++ 实现）
// 手写实现；常量与规则逐项照抄交接文档 §二十一，未复制任何 GPL 代码。
#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>

namespace py {

// 一个 N-best 拼音候选：pinyin 用空格分隔、v 表示 ü
struct NCand {
    std::string pinyin;
    int cost;
    int kind = 0;      // 0=普通解析；1=简拼/混拼（视为精确，不按模糊降级）
};

// DP 状态
struct State {
    int cost;
    int freq;
    std::vector<std::string> seq;
    int kind = 0;      // 1=简拼/混拼展开
};

// 模糊音配置（微软拼音标准：默认全关；仅用户在设置中显式勾选时启用）
struct FuzzyConfig {
    bool enabled    = false;  // 总开关 (默认关)
    bool nl         = false;  // n <-> l
    bool zh_z       = false;  // zh <-> z
    bool ch_c       = false;  // ch <-> c
    bool sh_s       = false;  // sh <-> s
    bool f_h        = false;  // f <-> h
    bool r_l        = false;  // r <-> l
    bool an_ang     = false;  // an <-> ang
    bool en_eng     = false;  // en <-> eng
    bool in_ing     = false;  // in <-> ing
    bool ian_iang   = false;  // ian <-> iang
    bool uan_uang   = false;  // uan <-> uang
};

class Engine {
public:
    Engine();

    // 设置模糊音配置
    void SetFuzzyConfig(const FuzzyConfig& cfg) { _fuzzy = cfg; }
    const FuzzyConfig& GetFuzzyConfig() const { return _fuzzy; }

    // 原始串 -> N-best（含原串兜底）
    std::vector<NCand> Correct(const std::string& raw, int nbest = 24);

    // 学习表：选中即加分（复刻 dict_user_fuzzy_choice 思想）
    // 加固（2026-09-25）：Learn 同时追加"本宿主增量日志"，Save 执行"读-合并-原子回写"
    void Learn(const std::string& rawInput, const std::string& chosenSeq);
    bool Save(const std::string& path);
    bool Load(const std::string& path);
    int PendingLearn() const { return _pending; }      // 自上次落盘以来的增量
    size_t EntryCount() const { return mem_.size(); }

    size_t SyllableCount() const { return syl_.size(); }

private:
    FuzzyConfig _fuzzy;
    std::unordered_set<std::string> syl_;
    std::unordered_map<std::string, int> freq_;
    // key -> (display -> (count, last_used))
    std::unordered_map<std::string, std::unordered_map<std::string, std::pair<int, double>>> mem_;
    std::string _journalPath;    // <学习表>.<pid>.journal
    int _pending = 0;            // 已写入 journal、尚未并入 TSV 的条数

    void AppendJournal(const std::string& key, const std::string& display);

    void BuildSyllables();
    std::vector<State> Hunpin(const std::string& key) const;   // 混拼（部分缩写）

    static std::string Norm(const std::string& s);
    static std::string JqxNorm(const std::string& s);
    static std::string ParseIni(const std::string& s);          // 返回声母（可能为空）
    static std::string RestOf(const std::string& s);            // 返回声母之后的韵母部分

    std::vector<std::string> FuzzyNeighbors(const std::string& s) const;
    std::vector<std::string> Edit1Neighbors(const std::string& s) const;
    static std::string HRestore(const std::string& s);
    std::vector<State> Variants(const std::string& t, bool allowEdit1 = false) const;    // 变体（用 State 只为复用容器）

    std::vector<State> Segment(const std::string& norm) const;
    std::vector<State> GreedySegment(const std::string& norm) const;
    std::vector<State> Jianpin(const std::string& norm) const;

    int Bonus(const std::string& key, const std::string& display) const;
};

} // namespace py

// PinyinEngine.h - 拼音纠错引擎（§二十一 移植对照清单的 C++ 实现）
// 手写实现；常量与规则逐项照抄交接文档 §二十一，未复制任何 GPL 代码。
#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include "LocalMemoryStore.h"

namespace py {

// 一个 N-best 拼音候选：pinyin 用空格分隔、v 表示 ü
struct NCand {
    std::string pinyin;
    int cost;
    int kind = 0;      // 0=普通解析；1=简拼/混拼（视为精确，不按模糊降级）
    bool faithful = false; // 无损全拼或有效简拼；不受用户学习分数影响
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
    // Record only queues memory; idle Save performs durable transactions.
    void Learn(const std::string& rawInput, const std::string& chosenSeq, bool explicitSelection = true);
    memory::Receipt LearnWithReceipt(const std::string& rawInput, const std::string& chosenSeq, bool explicitSelection = true);
    bool CanUndoReceipt(const memory::Receipt& receipt) const;
    bool UndoReceipt(const memory::Receipt& receipt);
    void UndoLearn(const std::string& rawInput, const std::string& chosenSeq, bool explicitSelection = true);
    bool ClearMemory();
    bool Save(const std::string& path);
    bool Export(const std::string& path) const;
    bool Load(const std::string& path);
    int PendingLearn() const { return _memory.Pending(); } // unacknowledged local events
    memory::Store MemorySnapshot() const { return _memory.CopyForIO(); }
    bool AdoptMemorySnapshot(const memory::Store& saved);
    size_t EntryCount() const { return mem_.size(); }

    size_t SyllableCount() const { return syl_.size(); }

private:
    FuzzyConfig _fuzzy;
    std::unordered_set<std::string> syl_;
    std::unordered_map<std::string, int> freq_;
    // key -> (display -> (count, last_used))
    std::unordered_map<std::string, std::unordered_map<std::string, std::pair<int, double>>> mem_;
    memory::Store _memory{2};
    void SyncMemory();
    void RecordMemory(const std::string& rawInput, const std::string& chosenSeq, bool explicitSelection, int delta);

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

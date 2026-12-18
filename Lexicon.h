// Lexicon.h - 拼音串 -> 汉字候选（词库外置：tip_lex.dat 与 DLL 同目录，mmap 惰性加载）
#pragma once

#include <string>
#include <vector>
#include "LocalMemoryStore.h"

namespace py {

class Engine;
struct FuzzyConfig;

class Lexicon {
public:
    Lexicon();
    ~Lexicon();
    Lexicon(const Lexicon&) = delete;
    Lexicon& operator=(const Lexicon&) = delete;

    // 加载二进制词库（mmap；热区常驻内存，长尾按需换页）。可重复调用（先释放旧映射）。
    // P0 加固后语义：magic+version+CRC32 + 全量结构校验 + 10k 抽样回查，任一失败即返回 false 并拒绝加载；
    // 失败时 Loaded()==false（引擎进入直通模式：不出候选），FailReason() 给出原因。
    bool Load(const std::string& path);
    bool Loaded() const;
    std::string FailReason() const;   // 失败原因（直通模式提示用）
    double LoadMs() const;            // 本次 Load 耗时（毫秒）
    size_t FileBytes() const;         // 数据文件字节数
    size_t HotGroups() const;         // 常驻热区组数
    std::string Path() const;
    // 校验明细（可证数字：供日志/自检报告）
    uint32_t BinVersion() const;
    uint32_t CrcStored() const;
    uint32_t CrcCalc() const;
    bool CrcOk() const;
    bool StructOk() const;
    size_t StructChecked() const;     // 全量结构校验走过的记录数
    bool RefOk() const;
    int RefChecked() const;           // 抽样回查条数
    int RefPass() const;              // 抽样回查通过条数

    // pinyinSeq: 音节以单空格分隔、v 表示 ü，例如 "ni hao"
    // 返回候选汉字（按词频），可能为空
    std::vector<std::wstring> Lookup(const std::string& pinyinSeq) const;

    // 单音节常用字（按字频）
    std::vector<std::wstring> SingleChars(const std::string& syllable) const;

    // 组合候选：整串词优先，退化为逐音节拼接（多组合，支持翻页）
    std::vector<std::wstring> CandidatesFor(const std::string& pinyinSeq) const;

    // 同上，但每个候选带分数与层级（tier 0=整串词 1=分词组合 2=单字/拼接）；供跨解析排序用
    // sylUsed：该候选消费的音节数（-1=整串；>0=前缀候选，只上屏前 sylUsed 个音节，剩余继续打）
    struct ScoredCand { std::wstring w; long long score; int tier; int sylUsed; };
    std::vector<ScoredCand> CandidatesForScored(const std::string& pinyinSeq, bool runSentenceDp = true) const;
    struct AbbreviatedCand {std::wstring word;std::string pinyin;long long score;bool dictionaryWord=false;};
    std::vector<AbbreviatedCand> LookupAbbreviation(const std::string& raw,int limit=24) const;

    // Pure-data copies for a background durable flush; call clone/adopt on the
    // owning TIP thread, never share mutable Lexicon/Engine objects with workers.
    memory::Store UserWordsMemorySnapshot() const;
    memory::Store UserBigramsMemorySnapshot() const;
    bool AdoptUserWordsMemorySnapshot(const memory::Store& saved);
    bool AdoptUserBigramsMemorySnapshot(const memory::Store& saved);

    size_t WordCount() const;
    size_t CharCount() const;

    // 联想（2026-09-25 ③）：按二元表给出"上文音节序列 -> 后续词"（自有语料统计，n≥2 才保留）。
    // 上文字典序 = 已上屏文本的音节序列（如 "wo men"）；返回最多 maxOut 个后续词（按二元次数降序）
    std::vector<std::wstring> NextWords(const std::vector<std::string>& prevSyls, int maxOut) const;
    std::vector<std::wstring> NextWords(const std::string& prevContext, int maxOut = 5) const;

    // 二元转移得分：leftSyls 与 rightSyls 的关联度（0=无二元记录）
    int BigramScore(const std::string& leftSyls, const std::string& rightSyls) const;

    // 用户自定义与自造词库（tip_user_words.tsv）
    bool LoadUserWords(const std::string& path);
    bool SaveUserWords(const std::string& path);
    void LearnWord(const std::string& pinyinSeq, const std::wstring& word, bool explicitSelection = true);
    memory::Receipt LearnWordWithReceipt(const std::string& pinyinSeq, const std::wstring& word, bool explicitSelection = true);
    bool CanUndoWordReceipt(const memory::Receipt& receipt) const;
    bool UndoWordReceipt(const memory::Receipt& receipt);
    void UndoLearnWord(const std::string& pinyinSeq, const std::wstring& word, bool explicitSelection = true);
    size_t UserWordCount() const;
    int PendingUserWords() const;
    void ClearUserWords();
    void PruneUserWords(double maxAgeDays = 60.0, size_t maxCap = 5000);

    // 单声母偏好自学习与黄金首选（例如 'l' -> "了", 'd' -> "的"）
    void LearnInitialChar(char initial, const std::wstring& ch, bool explicitSelection = true);
    memory::Receipt LearnInitialCharWithReceipt(char initial, const std::wstring& ch, bool explicitSelection = true);
    void UndoLearnInitialChar(char initial, const std::wstring& ch, bool explicitSelection = true);
    std::wstring GetInitialChar(char initial) const;

    // 查询指定拼音/简拼的用户词（按频次降序）
    std::vector<std::wstring> LookupUserWords(const std::string& pinyinSeq) const;
    std::vector<ScoredCand> LookupUserWordsScored(const std::string& pinyinSeq) const;

    // 动态用户二元搭配自学习（第三阶段：打字习惯即时蒸馏与联想预测）
    bool LoadUserBigrams(const std::string& path);
    bool SaveUserBigrams(const std::string& path);
    void LearnBigram(const std::string& leftSyls, const std::string& rightSyls, const std::wstring& rightText, bool explicitSelection = true);
    memory::Receipt LearnBigramWithReceipt(const std::string& leftSyls, const std::string& rightSyls, const std::wstring& rightText, bool explicitSelection = true);
    bool CanUndoBigramReceipt(const memory::Receipt& receipt) const;
    bool UndoBigramReceipt(const memory::Receipt& receipt);
    void UndoLearnBigram(const std::string& leftSyls, const std::string& rightSyls, const std::wstring& rightText, bool explicitSelection = true);
    size_t UserBigramCount() const;
    int PendingUserBigrams() const;
    void ClearUserBigrams();
    void PruneUserBigrams(double maxAgeDays = 60.0, size_t maxCap = 2000);

    void SetFuzzyConfig(const FuzzyConfig& cfg);

private:
    struct Impl;
    Impl* _impl;
};

// 候选收集（TIP 与自检共用同一段逻辑，保证自检覆盖真实路径）
//   engine 的 N-best 拼音 -> 每串取汉字候选 -> 去重 -> 截断 maxCand
//   若一个汉字都没有，则回落为"原始字母串"单候选
std::vector<std::wstring> CollectCandidates(Engine& engine, const Lexicon& lex,
                                            const std::string& raw, int maxCand);

// 同上，并输出每个候选对应的拼音串（学习表按所选候选的拼音记账用）
// outRemain：前缀候选"剩余拼音"（如选"他"后剩 "ming tian"）；整串候选为空串。
//            非空前缀候选的上屏语义＝只上屏该汉字、组合串替换为 outRemain 继续打（分步选择）。
// prevContext：上一已上屏词的拼音音节串（如 "wo men"），用于二元转移强化上下文首选
std::vector<std::wstring> CollectCandidatesEx(Engine& engine, const Lexicon& lex,
                                              const std::string& raw, int maxCand,
                                              std::vector<std::string>* outPinyin = nullptr,
                                              std::vector<std::string>* outRemain = nullptr,
                                              const std::string& prevContext = "");

} // namespace py

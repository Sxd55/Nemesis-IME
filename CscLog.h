// CscLog.h - legacy CSC compatibility + local learning decision helpers.
// Raw committed-text transport is retired: Commit/CommitSeq never write files,
// and return no sequence token. Personal learning does not depend on this channel.
// Existing read-only legacy receipt helpers remain source-compatible.
//
// Retired helper protocol (not populated by this input method):
//   tip_csc_beat.txt   心跳：助手每次轮询刷新 mtime（AssistantAlive 判活用）
//   tip_csc_res.txt    回执：每行 "pid-seq\tticks\tOK|NG"（WaitVerdict 认领）
//   tip_csc_block.tsv  黑名单：曾被判为错串的**上屏文本**（IsBlockedText 查询）
#pragma once

#include <string>

namespace csc {

// Compatibility no-op. Clears seqOut/ticksOut and returns false; never writes text.
bool CommitSeq(const std::wstring& dllDir, const std::wstring& text,
               std::string* seqOut, std::string* ticksOut);

// Compatibility no-op, equivalent to CommitSeq without output arguments.
void Commit(const std::wstring& dllDir, const std::wstring& text);

// 助手是否活着：tip_csc_beat.txt 的 mtime 在 maxAgeMs 内
bool AssistantAlive(const std::wstring& dllDir, int maxAgeMs);

// 等本条回执：1=通过(OK)；-1=判定为错串(NG)；0=超时/不可判定（调用方 fail-open）
int WaitVerdict(const std::wstring& dllDir, const std::string& seq,
                const std::string& ticks, int timeoutMs);

// 上屏文本是否在黑名单（曾被 CSC 判错）——助手不在时的兜底防线
bool IsBlockedText(const std::wstring& dllDir, const std::wstring& text);

// 学习策略（2026-09-25 拍板 A）：只学"显式选择"（数字键/点击）的候选；
// 空格上屏默认首选不学（它只会加固已经胜出的那条，含降级解析，收益≈0 风险>0）；
// 显式选择再过 CSC 自检：判为错串（verdict<0）则不入库。verdict: 1=通过 0=不可判定(放行) -1=错串
struct LearnDecision {
    bool learn;
    const char* reason;      // 不学的原因（写日志用），学习时为空串
};

LearnDecision DecideLearn(bool explicitSelection, int verdict);

} // namespace csc

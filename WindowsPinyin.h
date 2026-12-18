#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <memory>
#include <string>
#include <vector>

namespace winpinyin {
// This adapter does not decode, score or compose Chinese words. Candidate text
// come exclusively from the inspected desktop Windows conversion sources, with
// the public TextConversionGenerator as fallback on unsupported builds/failure.
// Complete conversions precede prefixes; Windows order stays stable per group.
struct Candidate {
    // LocalHybrid：Windows 转换不可用（隔离桌面/CoreUI 失败/冷却中）时由本地离线引擎补位，
    // 或在 Windows 成功时补充其缺失的整串候选（永远排在 Windows 完整候选之后）。
    // MixedInput：组合内含大写英文片段（如 dakaiVSCode）时拼出的中英混排候选。
    enum class Source { WindowsConversion, WindowsSpelling, Personal, LocalHybrid, MixedInput } source = Source::WindowsConversion;
    std::wstring text;
    std::string pinyin, remaining;
    size_t consumed = 0;
    unsigned systemIndex = 0;
};
struct Result {
    HRESULT status = E_PENDING;
    std::vector<Candidate> candidates;
    unsigned systemCount = 0, unalignedCount = 0;
    double providerMs = 0;
    bool cacheHit = false;
    bool desktopUsed = false;
    bool hybridFallback = false; // true：本次 Windows 转换失败或处于冷却，候选来自本地引擎
    HRESULT windowsStatus = S_OK; // Windows 转换本身的状态（供诊断，不影响 status）
};
// Public WinRT returns text only. This separately verifies the selected text's
// pronunciation against raw ASCII so a prefix can never consume the whole input.
// The MIT reading table has no frequencies, words or candidate ranking rules.
bool Align(const std::string& raw, const std::wstring& text, Candidate& out);
class Converter {
public:
    explicit Converter(LONG* moduleReferences = nullptr);
    ~Converter();
    Converter(const Converter&) = delete;
    Converter& operator=(const Converter&) = delete;
    // A persistent MTA owns all WinRT objects. The TSF STA never calls .get().
    // The wait is bounded. A timed-out result is not applied to a later input.
    Result Query(const std::string& raw, unsigned limit = 105, unsigned timeoutMs = 300);
    // Successful base conversions only, for at most two seconds. Personal
    // preferences are applied separately on every display, never cached here.
    void ClearCache();
private:
    struct State;
    std::unique_ptr<State> state_;
};
}

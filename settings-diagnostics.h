#pragma once
#include "diagnostic-privacy.h"
#include <string>

namespace imesettings {
constexpr UINT_PTR kDiagnosticRepaintTimer = 0x4D44;
inline std::wstring DiagnosticLabel() {
    const auto state = imeprivacy::GetDiagnosticsStatus();
    if (!state.active) return L"默认关闭，仅记录事件、耗时和错误码";
    return L"剩余 " + std::to_wstring(state.remainingSeconds) + L" 秒，到期自动停止";
}
inline void ToggleDiagnostics(HWND owner) {
    const auto state = imeprivacy::GetDiagnosticsStatus();
    const HRESULT result = state.active ? imeprivacy::StopDiagnostics() :
        imeprivacy::StartDiagnostics(300);
    if (FAILED(result)) {
        MessageBoxW(owner, L"限时诊断未能启动或停止，请稍后重试。", L"限时诊断", MB_OK | MB_ICONERROR);
        return;
    }
    if (state.active) KillTimer(owner, kDiagnosticRepaintTimer);
    else SetTimer(owner, kDiagnosticRepaintTimer, 1000, nullptr);
    InvalidateRect(owner, nullptr, FALSE);
}
inline bool DiagnosticTimer(HWND owner, WPARAM timer) {
    if (timer != kDiagnosticRepaintTimer) return false;
    if (!imeprivacy::GetDiagnosticsStatus().active) KillTimer(owner, kDiagnosticRepaintTimer);
    InvalidateRect(owner, nullptr, FALSE);
    return true;
}
}

#include <windows.h>
#include <gdiplus.h>
#include <iostream>
#include <vector>
#include <string>
#include "CandidateWindow.h"

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

int main() {
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, NULL);

    py::SetUIStyle(py::UIStyle::BorderBeam);
    py::SetThemeMode(py::ThemeMode::Light);
    py::SetFontSize(25);

    py::CandSpec spec;
    spec.compose = "wo'qv'ni'da'ye";
    spec.items = { L"我去你大爷", L"我去你大爷", L"我趣", L"我去你", L"我去", L"我", L"据" };
    spec.cur = 0;
    spec.page = 1;
    spec.pages = 2;

    HDC screenDC = GetDC(NULL);
    RECT caret = { 200, 200, 200, 230 };
    RECT work = { 0, 0, 2560, 1440 };

    std::cout << "=== WindowFromDC(screenDC) Test ===" << std::endl;
    HWND hTarget = WindowFromDC(screenDC);
    std::cout << "hTarget: " << hTarget << " | Desktop: " << GetDesktopWindow() << std::endl;

    // 检查实际 GetDpiForWindow
    HMODULE hUser = GetModuleHandleW(L"user32.dll");
    typedef UINT (WINAPI *GetDpiForWindowFunc)(HWND);
    auto pGetDpi = (GetDpiForWindowFunc)GetProcAddress(hUser, "GetDpiForWindow");
    if (pGetDpi) {
        std::cout << "GetDpiForWindow(Desktop): " << pGetDpi(GetDesktopWindow()) << std::endl;
        POINT pt = { 200, 200 };
        HMONITOR hMon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
        std::cout << "Monitor from (200,200): " << hMon << std::endl;
    }

    py::CandLayout layout = py::CandLayoutFor(screenDC, spec, caret, work);
    ReleaseDC(NULL, screenDC);

    std::cout << "\n=== Layout Result (CandLayoutFor) ===" << std::endl;
    std::cout << "Window: w=" << layout.w << ", h=" << layout.h << std::endl;
    std::cout << "compX=" << layout.compX << ", compW=" << layout.compW << std::endl;
    for (size_t i = 0; i < layout.itemX.size(); ++i) {
        std::cout << "  Item " << i << ": x=" << layout.itemX[i] 
                  << ", w=" << layout.itemW[i] 
                  << ", right=" << (layout.itemX[i] + layout.itemW[i])
                  << " | text: " << (i < spec.items.size() ? spec.items[i].size() : 0) << " chars" << std::endl;
        if (i + 1 < layout.itemX.size()) {
            std::cout << "    gap to next: " << (layout.itemX[i+1] - (layout.itemX[i] + layout.itemW[i])) << " px" << std::endl;
        }
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    return 0;
}

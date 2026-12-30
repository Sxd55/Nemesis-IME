// CandidateWindow.cpp - 候选窗：多风格主题 + 全动效（物理弹簧滑动/平滑淡入/弹性宽度/翻页微滑）+ GDI+ 亚像素抗锯齿 + 内存双缓冲
#include "CandidateWindow.h"

#include <climits>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <shellapi.h>
#include <shlobj.h>
#include <gdiplus.h>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "gdiplus.lib")

namespace py {

// 保证 GDI+ 全局初始化一次
static void EnsureGdiplus() {
    static bool s_inited = false;
    if (!s_inited) {
        Gdiplus::GdiplusStartupInput input;
        ULONG_PTR token;
        Gdiplus::GdiplusStartup(&token, &input, nullptr);
        s_inited = true;
    }
}

// 确保当前线程启用最高优先级的 Per-Monitor V2 DPI 感知，彻底杜绝 DWM 位图重采样模糊！
static void EnablePerMonitorDpiAware() {
    HMODULE hUser = GetModuleHandleW(L"user32.dll");
    if (hUser) {
        typedef BOOL (WINAPI *SetThreadDpiAwarenessContextFunc)(DPI_AWARENESS_CONTEXT);
        auto pSetContext = (SetThreadDpiAwarenessContextFunc)GetProcAddress(hUser, "SetThreadDpiAwarenessContext");
        if (pSetContext) {
            pSetContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        }
    }
}

static float GetCurrentDpiScaleFor(HWND hwnd = nullptr, int screenX = INT_MIN, int screenY = INT_MIN) {
    EnablePerMonitorDpiAware();
    HMODULE hUser = GetModuleHandleW(L"user32.dll");

    // 严禁对桌面窗口调用 GetDpiForWindow，桌面窗口在任何高分屏上永远返回 96 DPI (1.0f)！
    if (hwnd && IsWindow(hwnd) && hwnd != GetDesktopWindow()) {
        if (hUser) {
            typedef UINT (WINAPI *GetDpiForWindowFunc)(HWND);
            auto pGetDpi = (GetDpiForWindowFunc)GetProcAddress(hUser, "GetDpiForWindow");
            if (pGetDpi) {
                UINT dpi = pGetDpi(hwnd);
                if (dpi > 0) return (float)dpi / 96.0f;
            }
        }
    }
    // 从屏幕坐标精准获取当前显示器的真实物理 DPI（支持多屏负坐标显示器）
    POINT pt;
    if (screenX != INT_MIN && screenY != INT_MIN) {
        pt.x = screenX;
        pt.y = screenY;
    } else {
        GetCursorPos(&pt);
    }
    HMONITOR hMon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    if (hMon) {
        HMODULE hShcore = GetModuleHandleW(L"shcore.dll");
        if (!hShcore) hShcore = LoadLibraryW(L"shcore.dll");
        if (hShcore) {
            typedef HRESULT (WINAPI *GetDpiForMonitorFunc)(HMONITOR, int, UINT*, UINT*);
            auto pGetDpiForMon = (GetDpiForMonitorFunc)GetProcAddress(hShcore, "GetDpiForMonitor");
            if (pGetDpiForMon) {
                UINT dpiX = 96, dpiY = 96;
                if (SUCCEEDED(pGetDpiForMon(hMon, 0 /*MDT_EFFECTIVE_DPI*/, &dpiX, &dpiY)) && dpiX > 0) {
                    return (float)dpiX / 96.0f;
                }
            }
        }
    }
    if (hUser) {
        typedef UINT (WINAPI *GetDpiForSystemFunc)(void);
        auto pGetSysDpi = (GetDpiForSystemFunc)GetProcAddress(hUser, "GetDpiForSystem");
        if (pGetSysDpi) {
            UINT dpi = pGetSysDpi();
            if (dpi > 0) return (float)dpi / 96.0f;
        }
    }
    return 1.0f;
}

static inline float GetCurrentDpiScale(HWND hwnd = nullptr) {
    return GetCurrentDpiScaleFor(hwnd);
}

static void GdiplusDrawRoundRect(Gdiplus::Graphics& g, float x, float y, float w, float h, float r,
                                 Gdiplus::Color fillColor, Gdiplus::Color borderColor, float borderWidth = 1.0f)
{
    if (w <= 0.0f || h <= 0.0f) return;
    if (r > w * 0.5f) r = w * 0.5f;
    if (r > h * 0.5f) r = h * 0.5f;

    Gdiplus::GraphicsPath path;
    if (r <= 0.8f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
    } else {
        float d = r * 2.0f;
        path.AddArc(x, y, d, d, 180, 90);
        path.AddArc(x + w - d, y, d, d, 270, 90);
        path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
        path.AddArc(x, y + h - d, d, d, 90, 90);
        path.CloseFigure();
    }

    if (fillColor.GetAlpha() > 0) {
        Gdiplus::SolidBrush br(fillColor);
        g.FillPath(&br, &path);
    }
    if (borderColor.GetAlpha() > 0 && borderWidth > 0.0f) {
        Gdiplus::Pen pen(borderColor, borderWidth);
        g.DrawPath(&pen, &path);
    }
}

// 现代双色微光线性渐变圆角矩形
static void GdiplusDrawRoundRectGrad(Gdiplus::Graphics& g, float x, float y, float w, float h, float r,
                                     Gdiplus::Color colorTop, Gdiplus::Color colorBot,
                                     Gdiplus::Color borderColor, float borderWidth = 1.0f)
{
    if (w <= 0.0f || h <= 0.0f) return;
    if (r > w * 0.5f) r = w * 0.5f;
    if (r > h * 0.5f) r = h * 0.5f;

    Gdiplus::GraphicsPath path;
    if (r <= 0.8f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
    } else {
        float d = r * 2.0f;
        path.AddArc(x, y, d, d, 180, 90);
        path.AddArc(x + w - d, y, d, d, 270, 90);
        path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
        path.AddArc(x, y + h - d, d, d, 90, 90);
        path.CloseFigure();
    }

    if (colorTop.GetAlpha() > 0 || colorBot.GetAlpha() > 0) {
        if (h > 1.0f) {
            Gdiplus::LinearGradientBrush br(Gdiplus::RectF(x, y, w, h), colorTop, colorBot, Gdiplus::LinearGradientModeVertical);
            g.FillPath(&br, &path);
        } else {
            Gdiplus::SolidBrush br(colorTop);
            g.FillPath(&br, &path);
        }
    }
    if (borderColor.GetAlpha() > 0 && borderWidth > 0.0f) {
        Gdiplus::Pen pen(borderColor, borderWidth);
        g.DrawPath(&pen, &path);
    }
}

static inline Gdiplus::Color ToGdiplusColor(COLORREF c, BYTE a = 255) {
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

static inline bool IsEnglishWord(const std::wstring& s) {
    if (s.empty()) return false;
    for (wchar_t c : s) {
        if (!((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || c == L'-' || c == L'_')) return false;
    }
    return true;
}

static inline std::wstring U8W(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static const wchar_t* kWndClass = L"MMfreeCandidateWindow";
static LONG s_candidateInstances=0;
static const int kPaddingX = 8;       // 横向内边距 (对齐微软拼音与展厅紧凑标准，绝不笨重)
static const int kPaddingY = 4;       // 纵向内边距 (紧凑 4px)
static const int kItemGap = 6;        // 候选项间距 (精致 6px)
static const int kArrowPillW = 22;    // 翻页微胶囊药丸宽度
static const int kArrowPillH = 15;    // 翻页微胶囊药丸高度
static inline int GetFontH() { return (g_fontSize >= 12 && g_fontSize <= 36) ? g_fontSize : 14; }
static inline int GetCompFontH() { return GetFontH() > 2 ? GetFontH() - 2 : 12; }
static inline int GetHintFontH() { return GetFontH() > 3 ? GetFontH() - 3 : 11; }
static const int kRowGap = 3;         // 行间距
static const int kAnchorGap = 2;      // 与插入符的间距
static const int kArrowGap = 5;       // 两枚翻页箭头之间的间距

const wchar_t* const kPageArrowLeft = L"\u25C0";    // ◀ 上翻
const wchar_t* const kPageArrowRight = L"\u25B6";   // ▶ 下翻

static const UINT_PTR IDT_ANIM = 101;
static const UINT kAnimIntervalMs = 8; // ~125 FPS 满血物理弹簧高刷渲染

// 主题视觉描述表（极易扩展，新增风格只需扩充表项）
struct StyleTheme {
    COLORREF bg;
    COLORREF border;
    int borderWidth;
    int cornerRadius;
    COLORREF capsuleBg;
    COLORREF capsuleBgTop;
    COLORREF capsuleBgBottom;
    COLORREF capsuleBorder;
    bool hasCapsuleBorder;
    COLORREF accentBar;
    bool hasAccentBar;
    COLORREF keycapBg;
    COLORREF keycapBorder;
    COLORREF keycapText;
    COLORREF keycapCurBg;
    COLORREF keycapCurText;
    COLORREF compBg;
    COLORREF compBorder;
    COLORREF compText;
    COLORREF enBadgeBg;
    COLORREF enBadgeBorder;
    COLORREF enBadgeText;
    COLORREF idxColor;
    COLORREF textColor;
    COLORREF selTextColor;
    COLORREF arrowActive;
    COLORREF arrowInactive;
    COLORREF arrowPillBg;
    COLORREF arrowPillBorder;
    bool isMonospace;
};

static StyleTheme GetStyleTheme(UIStyle style, bool dark)
{
    StyleTheme t;
    ZeroMemory(&t, sizeof(t));
    t.borderWidth = 1;
    t.cornerRadius = 10;
    t.isMonospace = false;

    switch (style) {
    case UIStyle::BorderBeam:
        // 0. BorderBeam 极光巡航 (Magic UI / Michelle Barker Houdini 渐变流光)
        t.bg = dark ? RGB(13, 16, 23) : RGB(252, 253, 255);
        t.border = dark ? RGB(28, 36, 52) : RGB(220, 228, 240);
        t.borderWidth = 1;
        t.cornerRadius = 10;
        t.capsuleBg = dark ? RGB(26, 56, 120) : RGB(218, 238, 255);
        t.capsuleBgTop = dark ? RGB(32, 72, 145) : RGB(224, 240, 255);
        t.capsuleBgBottom = dark ? RGB(20, 48, 105) : RGB(206, 232, 255);
        t.capsuleBorder = dark ? RGB(56, 189, 248) : RGB(37, 99, 235);
        t.hasCapsuleBorder = true;
        t.accentBar = dark ? RGB(56, 189, 248) : RGB(37, 99, 235);
        t.hasAccentBar = true;
        t.keycapBg = dark ? RGB(18, 24, 36) : RGB(238, 242, 248);
        t.keycapBorder = dark ? RGB(36, 48, 70) : RGB(210, 220, 235);
        t.keycapText = dark ? RGB(120, 145, 180) : RGB(100, 115, 140);
        t.keycapCurBg = dark ? RGB(56, 189, 248) : RGB(37, 99, 235);
        t.keycapCurText = dark ? RGB(10, 13, 20) : RGB(255, 255, 255);
        t.compBg = dark ? RGB(14, 20, 32) : RGB(232, 240, 252);
        t.compBorder = dark ? RGB(32, 45, 68) : RGB(200, 215, 235);
        t.compText = dark ? RGB(56, 189, 248) : RGB(2, 132, 199);
        t.enBadgeBg = dark ? RGB(18, 38, 62) : RGB(220, 235, 252);
        t.enBadgeBorder = dark ? RGB(36, 68, 105) : RGB(190, 215, 245);
        t.enBadgeText = dark ? RGB(56, 189, 248) : RGB(2, 132, 199);
        t.idxColor = dark ? RGB(90, 115, 145) : RGB(37, 99, 235);
        t.textColor = dark ? RGB(215, 228, 245) : RGB(30, 41, 59);
        t.selTextColor = dark ? RGB(255, 255, 255) : RGB(15, 55, 135); // 浅色下使用深海湛蓝高对比，杜绝白底白字！
        t.arrowActive = dark ? RGB(56, 189, 248) : RGB(2, 132, 199);
        t.arrowInactive = dark ? RGB(45, 58, 80) : RGB(195, 205, 220);
        t.arrowPillBg = dark ? RGB(18, 24, 36) : RGB(238, 242, 248);
        t.arrowPillBorder = dark ? RGB(36, 48, 70) : RGB(210, 220, 235);
        break;

    case UIStyle::Raycast:
        // 1. Raycast 极简磁吸 (Raycast 官网 Command Bar + Temani Afif 物理微阻尼)
        t.bg = dark ? RGB(17, 20, 28) : RGB(250, 250, 252);
        t.border = dark ? RGB(40, 44, 56) : RGB(222, 225, 232);
        t.borderWidth = 1;
        t.cornerRadius = 8;
        t.capsuleBg = dark ? RGB(40, 45, 58) : RGB(232, 235, 242);
        t.capsuleBgTop = dark ? RGB(45, 50, 65) : RGB(235, 238, 245);
        t.capsuleBgBottom = dark ? RGB(35, 40, 52) : RGB(225, 228, 236);
        t.capsuleBorder = dark ? RGB(70, 78, 96) : RGB(195, 200, 212);
        t.hasCapsuleBorder = true;
        t.accentBar = dark ? RGB(255, 99, 71) : RGB(225, 29, 72);
        t.hasAccentBar = true;
        t.keycapBg = dark ? RGB(24, 28, 38) : RGB(242, 244, 248);
        t.keycapBorder = dark ? RGB(48, 54, 68) : RGB(218, 222, 230);
        t.keycapText = dark ? RGB(140, 150, 168) : RGB(100, 110, 125);
        t.keycapCurBg = dark ? RGB(255, 99, 71) : RGB(225, 29, 72);
        t.keycapCurText = RGB(255, 255, 255);
        t.compBg = dark ? RGB(22, 26, 36) : RGB(238, 240, 245);
        t.compBorder = dark ? RGB(44, 50, 64) : RGB(210, 215, 225);
        t.compText = dark ? RGB(255, 99, 71) : RGB(225, 29, 72);
        t.enBadgeBg = dark ? RGB(35, 25, 25) : RGB(254, 240, 235);
        t.enBadgeBorder = dark ? RGB(70, 40, 35) : RGB(250, 200, 190);
        t.enBadgeText = dark ? RGB(255, 99, 71) : RGB(225, 29, 72);
        t.idxColor = dark ? RGB(110, 118, 132) : RGB(110, 115, 128);
        t.textColor = dark ? RGB(240, 242, 246) : RGB(35, 38, 48);
        t.selTextColor = dark ? RGB(255, 255, 255) : RGB(15, 17, 24); // 浅色下使用纯黑墨色，极度清晰！
        t.arrowActive = dark ? RGB(255, 99, 71) : RGB(225, 29, 72);
        t.arrowInactive = dark ? RGB(55, 60, 75) : RGB(180, 185, 195);
        t.arrowPillBg = dark ? RGB(24, 28, 38) : RGB(242, 244, 248);
        t.arrowPillBorder = dark ? RGB(48, 54, 68) : RGB(218, 222, 230);
        break;

    case UIStyle::Linear:
        // 2. Linear 靛紫星芒 (Linear 官网暗黑系统 + NineCodes 霓虹微掠)
        t.bg = dark ? RGB(8, 9, 10) : RGB(252, 252, 254);
        t.border = dark ? RGB(28, 30, 36) : RGB(226, 230, 240);
        t.borderWidth = 1;
        t.cornerRadius = 8;
        t.capsuleBg = dark ? RGB(94, 106, 210) : RGB(236, 238, 254);
        t.capsuleBgTop = dark ? RGB(105, 117, 225) : RGB(240, 242, 255);
        t.capsuleBgBottom = dark ? RGB(80, 92, 190) : RGB(228, 232, 252);
        t.capsuleBorder = dark ? RGB(138, 149, 245) : RGB(94, 106, 210);
        t.hasCapsuleBorder = true;
        t.accentBar = dark ? RGB(94, 106, 210) : RGB(94, 106, 210);
        t.hasAccentBar = true;
        t.keycapBg = dark ? RGB(16, 17, 20) : RGB(236, 238, 242);
        t.keycapBorder = dark ? RGB(32, 34, 42) : RGB(210, 214, 222);
        t.keycapText = dark ? RGB(120, 125, 140) : RGB(95, 100, 115);
        t.keycapCurBg = RGB(94, 106, 210);
        t.keycapCurText = RGB(255, 255, 255);
        t.compBg = dark ? RGB(14, 15, 18) : RGB(235, 237, 242);
        t.compBorder = dark ? RGB(30, 32, 40) : RGB(205, 210, 220);
        t.compText = dark ? RGB(138, 149, 245) : RGB(94, 106, 210);
        t.enBadgeBg = dark ? RGB(20, 22, 36) : RGB(230, 232, 250);
        t.enBadgeBorder = dark ? RGB(45, 50, 85) : RGB(190, 195, 235);
        t.enBadgeText = dark ? RGB(138, 149, 245) : RGB(94, 106, 210);
        t.idxColor = dark ? RGB(90, 95, 110) : RGB(94, 106, 210);
        t.textColor = dark ? RGB(225, 230, 240) : RGB(30, 35, 50);
        t.selTextColor = dark ? RGB(255, 255, 255) : RGB(67, 56, 202); // 浅色下使用高能电光靛紫，高贵且高对比！
        t.arrowActive = dark ? RGB(138, 149, 245) : RGB(94, 106, 210);
        t.arrowInactive = dark ? RGB(40, 42, 52) : RGB(180, 185, 205);
        t.arrowPillBg = dark ? RGB(16, 17, 20) : RGB(236, 238, 242);
        t.arrowPillBorder = dark ? RGB(32, 34, 42) : RGB(210, 214, 222);
        break;

    case UIStyle::Spotlight:
        // 3. Spotlight 轨迹激光与聚光灯 (Aceternity UI Moving Border + Card Spotlight)
        t.bg = dark ? RGB(14, 16, 22) : RGB(248, 250, 254);
        t.border = dark ? RGB(28, 34, 48) : RGB(215, 225, 240);
        t.borderWidth = 1;
        t.cornerRadius = 10;
        t.isMonospace = true;
        t.capsuleBg = dark ? RGB(20, 28, 42) : RGB(220, 242, 252);
        t.capsuleBgTop = dark ? RGB(24, 38, 58) : RGB(228, 245, 255);
        t.capsuleBgBottom = dark ? RGB(16, 26, 42) : RGB(210, 238, 250);
        t.capsuleBorder = dark ? RGB(0, 242, 254) : RGB(2, 132, 199);
        t.hasCapsuleBorder = true;
        t.accentBar = dark ? RGB(0, 242, 254) : RGB(2, 132, 199);
        t.hasAccentBar = true;
        t.keycapBg = dark ? RGB(18, 22, 32) : RGB(235, 240, 248);
        t.keycapBorder = dark ? RGB(36, 46, 64) : RGB(205, 215, 230);
        t.keycapText = dark ? RGB(110, 135, 170) : RGB(95, 110, 135);
        t.keycapCurBg = dark ? RGB(0, 242, 254) : RGB(2, 132, 199);
        t.keycapCurText = dark ? RGB(8, 10, 15) : RGB(255, 255, 255);
        t.compBg = dark ? RGB(16, 20, 30) : RGB(230, 238, 248);
        t.compBorder = dark ? RGB(32, 42, 60) : RGB(195, 210, 230);
        t.compText = dark ? RGB(0, 242, 254) : RGB(2, 132, 199);
        t.enBadgeBg = dark ? RGB(14, 34, 50) : RGB(215, 230, 248);
        t.enBadgeBorder = dark ? RGB(28, 62, 90) : RGB(180, 205, 235);
        t.enBadgeText = dark ? RGB(0, 242, 254) : RGB(2, 132, 199);
        t.idxColor = dark ? RGB(85, 110, 140) : RGB(2, 132, 199);
        t.textColor = dark ? RGB(210, 225, 245) : RGB(25, 35, 55);
        t.selTextColor = dark ? RGB(255, 255, 255) : RGB(7, 89, 133); // 浅色下使用深青蓝高对比，绝不泛白！
        t.arrowActive = dark ? RGB(0, 242, 254) : RGB(2, 132, 199);
        t.arrowInactive = dark ? RGB(40, 50, 70) : RGB(175, 190, 210);
        t.arrowPillBg = dark ? RGB(18, 22, 32) : RGB(235, 240, 248);
        t.arrowPillBorder = dark ? RGB(36, 46, 64) : RGB(205, 215, 230);
        break;

    case UIStyle::Aura:
        // 4. Aura 全景微光漫游 (Kevin Powell 动态发光渐变 + Magic UI Shine Border)
        t.bg = dark ? RGB(14, 16, 22) : RGB(254, 252, 255);
        t.border = dark ? RGB(34, 38, 50) : RGB(235, 225, 242);
        t.borderWidth = 1;
        t.cornerRadius = 12;
        t.capsuleBg = dark ? RGB(34, 46, 76) : RGB(252, 231, 243);
        t.capsuleBgTop = dark ? RGB(48, 36, 78) : RGB(254, 236, 246);
        t.capsuleBgBottom = dark ? RGB(32, 24, 56) : RGB(246, 222, 238);
        t.capsuleBorder = dark ? RGB(236, 72, 153) : RGB(219, 39, 119);
        t.hasCapsuleBorder = true;
        t.accentBar = dark ? RGB(236, 72, 153) : RGB(219, 39, 119);
        t.hasAccentBar = true;
        t.keycapBg = dark ? RGB(20, 24, 34) : RGB(238, 242, 248);
        t.keycapBorder = dark ? RGB(38, 48, 68) : RGB(210, 220, 232);
        t.keycapText = dark ? RGB(125, 145, 180) : RGB(100, 115, 138);
        t.keycapCurBg = dark ? RGB(236, 72, 153) : RGB(219, 39, 119);
        t.keycapCurText = RGB(255, 255, 255);
        t.compBg = dark ? RGB(18, 22, 32) : RGB(232, 238, 250);
        t.compBorder = dark ? RGB(36, 44, 66) : RGB(200, 212, 232);
        t.compText = dark ? RGB(236, 72, 153) : RGB(219, 39, 119);
        t.enBadgeBg = dark ? RGB(25, 30, 52) : RGB(222, 230, 250);
        t.enBadgeBorder = dark ? RGB(50, 60, 96) : RGB(190, 205, 240);
        t.enBadgeText = dark ? RGB(236, 72, 153) : RGB(219, 39, 119);
        t.idxColor = dark ? RGB(140, 110, 170) : RGB(219, 39, 119);
        t.textColor = dark ? RGB(215, 225, 245) : RGB(35, 25, 45);
        t.selTextColor = dark ? RGB(255, 255, 255) : RGB(157, 23, 77); // 浅色下使用高对比深玫红，温润奢华！
        t.arrowActive = dark ? RGB(236, 72, 153) : RGB(219, 39, 119);
        t.arrowInactive = dark ? RGB(50, 40, 65) : RGB(200, 185, 210);
        t.arrowPillBg = dark ? RGB(20, 24, 34) : RGB(238, 242, 248);
        t.arrowPillBorder = dark ? RGB(38, 48, 68) : RGB(210, 220, 232);
        break;

    case UIStyle::Fluent:
        // 5. Win11 Fluent 现代系统级 (微软官方原生对齐: 平滑微动滑行胶囊 + 天际蓝指示条)
        t.bg = dark ? RGB(32, 32, 35) : RGB(252, 252, 253);
        t.border = dark ? RGB(58, 60, 66) : RGB(226, 228, 234);
        t.borderWidth = 1;
        t.cornerRadius = 10;
        t.capsuleBg = dark ? RGB(46, 48, 54) : RGB(236, 238, 244);
        t.capsuleBgTop = dark ? RGB(50, 52, 58) : RGB(240, 242, 248);
        t.capsuleBgBottom = dark ? RGB(42, 44, 50) : RGB(230, 232, 238);
        t.capsuleBorder = dark ? RGB(68, 70, 78) : RGB(210, 214, 222);
        t.hasCapsuleBorder = true;
        t.accentBar = dark ? RGB(76, 194, 255) : RGB(0, 103, 192);
        t.hasAccentBar = true;
        t.keycapBg = dark ? RGB(24, 26, 30) : RGB(242, 244, 248);
        t.keycapBorder = dark ? RGB(48, 50, 56) : RGB(218, 220, 228);
        t.keycapText = dark ? RGB(140, 145, 155) : RGB(100, 105, 115);
        t.keycapCurBg = dark ? RGB(76, 194, 255) : RGB(0, 103, 192);
        t.keycapCurText = dark ? RGB(16, 18, 22) : RGB(255, 255, 255);
        t.compBg = dark ? RGB(26, 28, 32) : RGB(238, 240, 245);
        t.compBorder = dark ? RGB(48, 52, 60) : RGB(210, 215, 225);
        t.compText = dark ? RGB(76, 194, 255) : RGB(0, 103, 192);
        t.enBadgeBg = dark ? RGB(20, 36, 54) : RGB(230, 242, 255);
        t.enBadgeBorder = dark ? RGB(40, 68, 100) : RGB(190, 220, 255);
        t.enBadgeText = dark ? RGB(76, 194, 255) : RGB(0, 103, 192);
        t.idxColor = dark ? RGB(140, 145, 155) : RGB(105, 110, 122);
        t.textColor = dark ? RGB(240, 240, 242) : RGB(24, 26, 32);
        t.selTextColor = dark ? RGB(255, 255, 255) : RGB(18, 20, 26);
        t.arrowActive = dark ? RGB(76, 194, 255) : RGB(0, 103, 192);
        t.arrowInactive = dark ? RGB(60, 65, 75) : RGB(185, 190, 200);
        t.arrowPillBg = dark ? RGB(24, 26, 30) : RGB(242, 244, 248);
        t.arrowPillBorder = dark ? RGB(48, 50, 56) : RGB(218, 220, 228);
        break;

    case UIStyle::LiquidGlass:
        // 6. 苹果液态玻璃 (macOS 对标: 大曲率 Squircle + 果冻流体弹性拉伸胶囊)
        t.bg = dark ? RGB(28, 28, 34) : RGB(248, 249, 252);
        t.border = dark ? RGB(54, 56, 68) : RGB(220, 224, 234);
        t.borderWidth = 1;
        t.cornerRadius = 14;
        t.capsuleBg = RGB(0, 122, 255);
        t.capsuleBgTop = RGB(0, 132, 255);
        t.capsuleBgBottom = RGB(0, 102, 220);
        t.capsuleBorder = RGB(64, 156, 255);
        t.hasCapsuleBorder = true;
        t.accentBar = RGB(0, 122, 255);
        t.hasAccentBar = false;
        t.keycapBg = dark ? RGB(20, 22, 28) : RGB(240, 242, 246);
        t.keycapBorder = dark ? RGB(45, 48, 58) : RGB(215, 218, 226);
        t.keycapText = dark ? RGB(140, 145, 160) : RGB(110, 115, 128);
        t.keycapCurBg = RGB(0, 122, 255);
        t.keycapCurText = RGB(255, 255, 255);
        t.compBg = dark ? RGB(22, 24, 30) : RGB(236, 238, 244);
        t.compBorder = dark ? RGB(46, 50, 62) : RGB(212, 216, 226);
        t.compText = RGB(0, 122, 255);
        t.enBadgeBg = dark ? RGB(16, 32, 54) : RGB(225, 238, 255);
        t.enBadgeBorder = dark ? RGB(32, 60, 96) : RGB(180, 212, 255);
        t.enBadgeText = RGB(0, 122, 255);
        t.idxColor = dark ? RGB(140, 145, 160) : RGB(110, 115, 128);
        t.textColor = dark ? RGB(235, 235, 242) : RGB(28, 28, 32);
        t.selTextColor = RGB(255, 255, 255); // 纯白高亮在苹果蓝底上极度通透清晰！
        t.arrowActive = RGB(0, 122, 255);
        t.arrowInactive = dark ? RGB(60, 64, 76) : RGB(180, 185, 195);
        t.arrowPillBg = dark ? RGB(20, 22, 28) : RGB(240, 242, 246);
        t.arrowPillBorder = dark ? RGB(45, 48, 58) : RGB(215, 218, 226);
        break;

    case UIStyle::NeoBrutalism:
        // 7. 新野兽派 Pop (潮玩高对比黑边: 波普明黄 + 实体按压微物理下陷)
        t.bg = dark ? RGB(24, 24, 24) : RGB(255, 253, 248);
        t.border = dark ? RGB(255, 230, 0) : RGB(18, 18, 18);
        t.borderWidth = 2;
        t.cornerRadius = 6;
        t.capsuleBg = RGB(255, 230, 0);
        t.capsuleBgTop = RGB(255, 235, 30);
        t.capsuleBgBottom = RGB(255, 220, 0);
        t.capsuleBorder = dark ? RGB(255, 255, 255) : RGB(18, 18, 18);
        t.hasCapsuleBorder = true;
        t.accentBar = RGB(255, 230, 0);
        t.hasAccentBar = false;
        t.keycapBg = dark ? RGB(35, 35, 35) : RGB(240, 238, 230);
        t.keycapBorder = dark ? RGB(80, 80, 80) : RGB(18, 18, 18);
        t.keycapText = dark ? RGB(200, 200, 200) : RGB(18, 18, 18);
        t.keycapCurBg = RGB(255, 230, 0);
        t.keycapCurText = RGB(10, 10, 10);
        t.compBg = dark ? RGB(30, 30, 30) : RGB(245, 242, 235);
        t.compBorder = dark ? RGB(70, 70, 70) : RGB(18, 18, 18);
        t.compText = dark ? RGB(255, 230, 0) : RGB(18, 18, 18);
        t.enBadgeBg = dark ? RGB(40, 35, 10) : RGB(255, 248, 210);
        t.enBadgeBorder = dark ? RGB(80, 70, 20) : RGB(18, 18, 18);
        t.enBadgeText = dark ? RGB(255, 230, 0) : RGB(18, 18, 18);
        t.idxColor = dark ? RGB(180, 180, 180) : RGB(80, 80, 80);
        t.textColor = dark ? RGB(255, 255, 255) : RGB(18, 18, 18);
        t.selTextColor = RGB(18, 18, 18); // 纯黑粗体在明黄底上极其醒目！
        t.arrowActive = dark ? RGB(255, 230, 0) : RGB(18, 18, 18);
        t.arrowInactive = dark ? RGB(80, 80, 80) : RGB(180, 180, 180);
        t.arrowPillBg = dark ? RGB(35, 35, 35) : RGB(240, 238, 230);
        t.arrowPillBorder = dark ? RGB(80, 80, 80) : RGB(18, 18, 18);
        break;

    case UIStyle::RetroCRT:
        // 8. 赛博朋克 CRT 终端 (黑客终端点阵: 深黑显像管底色 + 荧光绿 + CRT扫描微脉冲)
        t.bg = RGB(5, 12, 7);
        t.border = RGB(0, 255, 102);
        t.borderWidth = 1;
        t.cornerRadius = 4;
        t.isMonospace = true;
        t.capsuleBg = RGB(0, 255, 102);
        t.capsuleBgTop = RGB(0, 255, 120);
        t.capsuleBgBottom = RGB(0, 220, 80);
        t.capsuleBorder = RGB(0, 255, 102);
        t.hasCapsuleBorder = true;
        t.accentBar = RGB(0, 255, 102);
        t.hasAccentBar = false;
        t.keycapBg = RGB(10, 22, 14);
        t.keycapBorder = RGB(0, 180, 70);
        t.keycapText = RGB(0, 200, 80);
        t.keycapCurBg = RGB(0, 255, 102);
        t.keycapCurText = RGB(5, 12, 7);
        t.compBg = RGB(8, 18, 10);
        t.compBorder = RGB(0, 160, 65);
        t.compText = RGB(0, 255, 102);
        t.enBadgeBg = RGB(12, 28, 16);
        t.enBadgeBorder = RGB(0, 180, 75);
        t.enBadgeText = RGB(0, 255, 102);
        t.idxColor = RGB(0, 180, 75);
        t.textColor = RGB(0, 255, 102);
        t.selTextColor = RGB(5, 12, 7); // 反色黑字在荧光绿底上瞬间突显！
        t.arrowActive = RGB(0, 255, 102);
        t.arrowInactive = RGB(0, 80, 35);
        t.arrowPillBg = RGB(10, 22, 14);
        t.arrowPillBorder = RGB(0, 180, 70);
        break;

    case UIStyle::Muji:
        // 9. 和纸极简禅意 (日系和纸护眼暖调: 暖燕麦和纸色 + 茶褐墨迹 + 水墨轻晕染淡入)
        t.bg = dark ? RGB(28, 26, 24) : RGB(247, 245, 238);
        t.border = dark ? RGB(60, 56, 52) : RGB(227, 221, 208);
        t.borderWidth = 1;
        t.cornerRadius = 8;
        t.capsuleBg = dark ? RGB(195, 75, 55) : RGB(236, 232, 222);
        t.capsuleBgTop = dark ? RGB(205, 85, 62) : RGB(240, 236, 226);
        t.capsuleBgBottom = dark ? RGB(180, 68, 48) : RGB(230, 226, 216);
        t.capsuleBorder = dark ? RGB(220, 95, 70) : RGB(200, 75, 49);
        t.hasCapsuleBorder = true;
        t.accentBar = RGB(200, 75, 49);
        t.hasAccentBar = true;
        t.keycapBg = dark ? RGB(22, 20, 18) : RGB(240, 237, 230);
        t.keycapBorder = dark ? RGB(50, 46, 42) : RGB(220, 214, 202);
        t.keycapText = dark ? RGB(140, 135, 125) : RGB(110, 100, 90);
        t.keycapCurBg = RGB(200, 75, 49);
        t.keycapCurText = RGB(255, 255, 255);
        t.compBg = dark ? RGB(24, 22, 20) : RGB(242, 239, 232);
        t.compBorder = dark ? RGB(52, 48, 44) : RGB(222, 216, 204);
        t.compText = RGB(200, 75, 49);
        t.enBadgeBg = dark ? RGB(32, 24, 22) : RGB(250, 235, 230);
        t.enBadgeBorder = dark ? RGB(64, 45, 40) : RGB(235, 195, 185);
        t.enBadgeText = RGB(200, 75, 49);
        t.idxColor = dark ? RGB(140, 135, 125) : RGB(150, 60, 40);
        t.textColor = dark ? RGB(220, 215, 205) : RGB(45, 40, 35);
        t.selTextColor = dark ? RGB(255, 255, 255) : RGB(180, 50, 30); // 浅色下使用朱红墨色印章文字，优雅高对比！
        t.arrowActive = RGB(200, 75, 49);
        t.arrowInactive = dark ? RGB(65, 60, 55) : RGB(185, 180, 170);
        t.arrowPillBg = dark ? RGB(22, 20, 18) : RGB(240, 237, 230);
        t.arrowPillBorder = dark ? RGB(50, 46, 42) : RGB(220, 214, 202);
        break;

    default:
        t.bg = dark ? RGB(34, 37, 44) : RGB(230, 233, 239);
        t.border = dark ? RGB(48, 52, 62) : RGB(218, 221, 228);
        t.borderWidth = 1;
        t.cornerRadius = 12;
        t.capsuleBg = dark ? RGB(26, 28, 34) : RGB(216, 219, 226);
        t.capsuleBgTop = dark ? RGB(28, 30, 38) : RGB(220, 223, 230);
        t.capsuleBgBottom = dark ? RGB(22, 24, 30) : RGB(210, 213, 220);
        t.capsuleBorder = dark ? RGB(44, 48, 58) : RGB(195, 199, 208);
        t.hasCapsuleBorder = true;
        t.accentBar = dark ? RGB(100, 180, 255) : RGB(70, 75, 85);
        t.hasAccentBar = false;
        t.keycapBg = dark ? RGB(28, 30, 36) : RGB(224, 227, 234);
        t.keycapBorder = dark ? RGB(46, 50, 60) : RGB(208, 212, 220);
        t.keycapText = dark ? RGB(120, 125, 135) : RGB(80, 90, 105);
        t.keycapCurBg = dark ? RGB(100, 180, 255) : RGB(70, 75, 85);
        t.keycapCurText = dark ? RGB(16, 18, 22) : RGB(255, 255, 255);
        t.compBg = dark ? RGB(28, 30, 36) : RGB(224, 227, 234);
        t.compBorder = dark ? RGB(46, 50, 60) : RGB(208, 212, 220);
        t.compText = dark ? RGB(100, 180, 255) : RGB(30, 40, 60);
        t.enBadgeBg = dark ? RGB(22, 28, 38) : RGB(220, 226, 236);
        t.enBadgeBorder = dark ? RGB(42, 54, 72) : RGB(195, 205, 220);
        t.enBadgeText = dark ? RGB(100, 180, 255) : RGB(30, 40, 60);
        t.idxColor = dark ? RGB(120, 125, 135) : RGB(80, 90, 105);
        t.textColor = dark ? RGB(190, 195, 205) : RGB(45, 55, 72);
        t.selTextColor = dark ? RGB(100, 180, 255) : RGB(20, 25, 35); // 浅色下使用凹陷深色高对比文字！
        t.arrowActive = dark ? RGB(100, 180, 255) : RGB(50, 60, 80);
        t.arrowInactive = dark ? RGB(55, 60, 70) : RGB(180, 185, 195);
        t.arrowPillBg = dark ? RGB(28, 30, 36) : RGB(224, 227, 234);
        t.arrowPillBorder = dark ? RGB(46, 50, 60) : RGB(208, 212, 220);
        break;
    }
    return t;
}

static HFONT MakeFont(int height, bool bold, bool monospace = false)
{
    const wchar_t* face = monospace ? L"Consolas" : L"Microsoft YaHei UI";
    HFONT hf = CreateFontW(height, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
    if (!hf && !monospace) {
        hf = CreateFontW(height, 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                         CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    }
    return hf;
}

// 确保字体使用 Windows 现代无衬线高保真 UI 字体栈：彻底根除宋体回退
static Gdiplus::Font* CreateModernFont(float size, bool bold = false, bool monospace = false)
{
    Gdiplus::FontStyle style = bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular;
    if (monospace) {
        const wchar_t* monoFonts[] = { L"Cascadia Code", L"Cascadia Mono", L"Consolas", L"Courier New" };
        for (auto name : monoFonts) {
            Gdiplus::FontFamily fam(name);
            if (fam.IsAvailable() && fam.GetLastStatus() == Gdiplus::Ok) {
                Gdiplus::Font* f = new Gdiplus::Font(&fam, size, style, Gdiplus::UnitPixel);
                if (f && f->GetLastStatus() == Gdiplus::Ok) return f;
                delete f;
            }
        }
    }

    const wchar_t* sansFonts[] = {
        L"Microsoft YaHei UI",
        L"微软雅黑",
        L"Microsoft YaHei",
        L"Segoe UI Variable Display",
        L"Segoe UI",
        L"PingFang SC",
        L"HarmonyOS Sans SC",
        L"Arial"
    };

    for (auto name : sansFonts) {
        Gdiplus::FontFamily fam(name);
        if (fam.IsAvailable() && fam.GetLastStatus() == Gdiplus::Ok) {
            Gdiplus::Font* f = new Gdiplus::Font(&fam, size, style, Gdiplus::UnitPixel);
            if (f && f->GetLastStatus() == Gdiplus::Ok) {
                return f;
            }
            delete f;
        }
    }

    // 终极保底：无衬线通用族，绝不使用默认宋体
    const Gdiplus::FontFamily* genericSans = Gdiplus::FontFamily::GenericSansSerif();
    return new Gdiplus::Font(genericSans, size, style, Gdiplus::UnitPixel);
}

static float MeasureGdiplusWidth(Gdiplus::Graphics& g, const std::wstring& str, Gdiplus::Font* font)
{
    if (str.empty() || font == nullptr) return 0.0f;
    Gdiplus::StringFormat fmt = Gdiplus::StringFormat::GenericTypographic();
    fmt.SetFormatFlags(fmt.GetFormatFlags() | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    Gdiplus::RectF bounds;
    g.MeasureString(str.c_str(), (int)str.size(), font, Gdiplus::PointF(0, 0), &fmt, &bounds);
    return bounds.Width;
}

static std::wstring ItemLabel(const CandSpec& spec, size_t i)
{
    std::wstring label;
    if (!spec.noIndex) {
        label += (wchar_t)(L'1' + (int)i);
        label += L" ";
    }
    label += spec.items[i];
    return label;
}

int CandPageCount(int total)
{
    if (total <= 0) return 0;
    return (total + kCandPerPage - 1) / kCandPerPage;
}

int CandPageItemCount(int total, int page)
{
    if (page < 0) return 0;
    int start = page * kCandPerPage;
    if (start >= total) return 0;
    int left = total - start;
    return left > kCandPerPage ? kCandPerPage : left;
}

std::wstring CandHintText(const CandSpec& spec)
{
    if (spec.staleNotice) return L"\u8f93\u5165\u6cd5\u5df2\u66f4\u65b0\uff0c\u8bf7\u91cd\u542f\u672c\u7a0b\u5e8f";
    if (spec.noIndex) return std::wstring();
    if (spec.pages > 1) return std::wstring(kPageArrowLeft) + L" " + kPageArrowRight;
    (void)spec.mode;
    return std::wstring();
}

bool CandWorkAreaForPoint(int x, int y, RECT* out)
{
    if (out == nullptr) return false;
    POINT pt;
    pt.x = x;
    pt.y = y;
    HMONITOR hm = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi;
    ZeroMemory(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (hm != nullptr && GetMonitorInfoW(hm, &mi)) {
        *out = mi.rcWork;
        return true;
    }
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw <= 0 || vh <= 0) {
        out->left = 0; out->top = 0;
        out->right = GetSystemMetrics(SM_CXSCREEN);
        out->bottom = GetSystemMetrics(SM_CYSCREEN);
        return false;
    }
    out->left = vx; out->top = vy;
    out->right = vx + vw; out->bottom = vy + vh;
    return false;
}

CandLayout CandLayoutFor(HDC hdc, const CandSpec& spec, const RECT& caret, const RECT& work)
{
    CandLayout L;
    if (hdc == nullptr) return L;

    EnsureGdiplus();
    EnablePerMonitorDpiAware();
    Gdiplus::Graphics g(hdc);
    g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

    // 核心：直接以插入符 caret 的物理屏幕坐标获取真实有效 DPI 缩放比！杜绝桌面 DC 窗口 96 DPI 误判！
    float dpiScale = GetCurrentDpiScaleFor(nullptr, caret.left, caret.bottom);
    if (dpiScale < 0.5f) dpiScale = 1.0f;
    L.dpiScale = dpiScale;

    bool mono = (g_uiStyle == UIStyle::RetroCRT);
    float wordSize = (float)(GetFontH() > 0 ? GetFontH() : 14) * dpiScale;
    if (wordSize < 12.0f * dpiScale) wordSize = 12.0f * dpiScale;
    if (wordSize > 16.0f * dpiScale) wordSize = 16.0f * dpiScale;
    float idxSize = wordSize * 0.75f;
    float compSize = wordSize * 0.85f;

    Gdiplus::Font* fWord = CreateModernFont(wordSize, false, mono);
    Gdiplus::Font* fWordBold = CreateModernFont(wordSize, true, mono);
    Gdiplus::Font* fIdx = CreateModernFont(idxSize, false, mono);
    Gdiplus::Font* fComp = CreateModernFont(compSize, true, mono);

    int curPadX = (int)(kPaddingX * dpiScale + 0.5f);
    int curPadY = (int)(kPaddingY * dpiScale + 0.5f);
    int curItemGap = (int)(6.0f * dpiScale + 0.5f);
    int curPillW = (int)(kArrowPillW * dpiScale + 0.5f);
    int curPillH = (int)(kArrowPillH * dpiScale + 0.5f);

    float itemPadX = 5.0f * dpiScale;
    float itemPadY = 2.0f * dpiScale;
    int slotH = (int)(wordSize + itemPadY * 2.0f + 2.0f + 0.5f);

    L.wordSize = wordSize;
    L.idxSize = idxSize;
    L.compSize = compSize;
    L.slotH = slotH;

    // 1. 拼音回显小胶囊宽度（如果非空）
    int compPillW = 0;
    int compTotalW = 0;
    std::wstring compWstr;
    if (!spec.compose.empty()) {
        compWstr = U8W(spec.compose) + L"|";
        float wText = MeasureGdiplusWidth(g, compWstr, fComp);
        float minCompW = (float)compWstr.size() * compSize * 0.55f;
        if (wText < minCompW) wText = minCompW;
        compPillW = (int)(wText + 8.0f * dpiScale + 0.5f);
        L.compX = curPadX;
        L.compW = compPillW;
        compTotalW = compPillW + (int)(8.0f * dpiScale + 0.5f);
    }

    std::wstring hint = CandHintText(spec);
    int w = 0, h = 0;
    int hintY = 0, hintX = 0;

    if (g_layoutDir == CandLayoutDir::Vertical) {
        // 竖排单列布局
        int maxSlotW = 0;
        int currY = curPadY;

        for (size_t i = 0; i < spec.items.size() && (int)i < kCandPerPage; ++i) {
            float wIdx = 0.0f;
            if (!spec.noIndex) {
                std::wstring idxStr = (g_uiStyle == UIStyle::RetroCRT) ?
                    (L"[" + std::to_wstring(i + 1) + L"]") :
                    (std::to_wstring(i + 1) + L".");
                wIdx = MeasureGdiplusWidth(g, idxStr, fIdx) + 3.0f * dpiScale;
            }
            float wWord = MeasureGdiplusWidth(g, spec.items[i], fWordBold);
            float minItemW = 0.0f;
            for (wchar_t ch : spec.items[i]) {
                if (ch >= 0x4e00 && ch <= 0x9fff) minItemW += wordSize * 1.05f;
                else minItemW += wordSize * 0.62f;
            }
            if (wWord < minItemW) wWord = minItemW;

            int slotW = (int)(wIdx + wWord + itemPadX * 2.0f + 0.5f);
            if (slotW > maxSlotW) maxSlotW = slotW;

            L.itemX.push_back(curPadX);
            L.itemW.push_back(slotW);
            L.itemYList.push_back(currY);
            currY += slotH + (int)(4.0f * dpiScale);
        }

        if (!hint.empty()) {
            hintY = currY + 4;
            currY += curPillH + (int)(8.0f * dpiScale);
        }

        w = maxSlotW + curPadX * 2;
        if (w < curPillW + curPadX * 2) w = curPillW + curPadX * 2;
        if (w < (int)(120 * dpiScale) && !spec.items.empty()) w = (int)(120 * dpiScale);
        h = currY + curPadY;
        hintX = w - curPadX - curPillW - 4;
    } else {
        // 现代横排单行布局
        int startX = curPadX + compTotalW;
        int currX = startX;

        for (size_t i = 0; i < spec.items.size() && (int)i < kCandPerPage; ++i) {
            float wIdx = 0.0f;
            if (!spec.noIndex) {
                std::wstring idxStr = (g_uiStyle == UIStyle::RetroCRT) ?
                    (L"[" + std::to_wstring(i + 1) + L"]") :
                    (std::to_wstring(i + 1) + L".");
                wIdx = MeasureGdiplusWidth(g, idxStr, fIdx) + 3.0f * dpiScale;
            }
            // 采用粗体测量汉字宽度，确保粗体首选能完美置于槽位内部
            float wWord = MeasureGdiplusWidth(g, spec.items[i], fWordBold);
            float minItemW = 0.0f;
            for (wchar_t ch : spec.items[i]) {
                if (ch >= 0x4e00 && ch <= 0x9fff) minItemW += wordSize * 1.05f;
                else minItemW += wordSize * 0.62f;
            }
            if (wWord < minItemW) wWord = minItemW;

            int slotW = (int)(wIdx + wWord + itemPadX * 2.0f + 0.5f);

            L.itemX.push_back(currX);
            L.itemW.push_back(slotW);
            currX += slotW + curItemGap;
        }
        int itemsRight = (L.itemX.empty() ? startX : (currX - curItemGap));

        int wHint = (!hint.empty() ? (curPillW + (int)(14.0f * dpiScale)) : 0);
        int shadowExtra = (g_uiStyle == UIStyle::NeoBrutalism) ? (int)(4.0f * dpiScale + 0.5f) : 0;

        w = itemsRight + curPadX + wHint + shadowExtra;
        if (w < (int)(110 * dpiScale) && !spec.items.empty()) w = (int)(110 * dpiScale);

        h = slotH + curPadY * 2 + shadowExtra;
        L.itemY = curPadY;
        hintY = curPadY + (slotH - curPillH) / 2;
        hintX = w - curPadX - curPillW - shadowExtra;
    }

    delete fWord;
    delete fWordBold;
    delete fIdx;
    delete fComp;

    int workW = work.right - work.left;
    int workH = work.bottom - work.top;
    if (workW > 0 && w > workW) w = workW;
    if (workH > 0 && h > workH) h = workH;

    int x = caret.left;
    int y = caret.bottom + kAnchorGap;
    if (y + h > work.bottom) y = caret.top - h - kAnchorGap;
    if (x + w > work.right) x = work.right - w;
    if (x < work.left) x = work.left;
    if (y + h > work.bottom) y = work.bottom - h;
    if (y < work.top) y = work.top;

    L.x = x;
    L.y = y;
    L.w = w;
    L.h = h;
    L.hintY = hintY;
    L.hintX = hintX;
    return L;
}

static UINT s_uMsgReload = RegisterWindowMessageW(L"MMFREE_CONFIG_RELOAD");
static UINT s_uMsgWebPick = RegisterWindowMessageW(L"MMFREE_WEBUI_PICK_EVENT");
static UINT s_uMsgWebPage = RegisterWindowMessageW(L"MMFREE_WEBUI_PAGE_EVENT");
static UINT s_uMsgMemoryReload = RegisterWindowMessageW(L"MMFREE_MEMORY_RELOAD");
static UINT s_uMsgUndoLearning = RegisterWindowMessageW(L"MMFREE_MEMORY_UNDO");

static constexpr UINT_PTR kTimerWebUIRetry = 0x4D47;

static std::wstring ModuleDirOfCandidateWindow()
{
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&ModuleDirOfCandidateWindow), &module) && module) {
        wchar_t path[MAX_PATH] = { 0 };
        DWORD n = GetModuleFileNameW(module, path, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            std::wstring s(path, n);
            size_t slash = s.find_last_of(L"\\/");
            if (slash != std::wstring::npos) return s.substr(0, slash);
        }
    }
    return {};
}

CandidateWindow::CandidateWindow() : _hwnd(nullptr),
    _beamProgress(-1.0f), _spotlightFocus(0.0f)
{
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = 0;          // 现代 Win11 DWM 硬件圆角原生无损漫反射阴影，彻底消灭黑狗牙
    wc.lpfnWndProc = &CandidateWindow::_WndProc;
    HMODULE module=nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                      reinterpret_cast<LPCWSTR>(&CandidateWindow::_WndProc),&module);
    wc.hInstance = module;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);
    wc.lpszClassName = kWndClass;
    RegisterClassExW(&wc);
    // The visible UI lives in WebView2; this endpoint must exist to receive its replies.
    _hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                           kWndClass, L"", WS_POPUP, 0, 0, 1, 1,
                           nullptr, nullptr, module, this);
    if (_hwnd) {
        // 放行跨完整性回调（高权限管理员宿主可接收中等权限 WebUI/设置中心的选词、翻页与重载通知）
        ChangeWindowMessageFilterEx(_hwnd, s_uMsgReload, MSGFLT_ALLOW, nullptr);
        ChangeWindowMessageFilterEx(_hwnd, s_uMsgWebPick, MSGFLT_ALLOW, nullptr);
        ChangeWindowMessageFilterEx(_hwnd, s_uMsgWebPage, MSGFLT_ALLOW, nullptr);
        ChangeWindowMessageFilterEx(_hwnd, s_uMsgMemoryReload, MSGFLT_ALLOW, nullptr);
        ChangeWindowMessageFilterEx(_hwnd, s_uMsgUndoLearning, MSGFLT_ALLOW, nullptr);
    }
    InterlockedIncrement(&s_candidateInstances);
}

CandidateWindow::~CandidateWindow()
{
    onIdleFlush = nullptr;
    Hide();
    if(_hwnd && IsWindow(_hwnd)){
        KillTimer(_hwnd,IDT_ANIM);
        KillTimer(_hwnd,0x4D46);
        KillTimer(_hwnd,kTimerWebUIRetry);
        SetWindowLongPtrW(_hwnd,GWLP_USERDATA,0);
        DestroyWindow(_hwnd);
    }
    _hwnd=nullptr;
    if(InterlockedDecrement(&s_candidateInstances)==0){
        HMODULE module=nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                          reinterpret_cast<LPCWSTR>(&CandidateWindow::_WndProc),&module);
        UnregisterClassW(kWndClass,module);
    }
}

void CandidateWindow::_ApplyCornerPreference()
{
    if (_hwnd == nullptr) return;
    typedef HRESULT (WINAPI *DwmSetWindowAttributeFunc)(HWND, DWORD, LPCVOID, DWORD);
    HMODULE hDwm = GetModuleHandleW(L"dwmapi.dll");
    if (!hDwm) hDwm = LoadLibraryW(L"dwmapi.dll");
    if (hDwm) {
        auto pDwmSet = (DwmSetWindowAttributeFunc)GetProcAddress(hDwm, "DwmSetWindowAttribute");
        if (pDwmSet) {
            DWORD corner = 2; // DWMWCP_ROUND (Win11 官方大圆角)
            if (g_uiStyle == UIStyle::Raycast || g_uiStyle == UIStyle::Linear) {
                corner = 3;   // DWMWCP_ROUNDSMALL 微倒角
            }
            pDwmSet(_hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));

            BOOL darkVal = IsDarkModeActive() ? TRUE : FALSE;
            pDwmSet(_hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &darkVal, sizeof(darkVal));
        }
    }
}

static const wchar_t* GetCurrentStyleTitle(UIStyle s) {
    switch (s) {
    case UIStyle::BorderBeam: return L"🌌 极光巡航 (Magic UI)";
    case UIStyle::Raycast: return L"💎 Raycast 极简磁吸";
    case UIStyle::Linear: return L"⚡ Linear 靛紫星芒";
    case UIStyle::Spotlight: return L"🎯 轨迹激光与聚光灯 (Aceternity)";
    case UIStyle::Aura: return L"🌈 全景微光漫游 (Kevin Powell)";
    case UIStyle::Fluent: return L"💻 Win11 Fluent 原生";
    case UIStyle::LiquidGlass: return L"🍎 苹果液态玻璃";
    case UIStyle::NeoBrutalism: return L"💥 新野兽派 Pop";
    case UIStyle::RetroCRT: return L"📟 赛博朋克 CRT";
    case UIStyle::Muji: return L"📜 和纸极简禅意";
    default: return L"🌌 极光巡航 (Magic UI)";
    }
}

static void SaveStyleToConfig(int newStyle) {
    wchar_t localApp[MAX_PATH] = { 0 };
    std::wstring iniPath = L"tip_config.ini";
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
        iniPath = std::wstring(localApp) + L"\\MMfreeIME\\tip_config.ini";
    }
    std::ifstream fin(iniPath);
    std::vector<std::string> lines;
    bool found = false;
    if (fin.is_open()) {
        std::string line;
        while (std::getline(fin, line)) {
            if (line.rfind("style=", 0) == 0) {
                lines.push_back("style=" + std::to_string(newStyle));
                found = true;
            } else {
                lines.push_back(line);
            }
        }
        fin.close();
    }
    if (!found) {
        lines.push_back("style=" + std::to_string(newStyle));
    }
    std::ofstream fout(iniPath);
    if (fout.is_open()) {
        for (const auto& l : lines) {
            fout << l << "\n";
        }
        fout.flush();
    }
}

void ReloadConfigFromIni() {
    wchar_t localApp[MAX_PATH] = { 0 };
    std::wstring iniPath = L"tip_config.ini";
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
        iniPath = std::wstring(localApp) + L"\\MMfreeIME\\tip_config.ini";
    }
    std::ifstream fin(iniPath);
    if (!fin.is_open()) {
        fin.open("tip_config.ini");
    }
    if (!fin.is_open()) return;
    std::string line;
    while (std::getline(fin, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos || line.empty() || line[0] == '#') continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
        while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r')) v.pop_back();
        size_t vs = v.find_first_not_of(" \t");
        if (vs != std::string::npos) v = v.substr(vs);

        if (k == "anim_preset") {
            int val = std::atoi(v.c_str());
            if (val >= 0 && val <= 3) g_animPreset = (AnimPreset)val;
        } else if (k == "anim") {
            g_animEnabled = (v == "1" || v == "true" || v == "on");
        } else if (k == "style") {
            int val = std::atoi(v.c_str());
            if (val >= 0 && val <= 35) g_uiStyle = (UIStyle)val;
        } else if (k == "theme") {
            int val = std::atoi(v.c_str());
            if (val >= 0 && val <= 2) g_themeMode = (ThemeMode)val;
        } else if (k == "font_size") {
            int val = std::atoi(v.c_str());
            if (val >= 12 && val <= 36) g_fontSize = val;
        } else if (k == "cand_per_page") {
            int val = std::atoi(v.c_str());
            if (val >= 3 && val <= 9) kCandPerPage = val;
        } else if (k == "layout_dir") {
            int val = std::atoi(v.c_str());
            if (val >= 0 && val <= 1) g_layoutDir = (CandLayoutDir)val;
        }
    }
}

void CandidateWindow::_ShowContextMenu(int x, int y)
{
    HMENU hMenu = CreatePopupMenu();
    HMENU hStyleSub = CreatePopupMenu();
    HMENU hThemeSub = CreatePopupMenu();

    // 12 套预设；内部值 0–11 与网页 id 一一对应（已删除和纸禅意，菜单不带编号）
    const wchar_t* kStyles[] = {
        L"琉璃幻彩",
        L"极简磁吸 (Raycast)",
        L"莫奈睡莲",
        L"故障艺术 (Glitch)",
        L"生成式·流场 (Flow Field)",
        L"现代原生 (Win11 Fluent)",
        L"苹果玻璃 (Liquid Glass)",
        L"新野兽派 (Neo-Brutalism)",
        L"赛博终端 (Retro CRT)",
        L"生成式·粒子星云 (Nebula)",
        L"生成式·分形脉冲 (Fractal Pulse)",
        L"生成式·经典 (Generative)",
        L"纸白 (Paper)",
        L"墨色 (Ink)"
    };

    for (int i = 0; i < 14; ++i) {
        UINT flags = MF_STRING;
        if ((int)g_uiStyle == i) {
            flags |= MF_CHECKED;
        }
        AppendMenuW(hStyleSub, flags, 200 + i, kStyles[i]);
    }

    int curTheme = (int)g_themeMode;
    AppendMenuW(hThemeSub, (curTheme == 0 ? MF_CHECKED : 0) | MF_STRING, 300, L"跟随系统 (Auto)");
    AppendMenuW(hThemeSub, (curTheme == 1 ? MF_CHECKED : 0) | MF_STRING, 301, L"浅色模式 (Light)");
    AppendMenuW(hThemeSub, (curTheme == 2 ? MF_CHECKED : 0) | MF_STRING, 302, L"深色模式 (Dark)");

    AppendMenuW(hMenu, MF_STRING, 100, L"⚙   输入法设置中心 (Settings)...");
    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hStyleSub, L"🎨  风格预设快速切换 (Presets)");
    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hThemeSub, L"🌓  主题色彩模式 (Theme)");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, 101, L"📁  个人词库与配置目录 (Data Folder)...");

    // 严密保存宿主真实前台窗口与具体拥有键盘焦点的子控件句柄 (如记事本 Edit 控件)
    HWND hFore = GetForegroundWindow();
    DWORD curThread = GetCurrentThreadId();
    DWORD foreThread = hFore ? GetWindowThreadProcessId(hFore, nullptr) : 0;
    HWND hRealFocus = hFore;
    if (foreThread != 0) {
        GUITHREADINFO gti = { sizeof(gti) };
        if (GetGUIThreadInfo(foreThread, &gti) && gti.hwndFocus) {
            hRealFocus = gti.hwndFocus;
        }
    }

    if (onBeforeMenu) {
        onBeforeMenu();
    }

    // 绝不剥离 WS_EX_NOACTIVATE！绝不调用 SetForegroundWindow(_hwnd)！
    // 候选窗口保持无焦点工具窗口状态，确保宿主程序自始至终拥有激活态与 TSF 焦点，彻底杜绝失焦
    int cmd = TrackPopupMenuEx(hMenu, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON | TPM_RETURNCMD,
                               x, y, _hwnd, nullptr);

    // 将输入焦点与激活态精确稳妥归还宿主程序和文本控件 (通过置空再置入强制操作系统触发 WM_SETFOCUS 与 TSF 重连)
    if (hFore && IsWindow(hFore)) {
        if (curThread != foreThread && foreThread != 0) {
            AttachThreadInput(curThread, foreThread, TRUE);
            SetForegroundWindow(hFore);
            if (hRealFocus && IsWindow(hRealFocus)) {
                SetFocus(NULL);
                SetFocus(hRealFocus);
            }
            AttachThreadInput(curThread, foreThread, FALSE);
        } else {
            SetForegroundWindow(hFore);
            if (hRealFocus && IsWindow(hRealFocus)) {
                SetFocus(NULL);
                SetFocus(hRealFocus);
            }
        }
    }

    if (cmd == 100) {
        std::wstring modDir = ModuleDirOfCandidateWindow();
        std::wstring exe = modDir.empty() ? L"" : (modDir + L"\\MMfreeSetup.exe");
        if (exe.empty() || GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
            wchar_t localApp[MAX_PATH] = { 0 };
            std::wstring dir = L".";
            if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
                dir = std::wstring(localApp) + L"\\MMfreeIME";
            }
            exe = dir + L"\\MMfreeSetup.exe";
            if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
                exe = dir + L"\\tip_settings.exe";
            }
        }
        ShellExecuteW(nullptr, L"open", exe.c_str(), L"/settings", nullptr, SW_SHOWNORMAL);
        Hide();
    } else if (cmd >= 200 && cmd <= 213) {
        int newStyle = cmd - 200;
        if (newStyle > 13) newStyle = 13;
        SetUIStyle((UIStyle)newStyle);
        SaveStyleToConfig(newStyle);
        _ApplyCornerPreference();
        // 关键核心：选定新预设后绝对不隐藏！立即在当前屏幕原位换肤重绘，立竿见影呈现全新视觉！
        if (_hwnd && IsWindow(_hwnd) && IsWindowVisible(_hwnd)) {
            _animCapsuleX = -1.0f;
            InvalidateRect(_hwnd, nullptr, TRUE);
            UpdateWindow(_hwnd);
        }
        PostMessageW(HWND_BROADCAST, s_uMsgReload, 0, 0);
    } else if (cmd >= 300 && cmd <= 302) {
        int newTheme = cmd - 300;
        SetThemeMode((ThemeMode)newTheme);
        // 保存 theme
        wchar_t localApp[MAX_PATH] = { 0 };
        std::wstring iniPath = L"tip_config.ini";
        if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
            iniPath = std::wstring(localApp) + L"\\MMfreeIME\\tip_config.ini";
        }
        std::ifstream fin(iniPath);
        std::vector<std::string> lines;
        bool found = false;
        if (fin.is_open()) {
            std::string line;
            while (std::getline(fin, line)) {
                if (line.rfind("theme=", 0) == 0) {
                    lines.push_back("theme=" + std::to_string(newTheme));
                    found = true;
                } else {
                    lines.push_back(line);
                }
            }
            fin.close();
        }
        if (!found) lines.push_back("theme=" + std::to_string(newTheme));
        std::ofstream fout(iniPath);
        if (fout.is_open()) {
            for (const auto& l : lines) fout << l << "\n";
            fout.flush();
        }
        _ApplyCornerPreference();
        if (_hwnd && IsWindow(_hwnd) && IsWindowVisible(_hwnd)) {
            InvalidateRect(_hwnd, nullptr, TRUE);
            UpdateWindow(_hwnd);
        }
        PostMessageW(HWND_BROADCAST, s_uMsgReload, 0, 0);
    } else if (cmd == 101) {
        wchar_t localApp[MAX_PATH] = { 0 };
        if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
            std::wstring dir = std::wstring(localApp) + L"\\MMfreeIME";
            ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        Hide();
    }

    DestroyMenu(hMenu);

    // 关键：通知外部服务复位组合按键，刷新TSF焦点，让下一次击键从干净焦点启动
    if (onMenuClosed) {
        onMenuClosed();
    }
}

LRESULT CALLBACK CandidateWindow::_WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    CandidateWindow* self = (CandidateWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_NCCREATE: {
        CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
        return TRUE;
    }
    case WM_PAINT:
        if (self) self->_Paint();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_MOUSEMOVE: {
        TRACKMOUSEEVENT tme;
        ZeroMemory(&tme, sizeof(tme));
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hwnd;
        TrackMouseEvent(&tme);
        if (self) {
            self->_OnMouseMove((int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        }
        return 0;
    }
    case WM_MOUSELEAVE: {
        if (self) self->_OnMouseLeave();
        return 0;
    }
    case WM_TIMER:
        if (wp == 0x4D46) {
            KillTimer(hwnd, 0x4D46);
            if (self) self->_idleFlushScheduled = false;
            if (self && self->onIdleFlush) self->onIdleFlush();
            return 0;
        }
        if (wp == kTimerWebUIRetry) {
            if (!self || !self->_pendingWebShow || !self->_shown || self->_spec.items.empty()) {
                KillTimer(hwnd, kTimerWebUIRetry);
                if (self) { self->_pendingWebShow = false; self->_pendingWebRetries = 0; }
                return 0;
            }
            HWND hWeb = FindWindowW(L"MMfreeWebUICandClass", nullptr);
            if (hWeb != nullptr && self->_SendWebUIShow(hWeb, self->_pendingCaret)) {
                KillTimer(hwnd, kTimerWebUIRetry);
                self->_pendingWebShow = false;
                self->_pendingWebRetries = 0;
                return 0;
            }
            if (--self->_pendingWebRetries <= 0) {
                KillTimer(hwnd, kTimerWebUIRetry);
                self->_pendingWebShow = false;
                self->_pendingWebRetries = 0;
            }
            return 0;
        }
        if (self) self->_OnTimer(wp);
        return 0;
    case WM_LBUTTONDOWN:
        return 0;
    case WM_LBUTTONUP:
        if (self) self->_Pick((int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        return 0;
    case WM_RBUTTONDOWN:
        return 0;
    case WM_RBUTTONUP: {
        // 关键修复：右键松开时立即获取鼠标屏幕坐标并弹出菜单，100% 灵敏响应！
        POINT pt;
        GetCursorPos(&pt);
        if (self) self->_ShowContextMenu(pt.x, pt.y);
        return 0;
    }
    case WM_CONTEXTMENU:
        return 0; // 屏蔽后续系统冗余 WM_CONTEXTMENU，防止重复弹窗
    default:
        if (msg == s_uMsgMemoryReload) {
            // No disk access and no saving from the broadcast handler. The owner
            // will reload generations before allowing any idle persistence.
            if (self && self->onMemoryReload) self->onMemoryReload();
            if (self) self->ScheduleIdleFlush();
            return 0;
        }
        if (msg == s_uMsgReload) {
            ReloadConfigFromIni();
            if (self && self->IsVisible()) {
                self->ApplyCornerPreference();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        if (msg == s_uMsgWebPage) {
            const int delta=(int)(INT_PTR)wp;
            if(self && self->_shown && (unsigned long)lp == self->_session && self->onPage && (delta==-1 || delta==1))self->onPage(delta);
            return 0;
        }
        if (msg == s_uMsgUndoLearning) {
            if (self && self->_shown && (unsigned long)lp == self->_session &&
                self->_spec.undoAvailable && self->_spec.undoToken != 0 &&
                (unsigned long)wp == self->_spec.undoToken && self->onUndoLearning) {
                self->onUndoLearning((unsigned long)wp);
            }
            return 0;
        }
        if (msg == s_uMsgWebPick) {
            if (self && self->_shown && (unsigned long)lp == self->_session && self->onPick) {
                self->onPick((int)wp);
            }
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void CandidateWindow::_OnMouseMove(int x, int y)
{
    if (_hwnd == nullptr || _spec.items.empty()) return;
    HDC hdc = GetDC(_hwnd);
    if (hdc == nullptr) return;
    int idx = CandHitTest(hdc, _spec, _layout, x, y);
    ReleaseDC(_hwnd, hdc);

    if (idx != _hoverIndex) {
        _hoverIndex = idx;
        _targetHoverAlpha = (idx >= 0 && idx != _spec.cur) ? 1.0f : 0.0f;
        _StartAnimIfNeeded();
        InvalidateRect(_hwnd, nullptr, FALSE);
    }
}

void CandidateWindow::_OnMouseLeave()
{
    if (_hoverIndex != -1 || _targetHoverAlpha > 0.0f) {
        _hoverIndex = -1;
        _targetHoverAlpha = 0.0f;
        _StartAnimIfNeeded();
        InvalidateRect(_hwnd, nullptr, FALSE);
    }
}

void CandidateWindow::_StartAnimIfNeeded()
{
    if (!g_animEnabled || _hwnd == nullptr) return;
    if (!_timerRunning) {
        _lastAnimTick = GetTickCount64();
        SetTimer(_hwnd, IDT_ANIM, kAnimIntervalMs, nullptr);
        _timerRunning = true;
    }
}

void CandidateWindow::_OnTimer(UINT_PTR timerId)
{
    if (timerId != IDT_ANIM) return;
    bool animActive = false;

    ULONGLONG now = GetTickCount64();
    float dt = 0.008f;
    if (_lastAnimTick != 0 && now > _lastAnimTick) {
        dt = (float)(now - _lastAnimTick) / 1000.0f;
        if (dt > 0.032f) dt = 0.032f;
        if (dt < 0.001f) dt = 0.001f;
    }
    _lastAnimTick = now;

    // ① 高亮指示胶囊：Critically Damped Spring 物理阻尼弹簧 (k=460.0f, c=38.0f)
    if (_animCapsuleX >= 0.0f) {
        float dx = _targetCapsuleX - _animCapsuleX;
        float dw = _targetCapsuleW - _animCapsuleW;
        if (fabs(dx) < 0.25f && fabs(_capsuleVelX) < 1.0f &&
            fabs(dw) < 0.25f && fabs(_capsuleVelW) < 1.0f) {
            _animCapsuleX = _targetCapsuleX;
            _animCapsuleW = _targetCapsuleW;
            _capsuleVelX = 0.0f;
            _capsuleVelW = 0.0f;
        } else {
            float ax = 460.0f * dx - 38.0f * _capsuleVelX;
            _capsuleVelX += ax * dt;
            _animCapsuleX += _capsuleVelX * dt;

            float aw = 460.0f * dw - 38.0f * _capsuleVelW;
            _capsuleVelW += aw * dt;
            _animCapsuleW += _capsuleVelW * dt;

            animActive = true;
        }

        // ② 果冻弹性横向拉伸 (Squash & Stretch)：高速移动时微拉伸，停驻时回弹
        float targetStretch = fabs(_capsuleVelX) * 0.024f;
        if (targetStretch > 7.0f) targetStretch = 7.0f;
        float stretchDiff = targetStretch - _stretchW;
        if (fabs(stretchDiff) > 0.05f) {
            _stretchW += stretchDiff * (1.0f - expf(-36.0f * dt));
            animActive = true;
        } else {
            _stretchW = targetStretch;
        }

        float dy = _targetCapsuleY - _animCapsuleY;
        float dh = _targetCapsuleH - _animCapsuleH;
        if (fabs(dy) < 0.25f && fabs(_capsuleVelY) < 1.0f &&
            fabs(dh) < 0.25f && fabs(_capsuleVelH) < 1.0f) {
            _animCapsuleY = _targetCapsuleY;
            _animCapsuleH = _targetCapsuleH;
            _capsuleVelY = 0.0f;
            _capsuleVelH = 0.0f;
        } else {
            float ay = 460.0f * dy - 38.0f * _capsuleVelY;
            _capsuleVelY += ay * dt;
            _animCapsuleY += _capsuleVelY * dt;

            float ah = 460.0f * dh - 38.0f * _capsuleVelH;
            _capsuleVelH += ah * dt;
            _animCapsuleH += _capsuleVelH * dt;

            animActive = true;
        }
    }

    // ③ 击键节奏微脉冲物理量衰减 (水波纹扩散 / 触底阻尼下沉 / 指示条闪 / 守恒形变)
    if (_rippleAlpha > 0.01f) {
        _rippleRadius += 220.0f * dt;
        _rippleAlpha -= 2.6f * dt;
        if (_rippleAlpha <= 0.0f) { _rippleAlpha = 0.0f; _rippleRadius = 0.0f; }
        animActive = true;
    }
    if (fabs(_pulseOffsetY) > 0.04f || fabs(_pulseVelY) > 0.1f) {
        float aPulseY = -620.0f * _pulseOffsetY - 42.0f * _pulseVelY;
        _pulseVelY += aPulseY * dt;
        _pulseOffsetY += _pulseVelY * dt;
        animActive = true;
    } else {
        _pulseOffsetY = 0.0f;
        _pulseVelY = 0.0f;
    }
    if (_pulseGlow > 0.01f) {
        _pulseGlow -= _pulseGlow * 9.0f * dt;
        animActive = true;
    } else {
        _pulseGlow = 0.0f;
    }
    if (fabs(_pulseScale - 1.0f) > 0.002f || fabs(_pulseVel) > 0.02f) {
        float pulseDiff = 1.0f - _pulseScale;
        float aPulse = 420.0f * pulseDiff - 32.0f * _pulseVel;
        _pulseVel += aPulse * dt;
        _pulseScale += _pulseVel * dt;
        animActive = true;
    } else {
        _pulseScale = 1.0f;
        _pulseVel = 0.0f;
    }

    // ④ 呼出弹性微升与过冲动力学 (根据预设方案)
    bool popMoving = false;
    if (g_animPreset == AnimPreset::Jelly) {
        if (fabs(_popOffsetY) > 0.08f || fabs(_popVelY) > 0.5f) {
            float accY = -280.0f * _popOffsetY - 18.0f * _popVelY;
            _popVelY += accY * dt;
            _popOffsetY += _popVelY * dt;
            animActive = true;
            popMoving = true;
        } else {
            _popOffsetY = 0.0f;
            _popVelY = 0.0f;
        }
    } else if (g_animPreset == AnimPreset::Tactile) {
        if (fabs(_popOffsetY) > 0.08f || fabs(_popVelY) > 0.5f) {
            float accY = -720.0f * _popOffsetY - 56.0f * _popVelY;
            _popVelY += accY * dt;
            _popOffsetY += _popVelY * dt;
            animActive = true;
            popMoving = true;
        } else {
            _popOffsetY = 0.0f;
            _popVelY = 0.0f;
        }
    } else if (g_animPreset == AnimPreset::CyberWarp) {
        if (fabs(_popOffsetY) > 0.08f) {
            _popOffsetY *= expf(-20.0f * dt);
            animActive = true;
            popMoving = true;
        } else {
            _popOffsetY = 0.0f;
        }
        if (fabs(_popScale - 1.0f) > 0.005f) {
            _popScale += (1.0f - _popScale) * (1.0f - expf(-18.0f * dt));
            animActive = true;
        } else {
            _popScale = 1.0f;
        }
    } else { // ZenBreeze
        if (fabs(_popOffsetY) > 0.08f) {
            _popOffsetY *= expf(-10.0f * dt);
            animActive = true;
            popMoving = true;
        } else {
            _popOffsetY = 0.0f;
        }
    }

    // ⑤ 鼠标悬停透明度平滑过渡
    if (fabs(_targetHoverAlpha - _hoverAlpha) > 0.02f) {
        _hoverAlpha += (_targetHoverAlpha - _hoverAlpha) * (1.0f - expf(-28.0f * dt));
        animActive = true;
    } else {
        _hoverAlpha = _targetHoverAlpha;
    }

    // ⑥ 呼出淡入 (Alpha -> 255.0f)
    if (_alpha < _targetAlpha) {
        float diff = _targetAlpha - _alpha;
        if (diff < 1.5f) {
            _alpha = _targetAlpha;
        } else {
            _alpha += diff * (1.0f - expf(-36.0f * dt));
            animActive = true;
        }
        SetLayeredWindowAttributes(_hwnd, 0, (BYTE)(_alpha + 0.5f), LWA_ALPHA);
    }

    // ⑦ 窗口尺寸与垂直弹性位置联动 (解决之前只在改变大小时才调 SetWindowPos 的 Bug)
    bool sizeChanged = false;
    if (_animW > 0.0f && _targetW > 0.0f) {
        float dw = _targetW - _animW;
        if (fabs(dw) < 0.5f && fabs(_widthVel) < 1.0f) {
            _animW = _targetW;
            _widthVel = 0.0f;
        } else {
            float aw = 380.0f * dw - 36.0f * _widthVel;
            _widthVel += aw * dt;
            _animW += _widthVel * dt;
            animActive = true;
            sizeChanged = true;
        }
    }
    if (_animH > 0.0f && _targetH > 0.0f) {
        float dh = _targetH - _animH;
        if (fabs(dh) < 0.5f && fabs(_heightVel) < 1.0f) {
            _animH = _targetH;
            _heightVel = 0.0f;
        } else {
            float ah = 380.0f * dh - 36.0f * _heightVel;
            _heightVel += ah * dt;
            _animH += _heightVel * dt;
            animActive = true;
            sizeChanged = true;
        }
    }
    if (sizeChanged || popMoving) {
        int winY = (int)(_layout.y + _popOffsetY + 0.5f);
        RECT work;
        CandWorkAreaForPoint(_layout.x, _layout.y, &work);
        int curH = (_animH > 0.0f ? (int)(_animH + 0.5f) : _layout.h);
        if (winY + curH > work.bottom) winY = work.bottom - curH;
        if (winY < work.top) winY = work.top;
        SetWindowPos(_hwnd, HWND_TOPMOST, _layout.x, winY,
                     (_animW > 0.0f ? (int)(_animW + 0.5f) : _layout.w),
                     curH,
                     SWP_NOACTIVATE | SWP_NOZORDER);
    }

    // ⑧ 翻页视差冲击衰减
    // 8.1 多米诺级联视差
    for (int i = 0; i < 7; ++i) {
        if (fabs(_itemOffsets[i]) > 0.2f) {
            _itemOffsets[i] *= expf(-(22.0f + i * 2.5f) * dt);
            animActive = true;
        } else {
            _itemOffsets[i] = 0.0f;
        }
    }
    // 8.2 惯性拉伸与整页微滑
    if (fabs(_pageStretchW) > 0.2f) {
        _pageStretchW *= expf(-26.0f * dt);
        animActive = true;
    } else {
        _pageStretchW = 0.0f;
    }
    if (fabs(_pageSlideOffset) > 0.2f) {
        _pageSlideOffset *= expf(-26.0f * dt);
        animActive = true;
    } else {
        _pageSlideOffset = 0.0f;
    }
    if (fabs(_pageScale - 1.0f) > 0.005f) {
        _pageScale += (1.0f - _pageScale) * (1.0f - expf(-22.0f * dt));
        animActive = true;
    } else {
        _pageScale = 1.0f;
    }

    // ⑨ 殿堂级专属动效物理推进与衰减 (各旗舰预设专属)
    if (_beamProgress >= 0.0f) {
        _beamProgress += 2.0f * dt;
        if (_beamProgress > 1.0f) _beamProgress = -1.0f;
        animActive = true;
    }
    if (_spotlightFocus > 0.01f) {
        _spotlightFocus -= _spotlightFocus * 8.0f * dt;
        if (_spotlightFocus < 0.01f) _spotlightFocus = 0.0f;
        animActive = true;
    }

    // ⑨ 持久常驻动效推进与击键能量叠加衰减 (Living Ambient & Keystroke Surge)
    _ambientAngle = fmodf(_ambientAngle + (70.0f + _surgeSpeed) * dt, 360.0f);
    if (_surgeSpeed > 0.1f) {
        _surgeSpeed -= _surgeSpeed * 9.0f * dt;
        if (_surgeSpeed < 0.1f) _surgeSpeed = 0.0f;
        animActive = true;
    }
    _ambientPhase = fmodf(_ambientPhase + 1.8f * dt, 6.2831853f);
    _shimmerX += 0.65f * dt;
    if (_shimmerX > 2.5f) _shimmerX = 0.0f;

    // 只要候选窗可见且开启了动效，保持常驻流光定时器平滑运转
    if (g_animEnabled && _hwnd != nullptr && IsWindowVisible(_hwnd)) {
        animActive = true;
    }

    // 触发重绘（内存双缓冲）
    InvalidateRect(_hwnd, nullptr, FALSE);
    UpdateWindow(_hwnd);

    // 动效完全收敛后立即销毁定时器，待机 0% CPU 占用
    if (!animActive) {
        KillTimer(_hwnd, IDT_ANIM);
        _timerRunning = false;
    }
}

static void GetRoundedRectPerimeterPoint(float x, float y, float w, float h, float rad, float dist, float totalL, float* outX, float* outY)
{
    while (dist < 0.0f) dist += totalL;
    while (dist >= totalL) dist -= totalL;

    float strW = w - 2.0f * rad;
    float strH = h - 2.0f * rad;
    float arcL = 1.5707963f * rad;

    if (dist < strW) {
        *outX = x + rad + dist;
        *outY = y;
        return;
    }
    dist -= strW;

    if (dist < arcL) {
        float angle = -1.5707963f + (dist / arcL) * 1.5707963f;
        *outX = x + w - rad + rad * cosf(angle);
        *outY = y + rad + rad * sinf(angle);
        return;
    }
    dist -= arcL;

    if (dist < strH) {
        *outX = x + w;
        *outY = y + rad + dist;
        return;
    }
    dist -= strH;

    if (dist < arcL) {
        float angle = 0.0f + (dist / arcL) * 1.5707963f;
        *outX = x + w - rad + rad * cosf(angle);
        *outY = y + h - rad + rad * sinf(angle);
        return;
    }
    dist -= arcL;

    if (dist < strW) {
        *outX = x + w - rad - dist;
        *outY = y + h;
        return;
    }
    dist -= strW;

    if (dist < arcL) {
        float angle = 1.5707963f + (dist / arcL) * 1.5707963f;
        *outX = x + rad + rad * cosf(angle);
        *outY = y + h - rad + rad * sinf(angle);
        return;
    }
    dist -= arcL;

    if (dist < strH) {
        *outX = x;
        *outY = y + h - rad - dist;
        return;
    }
    dist -= strH;

    float angle = 3.1415926f + (dist / arcL) * 1.5707963f;
    *outX = x + rad + rad * cosf(angle);
    *outY = y + rad + rad * sinf(angle);
}

static void DrawBorderBeam(Gdiplus::Graphics& g, float x, float y, float w, float h, float rad,
                           float angleDeg, Gdiplus::Color headClr, Gdiplus::Color tailClr, float beamLen)
{
    float strW = w - 2.0f * rad;
    float strH = h - 2.0f * rad;
    float totalL = 2.0f * (strW + strH) + 6.2831853f * rad;
    if (totalL <= 10.0f) return;

    float headDist = fmodf(angleDeg, 360.0f) / 360.0f * totalL;
    const int kSteps = 16;
    float stepDist = beamLen / (float)kSteps;

    // 外层微弥散光晕 (Bloom pass)
    for (int i = 0; i < kSteps; ++i) {
        float d0 = headDist - (float)(i + 1) * stepDist;
        float d1 = headDist - (float)i * stepDist;
        float x0, y0, x1, y1;
        GetRoundedRectPerimeterPoint(x, y, w, h, rad, d0, totalL, &x0, &y0);
        GetRoundedRectPerimeterPoint(x, y, w, h, rad, d1, totalL, &x1, &y1);

        float t = (float)(kSteps - i) / (float)kSteps;
        BYTE a = (BYTE)(t * t * 95.0f);
        Gdiplus::Pen bloomPen(Gdiplus::Color(a, headClr.GetR(), headClr.GetG(), headClr.GetB()), 4.8f);
        g.DrawLine(&bloomPen, x0, y0, x1, y1);
    }

    // 核心高能光斑 (Core beam pass)
    for (int i = 0; i < kSteps; ++i) {
        float d0 = headDist - (float)(i + 1) * stepDist;
        float d1 = headDist - (float)i * stepDist;
        float x0, y0, x1, y1;
        GetRoundedRectPerimeterPoint(x, y, w, h, rad, d0, totalL, &x0, &y0);
        GetRoundedRectPerimeterPoint(x, y, w, h, rad, d1, totalL, &x1, &y1);

        float t = (float)(kSteps - i) / (float)kSteps;
        BYTE r = (BYTE)(tailClr.GetR() + (headClr.GetR() - tailClr.GetR()) * t);
        BYTE gc = (BYTE)(tailClr.GetG() + (headClr.GetG() - tailClr.GetG()) * t);
        BYTE b = (BYTE)(tailClr.GetB() + (headClr.GetB() - tailClr.GetB()) * t);
        BYTE a = (BYTE)(t * 245.0f);
        float pw = 1.3f + 1.5f * t;
        Gdiplus::Pen corePen(Gdiplus::Color(a, r, gc, b), pw);
        g.DrawLine(&corePen, x0, y0, x1, y1);
    }
}

// 翻页微胶囊矢量化抗锯齿绘制 (彻底消灭所有字体缺失导致的 [?][?] 乱码方块)
static void DrawArrowPill(Gdiplus::Graphics& g, float x, float y, float w, float h,
                          const CandSpec& spec, const StyleTheme& theme)
{
    float rad = 6.0f;
    // 1. 翻页药丸底衬 (半透明圆角矩形)
    Gdiplus::Color bgClr(GetRValue(theme.arrowPillBg), GetGValue(theme.arrowPillBg), GetBValue(theme.arrowPillBg));
    Gdiplus::Color borderClr(GetRValue(theme.arrowPillBorder), GetGValue(theme.arrowPillBorder), GetBValue(theme.arrowPillBorder));
    GdiplusDrawRoundRect(g, x, y, w, h, rad, bgClr, borderClr, 1.0f);

    float centerY = y + h * 0.5f;

    // 2. 左箭头 ◀ 矢量等腰三角形 (指向左侧)
    {
        bool canPrev = (spec.page > 1);
        COLORREF c = canPrev ? theme.arrowActive : theme.arrowInactive;
        Gdiplus::Color clr(canPrev ? 240 : 90, GetRValue(c), GetGValue(c), GetBValue(c));
        Gdiplus::SolidBrush br(clr);

        float tipX = x + 10.0f;
        float baseH = 8.0f;
        float baseW = 5.0f;
        Gdiplus::PointF pts[3] = {
            Gdiplus::PointF(tipX, centerY),
            Gdiplus::PointF(tipX + baseW, centerY - baseH * 0.5f),
            Gdiplus::PointF(tipX + baseW, centerY + baseH * 0.5f)
        };
        g.FillPolygon(&br, pts, 3);
    }

    // 3. 右箭头 ▶ 矢量等腰三角形 (指向右侧)
    {
        bool canNext = (spec.page < spec.pages);
        COLORREF c = canNext ? theme.arrowActive : theme.arrowInactive;
        Gdiplus::Color clr(canNext ? 240 : 90, GetRValue(c), GetGValue(c), GetBValue(c));
        Gdiplus::SolidBrush br(clr);

        float tipX = x + w - 10.0f;
        float baseH = 8.0f;
        float baseW = 5.0f;
        Gdiplus::PointF pts[3] = {
            Gdiplus::PointF(tipX, centerY),
            Gdiplus::PointF(tipX - baseW, centerY - baseH * 0.5f),
            Gdiplus::PointF(tipX - baseW, centerY + baseH * 0.5f)
        };
        g.FillPolygon(&br, pts, 3);
    }
}

bool IsSystemDarkMode()
{
    DWORD val = 1;
    DWORD sz = sizeof(val);
    LSTATUS st = RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &val, &sz);
    if (st == ERROR_SUCCESS) {
        return (val == 0);
    }
    return false;
}

bool IsDarkModeActive()
{
    if (g_themeMode == ThemeMode::Light) return false;
    if (g_themeMode == ThemeMode::Dark) return true;
    return IsSystemDarkMode();
}

static void DrawActiveItemCapsule(Gdiplus::Graphics& g, float x, float y, float w, float h,
                                  UIStyle style, bool dark, const StyleTheme& theme, float pulseOffsetY)
{
    float capLeft = x;
    float capTop = y + pulseOffsetY;
    float capW = w;
    float capH = h;
    float capRad = (style == UIStyle::LiquidGlass) ? 8.0f : ((style == UIStyle::NeoBrutalism) ? 4.0f : 6.0f);

    switch (style) {
    case UIStyle::BorderBeam:
        if (dark) {
            Gdiplus::Color gCapBg(51, 56, 189, 248);
            GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, capRad, gCapBg, Gdiplus::Color(0,0,0,0), 0.0f);
        } else {
            Gdiplus::Color gCapBg(255, 219, 234, 254);
            Gdiplus::Color gCapBorder(255, 37, 99, 235);
            GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, capRad, gCapBg, gCapBorder, 1.0f);
        }
        break;

    case UIStyle::Raycast:
        if (dark) {
            Gdiplus::Color gCapBg(31, 255, 255, 255);
            GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, capRad, gCapBg, Gdiplus::Color(0,0,0,0), 0.0f);
            COLORREF barClr = RGB(244, 63, 94);
            Gdiplus::SolidBrush brBar(Gdiplus::Color(255, GetRValue(barClr), GetGValue(barClr), GetBValue(barClr)));
            g.FillRectangle(&brBar, capLeft, capTop + 2.0f, 2.5f, capH - 4.0f);
        } else {
            Gdiplus::Color gCapBg(255, 226, 232, 240);
            GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, capRad, gCapBg, Gdiplus::Color(0,0,0,0), 0.0f);
            COLORREF barClr = RGB(225, 29, 72);
            Gdiplus::SolidBrush brBar(Gdiplus::Color(255, GetRValue(barClr), GetGValue(barClr), GetBValue(barClr)));
            g.FillRectangle(&brBar, capLeft, capTop + 2.0f, 2.5f, capH - 4.0f);
        }
        break;

    case UIStyle::Linear:
        if (dark) {
            Gdiplus::Color gCapBg(64, 94, 106, 210);
            Gdiplus::Color gCapBorder(255, 99, 102, 241);
            GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, capRad, gCapBg, gCapBorder, 1.0f);
        } else {
            Gdiplus::Color gCapBg(255, 224, 231, 255);
            Gdiplus::Color gCapBorder(255, 79, 70, 229);
            GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, capRad, gCapBg, gCapBorder, 1.0f);
        }
        break;

    case UIStyle::Spotlight:
        {
            float spotX = capLeft + capW * 0.5f;
            float spotY = capTop + capH * 0.5f;
            float spotR = capW * 1.2f;
            Gdiplus::GraphicsPath pSpot;
            pSpot.AddEllipse(spotX - spotR, spotY - spotR * 0.6f, spotR * 2.0f, spotR * 1.2f);
            Gdiplus::PathGradientBrush pgb(&pSpot);
            pgb.SetCenterColor(Gdiplus::Color(dark ? 80 : 50, 56, 189, 248));
            Gdiplus::Color surround(0, 56, 189, 248);
            int count = 1;
            pgb.SetSurroundColors(&surround, &count);
            g.FillPath(&pgb, &pSpot);

            if (dark) {
                Gdiplus::Color gCapBg(38, 56, 189, 248);
                Gdiplus::Color gCapBorder(255, 2, 132, 199);
                GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, capRad, gCapBg, gCapBorder, 1.0f);
            } else {
                Gdiplus::Color gCapBg(255, 224, 242, 254);
                Gdiplus::Color gCapBorder(255, 2, 132, 199);
                GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, capRad, gCapBg, gCapBorder, 1.0f);
            }
        }
        break;

    case UIStyle::Aura:
        if (dark) {
            Gdiplus::Color gCapBg(64, 236, 72, 153);
            Gdiplus::Color gCapBorder(255, 236, 72, 153);
            GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, capRad, gCapBg, gCapBorder, 1.0f);
        } else {
            Gdiplus::Color gCapBg(255, 252, 231, 243);
            Gdiplus::Color gCapBorder(255, 219, 39, 119);
            GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, capRad, gCapBg, gCapBorder, 1.0f);
        }
        break;

    case UIStyle::Fluent:
        {
            Gdiplus::Color gCapBg = dark ? Gdiplus::Color(26, 255, 255, 255) : Gdiplus::Color(255, 236, 239, 244);
            GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, capRad, gCapBg, Gdiplus::Color(0,0,0,0), 0.0f);
            COLORREF barClr = dark ? RGB(0, 120, 212) : RGB(0, 103, 192);
            Gdiplus::SolidBrush brBar(Gdiplus::Color(255, GetRValue(barClr), GetGValue(barClr), GetBValue(barClr)));
            g.FillRectangle(&brBar, capLeft, capTop + 2.0f, 3.0f, capH - 4.0f);
        }
        break;

    case UIStyle::LiquidGlass:
        {
            Gdiplus::Color c1(255, 0, 122, 255);
            Gdiplus::Color c2(255, 0, 81, 168);
            GdiplusDrawRoundRectGrad(g, capLeft, capTop, capW, capH, 8.0f, c1, c2, Gdiplus::Color(0,0,0,0), 0.0f);
        }
        break;

    case UIStyle::NeoBrutalism:
        {
            Gdiplus::Color gYellow(255, 255, 230, 0);
            Gdiplus::Color gBorder = dark ? Gdiplus::Color(255, 255, 255, 255) : Gdiplus::Color(255, 17, 17, 17);
            GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, 4.0f, gYellow, gBorder, 1.0f);
        }
        break;

    case UIStyle::RetroCRT:
        {
            Gdiplus::Color gGreen(255, 0, 255, 102);
            GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, 3.0f, gGreen, Gdiplus::Color(0,0,0,0), 0.0f);
        }
        break;

    case UIStyle::Muji:
        {
            if (dark) {
                Gdiplus::Color gCapBg(64, 200, 75, 49);
                GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, capRad, gCapBg, Gdiplus::Color(0,0,0,0), 0.0f);
            } else {
                Gdiplus::Color gCapBg(255, 236, 232, 222);
                GdiplusDrawRoundRect(g, capLeft, capTop, capW, capH, capRad, gCapBg, Gdiplus::Color(0,0,0,0), 0.0f);
            }
            Gdiplus::SolidBrush brInk(Gdiplus::Color(255, 200, 75, 49));
            g.FillRectangle(&brInk, capLeft + 4.0f, capTop + capH - 2.5f, capW - 8.0f, 2.0f);
        }
        break;

    }
}

void CandidateWindow::_Paint()
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(_hwnd, &ps);

    RECT rc;
    GetClientRect(_hwnd, &rc);
    int w = rc.right;
    int h = rc.bottom;
    if (w <= 0 || h <= 0) { EndPaint(_hwnd, &ps); return; }

    // 启用内存双缓冲（Double Buffering）：彻底杜绝高刷屏幕下的任何闪烁与撕裂
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

    bool dark = IsDarkModeActive();
    StyleTheme theme = GetStyleTheme(g_uiStyle, dark);

    // 0. 安全预填充整块双缓冲画布为主题背景色
    HBRUSH bgBrush = CreateSolidBrush(theme.bg);
    FillRect(memDC, &rc, bgBrush);
    DeleteObject(bgBrush);

    // GDI+ 亚像素抗锯齿引擎介入 (平滑贝塞尔圆角与微光)
    EnsureGdiplus();
    Gdiplus::Graphics g(memDC);
    g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);

    // 2. 窗口底色与边框圆角 (纯净平滑圆角，消除黑狗牙)
    float rad = (float)theme.cornerRadius;
    float bw = (float)theme.borderWidth;
    float dpiScale = _layout.dpiScale > 0.0f ? _layout.dpiScale : GetCurrentDpiScaleFor(_hwnd, _layout.x, _layout.y);
    if (dpiScale < 0.5f) dpiScale = 1.0f;

    Gdiplus::Color gBg(GetRValue(theme.bg), GetGValue(theme.bg), GetBValue(theme.bg));
    Gdiplus::Color gBorder(GetRValue(theme.border), GetGValue(theme.border), GetBValue(theme.border));

    // 2. 窗口底色与边框圆角 (NeoBrutalism 潮玩硬阴影支持)
    if (g_uiStyle == UIStyle::NeoBrutalism) {
        float shOff = 4.0f * dpiScale;
        Gdiplus::Color shClr = dark ? Gdiplus::Color(255, 255, 230, 0) : Gdiplus::Color(255, 17, 17, 17);
        GdiplusDrawRoundRect(g, bw * 0.5f + shOff, bw * 0.5f + shOff, (float)w - bw - shOff, (float)h - bw - shOff, rad, shClr, shClr, 0.0f);
        GdiplusDrawRoundRect(g, bw * 0.5f, bw * 0.5f, (float)w - bw - shOff, (float)h - bw - shOff, rad, gBg, gBorder, bw);
    } else {
        GdiplusDrawRoundRect(g, bw * 0.5f, bw * 0.5f, (float)w - bw, (float)h - bw, rad, gBg, gBorder, bw);
    }

    // 3. 殿堂级持久常驻动效管线 (60fps Living Ambient Kinetics)
    if (g_animEnabled) {
        float effW = (g_uiStyle == UIStyle::NeoBrutalism) ? ((float)w - 4.0f * dpiScale) : (float)w;
        float effH = (g_uiStyle == UIStyle::NeoBrutalism) ? ((float)h - 4.0f * dpiScale) : (float)h;

        // ① BorderBeam: Magic UI 极光巡航流 (Michelle Barker Houdini 渐变流光)
        if (g_uiStyle == UIStyle::BorderBeam) {
            if (dark) {
                DrawBorderBeam(g, 1.0f, 1.0f, effW - 2.0f, effH - 2.0f, rad,
                               _ambientAngle, Gdiplus::Color(255, 255, 255, 255),
                               Gdiplus::Color(255, 56, 189, 248), 75.0f);
            } else {
                DrawBorderBeam(g, 1.0f, 1.0f, effW - 2.0f, effH - 2.0f, rad,
                               _ambientAngle, Gdiplus::Color(255, 2, 132, 199),
                               Gdiplus::Color(255, 99, 102, 241), 75.0f);
            }
        }
        // ③ Linear: 45° 晶莹冷白/电光紫微掠 Shimmer (Linear 官方暗黑标志性光波)
        else if (g_uiStyle == UIStyle::Linear) {
            if (_shimmerX <= 1.0f) {
                float shimPos = -60.0f + (effW + 120.0f) * _shimmerX;
                Gdiplus::PointF p1(shimPos - 25.0f, 0.0f);
                Gdiplus::PointF p2(shimPos + 25.0f, effH);
                Gdiplus::Color colGlow = dark ? Gdiplus::Color(45, 255, 255, 255) : Gdiplus::Color(38, 99, 102, 241);
                Gdiplus::LinearGradientBrush brShim(p1, p2, Gdiplus::Color(0, 255, 255, 255), colGlow);
                brShim.SetBlendTriangularShape(0.5f);
                g.FillRectangle(&brShim, shimPos - 30.0f, 0.0f, 60.0f, effH);
            }
        }
        // ④ Spotlight: Aceternity Moving Border 路径激光巡航
        else if (g_uiStyle == UIStyle::Spotlight) {
            DrawBorderBeam(g, 1.0f, 1.0f, effW - 2.0f, effH - 2.0f, rad,
                           _ambientAngle, dark ? Gdiplus::Color(255, 255, 255, 255) : Gdiplus::Color(255, 2, 132, 199),
                           Gdiplus::Color(255, 0, 242, 254), 50.0f);
        }
        // ⑤ Aura: Kevin Powell & Shine Border 360° 全景微光漫游
        else if (g_uiStyle == UIStyle::Aura) {
            float angRad = _ambientAngle * 3.1415926f / 180.0f;
            BYTE rGlow = (BYTE)(140 + 50 * sinf(angRad));
            BYTE gGlow = (BYTE)(130 + 55 * sinf(angRad + 2.094f));
            BYTE bGlow = (BYTE)(235 + 20 * sinf(angRad + 4.188f));
            Gdiplus::Pen penShine(Gdiplus::Color(dark ? 140 : 105, rGlow, gGlow, bGlow), 2.2f);
            Gdiplus::GraphicsPath pShine;
            float gr = rad > 2.0f ? rad : 2.0f;
            pShine.AddArc(1.0f, 1.0f, gr * 2.0f, gr * 2.0f, 180.0f, 90.0f);
            pShine.AddArc(effW - 1.0f - gr * 2.0f, 1.0f, gr * 2.0f, gr * 2.0f, 270.0f, 90.0f);
            pShine.AddArc(effW - 1.0f - gr * 2.0f, effH - 1.0f - gr * 2.0f, gr * 2.0f, gr * 2.0f, 0.0f, 90.0f);
            pShine.AddArc(1.0f, effH - 1.0f - gr * 2.0f, gr * 2.0f, gr * 2.0f, 90.0f, 90.0f);
            pShine.CloseFigure();
            g.DrawPath(&penShine, &pShine);
        }
        // ⑧ RetroCRT: CRT 点阵荧光扫描线
        else if (g_uiStyle == UIStyle::RetroCRT) {
            Gdiplus::Pen penScan(Gdiplus::Color(22, 0, 255, 102), 1.0f);
            for (float sy = 2.0f; sy < effH - 2.0f; sy += 3.0f) {
                g.DrawLine(&penScan, 2.0f, sy, effW - 2.0f, sy);
            }
        }
    }

    bool mono = (g_uiStyle == UIStyle::RetroCRT);
    float wordSize = _layout.wordSize > 0.0f ? _layout.wordSize : ((float)(GetFontH() > 0 ? GetFontH() : 25) * 0.72f * dpiScale);
    float idxSize = _layout.idxSize > 0.0f ? _layout.idxSize : (wordSize * 0.72f);
    float compSize = _layout.compSize > 0.0f ? _layout.compSize : (13.5f * dpiScale);

    Gdiplus::Font* fWord = CreateModernFont(wordSize, false, mono);
    Gdiplus::Font* fWordBold = CreateModernFont(wordSize, true, mono);
    Gdiplus::Font* fIdx = CreateModernFont(idxSize, false, mono);
    Gdiplus::Font* fComp = CreateModernFont(compSize, true, mono);

    float itemPadX = 6.0f * dpiScale;
    float itemPadY = 3.0f * dpiScale;
    int curPadY = (int)(kPaddingY * dpiScale + 0.5f);
    int slotH = _layout.slotH > 0 ? _layout.slotH : (int)(wordSize + itemPadY * 2.0f + 2.0f + 0.5f);

    // 4. 当前选项目标指示胶囊 (动效模式：平滑滑动)
    if (g_animEnabled && _animCapsuleX >= 0.0f && _animCapsuleW > 0.0f) {
        float baseW = _animCapsuleW + _stretchW;
        float baseH = (_animCapsuleH > 0.0f) ? _animCapsuleH : (float)slotH;
        float capW = baseW * _pulseScale;
        float capH = baseH * _pulseScale;
        float capLeft = _animCapsuleX - (_stretchW * 0.5f) - (capW - baseW) * 0.5f;
        float capTop = ((_animCapsuleY >= 0.0f) ? _animCapsuleY : (float)_layout.itemY) - (capH - baseH) * 0.5f;
        capTop += _pulseOffsetY;
        DrawActiveItemCapsule(g, capLeft, capTop, capW, capH, g_uiStyle, dark, theme, 0.0f);
    }

    // 5. 格式化器与拼音回显小标签 (100% 对齐 master_presets_showcase.html .cand-comp)
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
    Gdiplus::StringFormat fmtGeneric = Gdiplus::StringFormat::GenericTypographic();
    fmtGeneric.SetFormatFlags(fmtGeneric.GetFormatFlags() | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);

    int baseItemY = _layout.itemY;

    if (_layout.compW > 0 && !_spec.compose.empty()) {
        std::wstring compWstr = U8W(_spec.compose) + L"|";
        Gdiplus::Color gCompText = ToGdiplusColor(theme.compText, 255);
        Gdiplus::SolidBrush brCompText(gCompText);

        float drawCompY = (float)baseItemY + ((float)slotH - compSize) * 0.5f;
        float drawCompX = (float)_layout.compX;
        g.DrawString(compWstr.c_str(), (int)compWstr.size(), fComp,
                     Gdiplus::PointF(drawCompX, drawCompY), &fmtGeneric, &brCompText);

        // 垂直细分割线 (1px solid rgba(125, 125, 125, 0.2))
        Gdiplus::Pen pDiv(Gdiplus::Color(dark ? 51 : 40, 125, 125, 125), 1.0f);
        float divX = (float)(_layout.compX + _layout.compW);
        g.DrawLine(&pDiv, divX, (float)curPadY + 2.0f, divX, (float)(curPadY + slotH - 2.0f));
    }

    // 6. 候选项文本绘制 (100% 槽位式对齐，文字永远居中且严丝合缝包裹在卡片内)
    for (size_t i = 0; i < _spec.items.size() && i < _layout.itemX.size(); ++i) {
        float itemSlotX = (float)_layout.itemX[i];
        if (g_layoutDir == CandLayoutDir::Horizontal) {
            if (g_animPreset == AnimPreset::Jelly && i < 7) {
                itemSlotX += _itemOffsets[i];
            } else {
                itemSlotX += _pageSlideOffset;
            }
        }
        float itemSlotW = (float)_layout.itemW[i];
        float itemSlotY = (g_layoutDir == CandLayoutDir::Vertical && i < _layout.itemYList.size()) ?
                          (float)_layout.itemYList[i] : (float)_layout.itemY;
        float itemSlotH = (float)slotH;
        bool isCur = ((int)i == _spec.cur);

        // 静态模式（无动效或初次呼出）直接在槽位绘制激活卡片
        if (isCur && !g_animEnabled) {
            DrawActiveItemCapsule(g, itemSlotX, itemSlotY, itemSlotW, itemSlotH, g_uiStyle, dark, theme, 0.0f);
        }

        float currWordX = itemSlotX + itemPadX;
        if (!_spec.noIndex) {
            std::wstring idxStr = (g_uiStyle == UIStyle::RetroCRT) ?
                (L"[" + std::to_wstring(i + 1) + L"]") :
                (std::to_wstring(i + 1) + L".");
            COLORREF cIdx = isCur ? theme.selTextColor : theme.idxColor;
            Gdiplus::Color gIdxColor = ToGdiplusColor(cIdx, isCur ? 240 : 160);
            Gdiplus::SolidBrush brIdx(gIdxColor);
            float wIdx = MeasureGdiplusWidth(g, idxStr, fIdx);
            float idxDrawY = itemSlotY + (itemSlotH - idxSize) * 0.5f;
            g.DrawString(idxStr.c_str(), (int)idxStr.size(), fIdx,
                         Gdiplus::PointF(currWordX, idxDrawY), &fmtGeneric, &brIdx);
            currWordX += wIdx + 3.0f * dpiScale;
        }

        COLORREF cText = isCur ? theme.selTextColor : theme.textColor;
        Gdiplus::Color gTextColor = ToGdiplusColor(cText, 255);
        Gdiplus::SolidBrush brWord(gTextColor);
        float wordDrawY = itemSlotY + (itemSlotH - wordSize) * 0.5f;
        g.DrawString(_spec.items[i].c_str(), (int)_spec.items[i].size(), isCur ? fWordBold : fWord,
                     Gdiplus::PointF(currWordX, wordDrawY), &fmtGeneric, &brWord);
    }

    // 7. 翻页指示器 (100% 对齐 master_presets_showcase.html .cand-pager "1/3 ❯")
    if (_spec.pages > 1) {
        std::wstring pagerStr = std::to_wstring(_spec.page) + L"/" + std::to_wstring(_spec.pages) + L" ❯";
        Gdiplus::Color gPagerClr(dark ? 120 : 110, dark ? 200 : 80, dark ? 210 : 90, dark ? 220 : 100);
        Gdiplus::SolidBrush brPager(gPagerClr);
        float pagerDrawY = (float)baseItemY + ((float)slotH - idxSize) * 0.5f;
        float pagerDrawX = (float)_layout.hintX;
        g.DrawString(pagerStr.c_str(), (int)pagerStr.size(), fIdx, Gdiplus::PointF(pagerDrawX, pagerDrawY), &fmtGeneric, &brPager);
    }

    delete fWord;
    delete fWordBold;
    delete fIdx;
    delete fComp;

    // 双缓冲瞬间刷屏：零闪烁
    g.Flush();
    BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);

    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);

    EndPaint(_hwnd, &ps);
}

int CandHitTest(HDC hdc, const CandSpec& spec, const CandLayout& layout, int x, int y)
{
    if (spec.items.empty() || layout.itemX.empty()) return -1;
    (void)hdc;
    if (g_layoutDir == CandLayoutDir::Vertical) {
        if (y < 0 || y > layout.h) return -1;
        int rowH = (layout.h - kPaddingY * 2) / (int)layout.itemX.size();
        if (rowH <= 0) rowH = 1;
        for (size_t i = 0; i < layout.itemYList.size() && i < spec.items.size(); ++i) {
            int topY = layout.itemYList[i] - 5;
            int botY = topY + rowH;
            if (y >= topY && y < botY) return (int)i;
        }
    } else {
        if (y >= 0 && y <= layout.h) {
            for (size_t i = 0; i < layout.itemX.size() && i < spec.items.size(); ++i) {
                int left = layout.itemX[i];
                int w = (i < layout.itemW.size() ? layout.itemW[i] : 60);
                int right = left + w;
                if (x >= left && x <= right) return (int)i;
            }
        }
    }
    return -1;
}

void CandidateWindow::_Pick(int x, int y)
{
    if (_hwnd == nullptr || _spec.items.empty()) return;
    HDC hdc = GetDC(_hwnd);
    if (hdc == nullptr) return;
    int idx = CandHitTest(hdc, _spec, _layout, x, y);
    ReleaseDC(_hwnd, hdc);
    if (idx >= 0) {
        if (onPick) onPick(idx);
    }
}

static std::wstring EscapeJson(const std::wstring& s) {
    std::wstring out;
    for (wchar_t c : s) {
        if (c == L'\\') out += L"\\\\";
        else if (c == L'\"') out += L"\\\"";
        else if (c == L'\n') out += L"\\n";
        else if (c == L'\r') out += L"\\r";
        else if (c == L'\t') out += L"\\t";
        else out += c;
    }
    return out;
}
static std::wstring EscapeJson(const std::string& s) {
    std::wstring ws;
    for (char c : s) ws += (wchar_t)(unsigned char)c;
    return EscapeJson(ws);
}

static std::wstring WebUIMutexName() {
    wchar_t deskName[64] = { 0 };
    HDESK hCurDesk = GetThreadDesktop(GetCurrentThreadId());
    if (hCurDesk) {
        GetUserObjectInformationW(hCurDesk, UOI_NAME, deskName, sizeof(deskName), nullptr);
    }
    return L"MMfreeWebUI_Mutex_" + std::wstring(deskName);
}

static bool WebUIStartingOrAlive() {
    HANDLE existing = OpenMutexW(SYNCHRONIZE, FALSE, WebUIMutexName().c_str());
    if (!existing) return false;
    CloseHandle(existing);
    return true;
}

bool CandidateWindow::_SendWebUIShow(HWND hWebUI, const RECT& caret)
{
    if (hWebUI == nullptr || _spec.items.empty()) return false;
    bool isDark = IsDarkModeActive();
    std::wstring jsonState = L"{";
    jsonState += L"\"session\":" + std::to_wstring(_session) + L",";
    jsonState += L"\"undoAvailable\":" + std::wstring(_spec.undoAvailable ? L"true" : L"false") + L",";
    jsonState += L"\"undoToken\":" + std::to_wstring(_spec.undoToken) + L",";
    jsonState += L"\"undoResult\":\"" + EscapeJson(_spec.undoResult) + L"\",";
    jsonState += L"\"comp\":\"" + EscapeJson(_spec.compose) + L"\",";
    jsonState += L"\"items\":[";
    for (size_t i = 0; i < _spec.items.size() && (int)i < kCandPerPage; ++i) {
        if (i > 0) jsonState += L",";
        jsonState += L"\"" + EscapeJson(_spec.items[i]) + L"\"";
    }
    jsonState += L"],";
    jsonState += L"\"cur\":" + std::to_wstring(_spec.cur) + L",";
    jsonState += L"\"page\":" + std::to_wstring(_spec.page - 1) + L",";
    jsonState += L"\"pages\":" + std::to_wstring(_spec.pages) + L",";
    jsonState += L"\"style\":" + std::to_wstring((int)g_uiStyle) + L",";
    jsonState += L"\"dark\":" + std::wstring(isDark ? L"true" : L"false") + L",";
    jsonState += L"\"theme\":" + std::to_wstring((int)g_themeMode) + L",";
    jsonState += L"\"systemDark\":" + std::wstring(IsSystemDarkMode() ? L"true" : L"false") + L",";
    jsonState += L"\"anim\":" + std::wstring(g_animEnabled ? L"true" : L"false") + L","; jsonState += L"\"fontSize\":" + std::to_wstring(GetFontH()) + L",";
    jsonState += L"\"caretTop\":" + std::to_wstring(caret.top) + L",";
    jsonState += L"\"noIndex\":" + std::wstring(_spec.noIndex ? L"true" : L"false") + L",";
    jsonState += L"\"clipboard\":" + std::wstring(_spec.clipboard ? L"true" : L"false") + L",";
    jsonState += L"\"clipboardEmpty\":" + std::wstring(_spec.clipboardEmpty ? L"true" : L"false");
    jsonState += L"}";

    std::wstring payload = std::to_wstring(caret.left) + L"|" +
                          std::to_wstring(caret.bottom) + L"|" +
                          jsonState;

    COPYDATASTRUCT cds;
    cds.dwData = 1; // SHOW
    cds.cbData = (DWORD)((payload.size() + 1) * sizeof(wchar_t));
    cds.lpData = (void*)payload.c_str();
    DWORD_PTR sendResult = 0;
    if (!SendMessageTimeoutW(hWebUI, WM_COPYDATA, (WPARAM)_hwnd, (LPARAM)&cds,
                             SMTO_ABORTIFHUNG | SMTO_NORMAL, 200, &sendResult)) {
        return false;
    }

    if (_hwnd && IsWindow(_hwnd) && IsWindowVisible(_hwnd)) {
        ShowWindow(_hwnd, SW_HIDE);
    }
    return true;
}

void CandidateWindow::Show(HWND owner, const RECT& caret, const CandSpec& spec)
{
    if (++_session == 0) ++_session;
    _shown = true;
    if (spec.items.empty()) { Hide(); return; }

    // 毫秒级配置热重载自检：无论在哪个宿主应用中打字，设置改变瞬间热生效！
    static FILETIME s_lastIniTime = {0, 0};
    static ULONGLONG s_lastCheckTick = 0;
    ULONGLONG nowTick = GetTickCount64();
    if (nowTick - s_lastCheckTick > 250) {
        s_lastCheckTick = nowTick;
        wchar_t localApp[MAX_PATH] = { 0 };
        std::wstring iniPath = L"tip_config.ini";
        if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
            iniPath = std::wstring(localApp) + L"\\MMfreeIME\\tip_config.ini";
        }
        WIN32_FILE_ATTRIBUTE_DATA fad;
        if (GetFileAttributesExW(iniPath.c_str(), GetFileExInfoStandard, &fad)) {
            if (s_lastIniTime.dwLowDateTime == 0 && s_lastIniTime.dwHighDateTime == 0) {
                s_lastIniTime = fad.ftLastWriteTime;
            } else if (fad.ftLastWriteTime.dwLowDateTime != s_lastIniTime.dwLowDateTime ||
                fad.ftLastWriteTime.dwHighDateTime != s_lastIniTime.dwHighDateTime) {
                s_lastIniTime = fad.ftLastWriteTime;
                ReloadConfigFromIni();
                _ApplyCornerPreference();
            }
        }
    }

    _spec = spec;
    if (_spec.cur < 0 || _spec.cur >= (int)_spec.items.size()) _spec.cur = 0;

    // 优先采用 100% 毫无偏差对标 master_presets_showcase.html 的现代超清展厅 WebUI 候选窗
    HWND hWebUI = FindWindowW(L"MMfreeWebUICandClass", nullptr);
    if (!hWebUI && !WebUIStartingOrAlive()) {
        static ULONGLONG s_lastLaunch = 0;
        ULONGLONG now = GetTickCount64();
        if (now - s_lastLaunch > 3000) {
            s_lastLaunch = now;
            // 优先从 DLL 同目录启动宿主（如 C:\Program Files\NemesisIME\MMfreeWebUI.exe），其次回退 %LOCALAPPDATA%\MMfreeIME
            std::wstring modDir = ModuleDirOfCandidateWindow();
            std::wstring exe = modDir.empty() ? L"" : (modDir + L"\\MMfreeWebUI.exe");
            if (exe.empty() || GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
                wchar_t localApp[MAX_PATH] = { 0 };
                if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
                    exe = std::wstring(localApp) + L"\\MMfreeIME\\MMfreeWebUI.exe";
                }
            }
            if (exe.empty() || GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
                exe = L"MMfreeWebUI.exe";
            }
            ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, nullptr, SW_SHOWNOACTIVATE);
        }
    }

    if (hWebUI != nullptr && _SendWebUIShow(hWebUI, caret)) {
        if (_pendingWebShow && _hwnd && IsWindow(_hwnd)) {
            KillTimer(_hwnd, kTimerWebUIRetry);
        }
        _pendingWebShow = false;
        _pendingWebRetries = 0;
        return;
    }

    // MMfreeWebUI 尚未就绪（首次按键冷启动或刚拉起尚未建窗）：缓存本次显示并在 2 秒内每 80ms 自动补发，避免首键无框
    _pendingWebShow = true;
    _pendingCaret = caret;
    _pendingWebRetries = 25;
    if (_hwnd && IsWindow(_hwnd)) {
        SetTimer(_hwnd, kTimerWebUIRetry, 80, nullptr);
    }

    // 严禁显示任何老旧 GDI+ 预设！用户要求 100% 现代超清展厅 WebUI 视觉系统
    if (_hwnd && IsWindow(_hwnd) && IsWindowVisible(_hwnd)) {
        ShowWindow(_hwnd, SW_HIDE);
    }
    return;
}

void CandidateWindow::Hide()
{
    _shown = false;
    _pendingWebShow = false;
    _pendingWebRetries = 0;
    if (_hwnd && IsWindow(_hwnd)) {
        KillTimer(_hwnd, kTimerWebUIRetry);
    }
    if (++_session == 0) ++_session;
    HWND hWebUI = FindWindowW(L"MMfreeWebUICandClass", nullptr);
    if (hWebUI != nullptr) {
        COPYDATASTRUCT cds;
        cds.dwData = 2; // HIDE
        cds.cbData = 0;
        cds.lpData = nullptr;
        DWORD_PTR hideResult = 0;
        SendMessageTimeoutW(hWebUI, WM_COPYDATA, (WPARAM)_hwnd, (LPARAM)&cds,
                            SMTO_ABORTIFHUNG | SMTO_NORMAL, 150, &hideResult);
    }

    if (_hwnd != nullptr && IsWindowVisible(_hwnd)) {
        if (_timerRunning) {
            KillTimer(_hwnd, IDT_ANIM);
            _timerRunning = false;
        }
        ShowWindow(_hwnd, SW_HIDE);
        _animCapsuleX = -1.0f;
        _animCapsuleY = -1.0f;
        _animW = 0.0f;
        _animH = 0.0f;
        _pageSlideOffset = 0.0f;
        _beamProgress = -1.0f;
        _spotlightFocus = 0.0f;
        _surgeSpeed = 0.0f;
    }
}

void CandidateWindow::ScheduleIdleFlush(unsigned delayMs)
{
    // Keep the first deadline: continuous typing must not defer persistence forever.
    if (_hwnd && !_idleFlushScheduled)
        _idleFlushScheduled = SetTimer(_hwnd, 0x4D46, (std::max)(1u, delayMs), nullptr) != 0;
}

} // namespace py

#pragma once
// installer-ui.h - Mnemosyne 图形安装器 / 卸载器共享 GDI+ 视觉组件（2026-12-30 统一克制双主题版）
// 100% 对齐右键菜单 (#web-menu) 与设置中心平实色阶语言，零光晕零渐变：
//   dark == false (默认): A · 极光玉白（#F8F9FC + #4F46E5）
//   dark == true        : B · 极光静曜（#141520 + #6366F1）

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#include "approved-brand-png.h"

#pragma comment(lib, "gdiplus.lib")

namespace nemesis_ui {

struct UiPalette {
    COLORREF bg;          // 主底色
    COLORREF footBg;      // 底栏/侧栏浅分色
    COLORREF card;        // 卡片与次级按钮底色
    COLORREF cardHover;   // 次级悬停
    COLORREF cardDown;    // 次级按下
    COLORREF inputBg;     // 输入框底色
    COLORREF track;       // 进度条底轨
    COLORREF line;        // 1px 分割线与卡片细边
    COLORREF outerBorder; // 窗口外框细边
    COLORREF ink;         // 主文本
    COLORREF muted;       // 次文本
    COLORREF accent;      // 单色实心主色
    COLORREF accentHov;   // 主按钮悬停
    COLORREF accentDn;    // 主按钮按下
    COLORREF accentText;  // 强调文本
    COLORREF accentSoft;  // 淡色徽章底
    COLORREF danger;      // 卸载危险红
    COLORREF dangerHov;
    COLORREF dangerDn;
    COLORREF warnBg;      // 琥珀提示底
    COLORREF warnBd;
    COLORREF warnInk;
    COLORREF errBg;       // 失败徽章底
    COLORREF disabledBg;
};

inline const UiPalette& GetPalette(bool dark) {
    // A · 极光玉白（浅 · 默认）
    static const UiPalette kLight{
        RGB(248, 249, 252), // #F8F9FC bg
        RGB(241, 243, 249), // #F1F3F9 footBg
        RGB(236, 239, 247), // #ECEFF7 card
        RGB(227, 231, 243), // #E3E7F3 cardHover
        RGB(217, 223, 238), // #D9DFEE cardDown
        RGB(255, 255, 255), // #FFFFFF inputBg
        RGB(221, 226, 239), // #DDE2EF track
        RGB(213, 220, 233), // #D5DCE9 line
        RGB(199, 203, 227), // #C7CBE3 outerBorder
        RGB(26,  30,  46),  // #1A1E2E ink
        RGB(91,  98,  122), // #5B627A muted
        RGB(79,  70,  229), // #4F46E5 accent
        RGB(67,  56,  202), // #4338CA accentHov
        RGB(55,  48,  163), // #3730A3 accentDn
        RGB(67,  56,  202), // #4338CA accentText
        RGB(235, 238, 254), // #EBEEFE accentSoft
        RGB(220, 38,  38),  // #DC2626 danger
        RGB(185, 28,  28),  // #B91C1C dangerHov
        RGB(153, 27,  27),  // #991B1B dangerDn
        RGB(254, 249, 236), // #FEF9EC warnBg
        RGB(229, 198, 117), // #E5C675 warnBd
        RGB(122, 84,  8),   // #7A5408 warnInk
        RGB(254, 226, 226), // errBg
        RGB(239, 241, 246)  // disabledBg
    };
    // B · 极光静曜（深 · 纯哑光零光晕）
    static const UiPalette kDark{
        RGB(20,  21,  32),  // #141520 bg
        RGB(16,  17,  26),  // #10111A footBg
        RGB(28,  30,  44),  // #1C1E2C card
        RGB(36,  39,  56),  // #242738 cardHover
        RGB(44,  48,  70),  // #2C3046 cardDown
        RGB(15,  16,  25),  // #0F1019 inputBg
        RGB(38,  41,  61),  // #26293D track
        RGB(43,  46,  67),  // #2B2E43 line
        RGB(47,  51,  77),  // #2F334D outerBorder
        RGB(238, 240, 250), // #EEF0FA ink
        RGB(147, 152, 180), // #9398B4 muted
        RGB(99,  102, 241), // #6366F1 accent
        RGB(116, 119, 246), // #7477F6 accentHov
        RGB(82,  85,  220), // #5255DC accentDn
        RGB(165, 180, 252), // #A5B4FC accentText
        RGB(34,  36,  70),  // #222446 accentSoft
        RGB(220, 76,  76),  // #DC4C4C danger
        RGB(229, 93,  93),  // #E55D5D dangerHov
        RGB(194, 59,  59),  // #C23B3B dangerDn
        RGB(39,  32,  20),  // #272014 warnBg
        RGB(124, 94,  34),  // #7C5E22 warnBd
        RGB(247, 217, 131), // #F7D983 warnInk
        RGB(58,  26,  30),  // errBg
        RGB(24,  25,  37)   // disabledBg
    };
    return dark ? kDark : kLight;
}

inline bool ReadSavedDarkTheme(const std::wstring& userDataDir) {
    if (userDataDir.empty()) return false;
    std::ifstream fin(userDataDir + L"\\tip_config.ini");
    if (!fin.is_open()) return false;
    std::string line;
    while (std::getline(fin, line)) {
        if (line.rfind("ui_theme=", 0) == 0) {
            return std::atoi(line.substr(9).c_str()) == 1;
        }
    }
    return false; // 默认 A · 极光玉白
}

inline Gdiplus::Color C(COLORREF c, BYTE a = 255) {
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

inline void ApplyWindowFrame(HWND hwnd, bool dark) {
    if (!hwnd) return;
    BOOL d = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &d, sizeof(d));
    DWORD corner = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));
}

inline void EnablePerMonitorDpi() {
    HMODULE hUser = GetModuleHandleW(L"user32.dll");
    if (!hUser) return;
    using SetDpiCtxFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
    auto fn = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(hUser, "SetProcessDpiAwarenessContext"));
    if (fn) { fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); return; }
    using SetLegacyFn = BOOL(WINAPI*)();
    auto leg = reinterpret_cast<SetLegacyFn>(GetProcAddress(hUser, "SetProcessDPIAware"));
    if (leg) leg();
}

inline float GetWindowScale(HWND hwnd) {
    HMODULE hUser = GetModuleHandleW(L"user32.dll");
    if (hUser) {
        if (hwnd) {
            using GetDpiWinFn = UINT(WINAPI*)(HWND);
            auto fn = reinterpret_cast<GetDpiWinFn>(GetProcAddress(hUser, "GetDpiForWindow"));
            if (fn) { UINT d = fn(hwnd); if (d >= 96) return static_cast<float>(d) / 96.0f; }
        }
        using GetDpiSysFn = UINT(WINAPI*)();
        auto fnSys = reinterpret_cast<GetDpiSysFn>(GetProcAddress(hUser, "GetDpiForSystem"));
        if (fnSys) { UINT d = fnSys(); if (d >= 96) return static_cast<float>(d) / 96.0f; }
    }
    return 1.0f;
}

struct BrandLogoCache {
    IStream* stream = nullptr;
    Gdiplus::Bitmap* bmp = nullptr;
    void Reset() {
        delete bmp;
        bmp = nullptr;
        if (stream) {
            stream->Release();
            stream = nullptr;
        }
    }
    ~BrandLogoCache() { Reset(); }
    Gdiplus::Bitmap* Get() {
        if (bmp) return bmp;
        HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, sizeof(mnbrand::kHeaderPng));
        if (!mem) return nullptr;
        void* ptr = GlobalLock(mem);
        if (!ptr) { GlobalFree(mem); return nullptr; }
        std::memcpy(ptr, mnbrand::kHeaderPng, sizeof(mnbrand::kHeaderPng));
        GlobalUnlock(mem);
        if (SUCCEEDED(CreateStreamOnHGlobal(mem, TRUE, &stream)) && stream) {
            bmp = Gdiplus::Bitmap::FromStream(stream);
        } else {
            GlobalFree(mem);
        }
        return bmp;
    }
};

inline void AddRoundPath(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    float rad = (std::min)(r, (std::min)(w, h) * 0.5f);
    float d = rad * 2.0f;
    if (d <= 0.5f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
}

inline void FillRound(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, COLORREF color, BYTE alpha = 255) {
    if (w <= 0 || h <= 0) return;
    Gdiplus::GraphicsPath p;
    AddRoundPath(p, x, y, w, h, r);
    Gdiplus::SolidBrush br(C(color, alpha));
    g.FillPath(&br, &p);
}

inline void StrokeRound(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, COLORREF color, float width = 1.0f, BYTE alpha = 255) {
    if (w <= 0 || h <= 0) return;
    Gdiplus::GraphicsPath p;
    AddRoundPath(p, x, y, w, h, r);
    Gdiplus::Pen pen(C(color, alpha), width);
    g.DrawPath(&pen, &p);
}

inline void DrawWindowBackdrop(Gdiplus::Graphics& g, float W, float H, const UiPalette& P) {
    Gdiplus::SolidBrush bgBr(C(P.bg));
    g.FillRectangle(&bgBr, 0.0f, 0.0f, W, H);
    Gdiplus::Pen framePen(C(P.outerBorder), 1.0f);
    g.DrawRectangle(&framePen, 0.5f, 0.5f, W - 1.0f, H - 1.0f);
}

inline void DrawBrandIcon(Gdiplus::Graphics& g, Gdiplus::Bitmap* bmp, float x, float y, float size) {
    if (!bmp || bmp->GetLastStatus() != Gdiplus::Ok) return;
    const auto saved = g.Save();
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    Gdiplus::ImageAttributes attrs;
    attrs.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
    const Gdiplus::PointF dest[3] = {
        Gdiplus::PointF(x, y),
        Gdiplus::PointF(x + size, y),
        Gdiplus::PointF(x, y + size)
    };
    g.DrawImage(bmp, dest, 3, 0.0f, 0.0f,
                static_cast<Gdiplus::REAL>(bmp->GetWidth()),
                static_cast<Gdiplus::REAL>(bmp->GetHeight()),
                Gdiplus::UnitPixel, &attrs);
    g.Restore(saved);
}

inline void DrawTextBox(Gdiplus::Graphics& g, const std::wstring& text, float x, float y, float w, float h,
                        float size, COLORREF color, bool bold = false,
                        Gdiplus::StringAlignment hAlign = Gdiplus::StringAlignmentNear,
                        Gdiplus::StringAlignment vAlign = Gdiplus::StringAlignmentCenter,
                        bool wrap = false) {
    Gdiplus::Font font(L"Microsoft YaHei UI", size, bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush br(C(color));
    Gdiplus::StringFormat fmt;
    fmt.SetAlignment(hAlign);
    fmt.SetLineAlignment(vAlign);
    if (!wrap) {
        fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    } else {
        fmt.SetTrimming(Gdiplus::StringTrimmingWord);
    }
    g.DrawString(text.c_str(), static_cast<INT>(text.size()), &font, Gdiplus::RectF(x, y, w, h), &fmt, &br);
}

inline void DrawCheckbox(Gdiplus::Graphics& g, float x, float y, float size, bool checked, bool hovered,
                         const UiPalette& P, bool enabled = true) {
    if (checked && enabled) {
        FillRound(g, x, y, size, size, 4.5f, hovered ? P.accentHov : P.accent);
    } else {
        FillRound(g, x, y, size, size, 4.5f, hovered ? P.cardHover : P.inputBg);
        StrokeRound(g, x + 0.5f, y + 0.5f, size - 1.0f, size - 1.0f, 4.5f, hovered ? P.accent : P.line, 1.1f);
    }
    if (checked) {
        Gdiplus::Pen ck(Gdiplus::Color(255, 255, 255, 255), 2.0f);
        ck.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
        ck.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawLine(&ck, x + size * 0.24f, y + size * 0.52f, x + size * 0.43f, y + size * 0.72f);
        g.DrawLine(&ck, x + size * 0.43f, y + size * 0.72f, x + size * 0.78f, y + size * 0.30f);
    }
}

struct HitRect {
    RECT rc{};
    int id = 0;
};

inline int HitTest(const std::vector<HitRect>& hits, POINT pt) {
    for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
        if (PtInRect(&it->rc, pt)) return it->id;
    }
    return 0;
}

inline RECT ScaleRect(float x, float y, float w, float h, float s) {
    return RECT{ static_cast<LONG>(std::lround(x * s)), static_cast<LONG>(std::lround(y * s)),
                 static_cast<LONG>(std::lround((x + w) * s)), static_cast<LONG>(std::lround((y + h) * s)) };
}

inline void DrawButton(Gdiplus::Graphics& g, std::vector<HitRect>& hits, float scale, const UiPalette& P,
                       const std::wstring& label, float x, float y, float w, float h,
                       int id, int hoverId, int pressId,
                       bool primary = false, bool danger = false, bool enabled = true, float fontSize = 13.0f,
                       bool outline = false, bool closeCap = false) {
    bool hov = enabled && (hoverId == id);
    bool dn = enabled && (pressId == id);
    COLORREF fg = enabled ? P.ink : P.muted;
    if (primary) {
        COLORREF bg = enabled ? (dn ? P.accentDn : (hov ? P.accentHov : P.accent)) : P.disabledBg;
        FillRound(g, x, y, w, h, 7.0f, bg);
        fg = enabled ? RGB(255, 255, 255) : P.muted;
    } else if (danger) {
        COLORREF bg = enabled ? (dn ? P.dangerDn : (hov ? P.dangerHov : P.danger)) : P.disabledBg;
        FillRound(g, x, y, w, h, 7.0f, bg);
        fg = enabled ? RGB(255, 255, 255) : P.muted;
    } else if (closeCap && hov) {
        FillRound(g, x, y, w, h, 7.0f, P.danger);
        fg = RGB(255, 255, 255);
    } else if (outline) {
        COLORREF bg = enabled ? (dn ? P.cardDown : (hov ? P.card : P.bg)) : P.disabledBg;
        FillRound(g, x, y, w, h, 7.0f, bg);
        StrokeRound(g, x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, 7.0f, P.line, 1.0f);
    } else {
        COLORREF bg = enabled ? (dn ? P.cardDown : (hov ? P.cardHover : P.card)) : P.disabledBg;
        FillRound(g, x, y, w, h, 7.0f, bg);
    }
    DrawTextBox(g, label, x + 6.0f, y, w - 12.0f, h, fontSize, fg, primary || danger,
                Gdiplus::StringAlignmentCenter, Gdiplus::StringAlignmentCenter);
    if (enabled && id != 0) {
        hits.push_back({ ScaleRect(x, y, w, h, scale), id });
    }
}

inline void CenterWindowOnPrimaryWorkArea(HWND hwnd, int physW, int physH) {
    RECT wa{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.left + ((wa.right - wa.left) - physW) / 2;
    int y = wa.top + ((wa.bottom - wa.top) - physH) / 2;
    SetWindowPos(hwnd, nullptr, x, y, physW, physH, SWP_NOZORDER | SWP_NOACTIVATE);
}

inline void CaptureWindowToPng(HWND hwnd, const std::wstring& outPngPath) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;
    HDC wndDc = GetDC(hwnd);
    HDC memDc = CreateCompatibleDC(wndDc);
    HBITMAP bmp = CreateCompatibleBitmap(wndDc, w, h);
    HGDIOBJ old = SelectObject(memDc, bmp);
    SendMessageW(hwnd, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(memDc), PRF_CLIENT | PRF_CHILDREN | PRF_ERASEBKGND);
    Gdiplus::Bitmap gdipBmp(bmp, nullptr);
    CLSID pngClsid{};
    UINT num = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (size > 0) {
        std::vector<BYTE> buf(size);
        auto* codecs = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
        if (Gdiplus::GetImageEncoders(num, size, codecs) == Gdiplus::Ok) {
            for (UINT i = 0; i < num; ++i) {
                if (wcscmp(codecs[i].MimeType, L"image/png") == 0) {
                    pngClsid = codecs[i].Clsid;
                    gdipBmp.Save(outPngPath.c_str(), &pngClsid, nullptr);
                    break;
                }
            }
        }
    }
    SelectObject(memDc, old);
    DeleteObject(bmp);
    DeleteDC(memDc);
    ReleaseDC(hwnd, wndDc);
}

} // namespace nemesis_ui

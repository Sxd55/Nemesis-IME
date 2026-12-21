#pragma once
// installer-ui.h - Mnemosyne 图形安装器 / 卸载器共享 GDI+ 视觉组件（Helios Obsidian edition）
// 100% 呼应审定「双泉 · 旋流双滴 × 赫利孔极光」与默认皮肤「D02 赫利孔极光液」，与设置中心视觉完全统一。

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "approved-brand-png.h"

#pragma comment(lib, "gdiplus.lib")

namespace nemesis_ui {

// Helios Obsidian 色板（深曜极光）
inline constexpr COLORREF kBg        = RGB(12, 11, 24);    // #0C0B18 主底色
inline constexpr COLORREF kCard      = RGB(21, 19, 41);    // #151329 卡片底
inline constexpr COLORREF kInputBg   = RGB(14, 13, 29);    // #0E0D1D 输入框底
inline constexpr COLORREF kSoft      = RGB(30, 27, 54);    // #1E1B36 次级按钮
inline constexpr COLORREF kSoftHover = RGB(39, 36, 71);    // #272447 次级悬停
inline constexpr COLORREF kSoftDown  = RGB(48, 43, 86);    // #302B56 次级按下
inline constexpr COLORREF kTrack     = RGB(34, 32, 63);    // #22203F 进度条轨道
inline constexpr COLORREF kBorder    = RGB(54, 48, 88);    // #363058 淡紫边框
inline constexpr COLORREF kRule      = RGB(40, 36, 68);    // #282444 分割线
inline constexpr COLORREF kInk       = RGB(243, 242, 251); // #F3F2FB 主文本
inline constexpr COLORREF kMuted     = RGB(158, 155, 192); // #9E9BC0 次文本
inline constexpr COLORREF kAccent    = RGB(139, 92, 246);  // #8B5CF6 紫罗兰主色
inline constexpr COLORREF kAccentHov = RGB(167, 139, 250); // #A78BFA
inline constexpr COLORREF kAccentDn  = RGB(99, 102, 241);  // #6366F1
inline constexpr COLORREF kSky       = RGB(56, 189, 248);  // #38BDF8 天青
inline constexpr COLORREF kSkyText   = RGB(125, 211, 252); // #7DD3FC 浅天青字
inline constexpr COLORREF kVioletTxt = RGB(196, 181, 253); // #C4B5FD 淡紫字
inline constexpr COLORREF kDanger    = RGB(217, 70, 70);   // 危险红
inline constexpr COLORREF kDangerHov = RGB(239, 83, 80);
inline constexpr COLORREF kWarnBg    = RGB(44, 33, 18);    // 深曜暖琥珀提示底
inline constexpr COLORREF kWarnBd    = RGB(176, 130, 34);
inline constexpr COLORREF kWarnInk   = RGB(253, 230, 138);
inline constexpr COLORREF kInfoBg    = RGB(24, 23, 52);    // 靛紫胶囊提示底

inline Gdiplus::Color C(COLORREF c, BYTE a = 255) {
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

inline void ApplyDarkWindowFrame(HWND hwnd) {
    if (!hwnd) return;
    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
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
    ~BrandLogoCache() { delete bmp; if (stream) stream->Release(); }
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

inline void FillRoundHelios(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, float bright = 1.0f) {
    if (w <= 0 || h <= 0) return;
    Gdiplus::GraphicsPath p;
    AddRoundPath(p, x, y, w, h, r);
    auto cb = [&](int v) { return static_cast<BYTE>((std::max)(0, (std::min)(255, static_cast<int>(v * bright)))); };
    Gdiplus::LinearGradientBrush br(Gdiplus::PointF(x, y), Gdiplus::PointF(x + w, y + h),
                                    Gdiplus::Color(255, cb(99), cb(102), cb(241)),
                                    Gdiplus::Color(255, cb(56), cb(189), cb(248)));
    Gdiplus::Color cols[3] = {
        Gdiplus::Color(255, cb(99), cb(102), cb(241)),
        Gdiplus::Color(255, cb(139), cb(92), cb(246)),
        Gdiplus::Color(255, cb(56), cb(189), cb(248))
    };
    Gdiplus::REAL pos[3] = { 0.0f, 0.56f, 1.0f };
    br.SetInterpolationColors(cols, pos, 3);
    g.FillPath(&br, &p);
    Gdiplus::Pen hi(Gdiplus::Color(70, 255, 255, 255), 1.0f);
    g.DrawLine(&hi, x + r, y + 0.8f, x + w - r, y + 0.8f);
}

inline void DrawGlowOrb(Gdiplus::Graphics& g, float cx, float cy, float r, BYTE cr, BYTE cg, BYTE cb, BYTE alpha) {
    Gdiplus::GraphicsPath path;
    path.AddEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
    Gdiplus::PathGradientBrush pgb(&path);
    pgb.SetCenterColor(Gdiplus::Color(alpha, cr, cg, cb));
    Gdiplus::Color sur[1] = { Gdiplus::Color(0, cr, cg, cb) };
    INT count = 1;
    pgb.SetSurroundColors(sur, &count);
    g.FillPath(&pgb, &path);
}

inline void DrawWindowBackdrop(Gdiplus::Graphics& g, float W, float H) {
    Gdiplus::SolidBrush bgBr(C(kBg));
    g.FillRectangle(&bgBr, 0.0f, 0.0f, W, H);
    DrawGlowOrb(g, W * 0.12f, H * 0.10f, (std::max)(180.0f, W * 0.42f), 99, 102, 241, 44);
    DrawGlowOrb(g, W * 0.90f, H * 0.90f, (std::max)(170.0f, W * 0.38f), 56, 189, 248, 30);
    DrawGlowOrb(g, W * 0.84f, H * 0.08f, (std::max)(140.0f, W * 0.28f), 139, 92, 246, 26);
    Gdiplus::Pen framePen(C(kBorder), 1.0f);
    g.DrawRectangle(&framePen, 0.5f, 0.5f, W - 1.0f, H - 1.0f);
}

inline void DrawAuroraTopEdge(Gdiplus::Graphics& g, float W, float height = 2.0f) {
    Gdiplus::LinearGradientBrush br(Gdiplus::PointF(0.0f, 0.0f), Gdiplus::PointF(W, 0.0f),
                                    Gdiplus::Color(40, 99, 102, 241),
                                    Gdiplus::Color(40, 56, 189, 248));
    Gdiplus::Color cols[5] = {
        Gdiplus::Color(40, 99, 102, 241),
        Gdiplus::Color(255, 99, 102, 241),
        Gdiplus::Color(255, 139, 92, 246),
        Gdiplus::Color(255, 56, 189, 248),
        Gdiplus::Color(40, 56, 189, 248)
    };
    Gdiplus::REAL pos[5] = { 0.0f, 0.22f, 0.52f, 0.80f, 1.0f };
    br.SetInterpolationColors(cols, pos, 5);
    g.FillRectangle(&br, 0.0f, 0.0f, W, height);
}

inline void DrawTextBox(Gdiplus::Graphics& g, const std::wstring& text, float x, float y, float w, float h,
                        float size = 13.0f, COLORREF color = kInk, bool bold = false,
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

inline void DrawCheckbox(Gdiplus::Graphics& g, float x, float y, float size, bool checked, bool hovered, bool enabled = true) {
    if (checked && enabled) {
        FillRoundHelios(g, x, y, size, size, 4.5f, 1.0f);
    } else {
        FillRound(g, x, y, size, size, 4.5f, hovered ? kSoft : kInputBg);
        StrokeRound(g, x, y, size, size, 4.5f, hovered ? kAccentHov : kBorder, 1.2f);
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

inline void DrawButton(Gdiplus::Graphics& g, std::vector<HitRect>& hits, float scale,
                       const std::wstring& label, float x, float y, float w, float h,
                       int id, int hoverId, int pressId,
                       bool primary = false, bool danger = false, bool enabled = true, float fontSize = 13.5f) {
    bool hov = enabled && (hoverId == id);
    bool dn = enabled && (pressId == id);
    COLORREF fg = enabled ? kInk : RGB(112, 108, 144);
    if (primary) {
        if (enabled) FillRoundHelios(g, x, y, w, h, 9.0f, dn ? 0.86f : (hov ? 1.10f : 1.0f));
        else FillRound(g, x, y, w, h, 9.0f, RGB(34, 32, 60));
        fg = enabled ? RGB(255, 255, 255) : RGB(130, 126, 160);
    } else if (danger) {
        COLORREF bg = enabled ? (dn ? RGB(172, 46, 46) : (hov ? kDangerHov : kDanger)) : RGB(86, 42, 46);
        FillRound(g, x, y, w, h, 9.0f, bg);
        fg = RGB(255, 255, 255);
    } else {
        COLORREF bg = enabled ? (dn ? kSoftDown : (hov ? kSoftHover : kSoft)) : RGB(23, 21, 40);
        FillRound(g, x, y, w, h, 8.0f, bg);
        StrokeRound(g, x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, 8.0f, hov ? kAccent : kBorder, 1.0f);
    }
    DrawTextBox(g, label, x + 8.0f, y, w - 16.0f, h, fontSize, fg, primary || danger,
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

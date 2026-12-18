#pragma once
// installer-ui.h - Nemesis 图形安装器 / 卸载器共享 GDI+ 视觉组件
// 沿用 Nemesis 设置中心（approved-settings-native.h）的雅纸青墨色板与品牌标，保证跨界面视觉统一。

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "approved-brand-png.h"

#pragma comment(lib, "gdiplus.lib")

namespace nemesis_ui {

inline constexpr COLORREF kBg        = RGB(248, 250, 247); // 雅白底色
inline constexpr COLORREF kCard      = RGB(255, 255, 255); // 卡片白
inline constexpr COLORREF kSoft      = RGB(237, 241, 235); // 次级浅青灰
inline constexpr COLORREF kSoftHover = RGB(228, 235, 225);
inline constexpr COLORREF kSoftDown  = RGB(216, 231, 209);
inline constexpr COLORREF kBorder    = RGB(204, 215, 200);
inline constexpr COLORREF kInk       = RGB(36, 49, 40);    // 主墨色
inline constexpr COLORREF kMuted     = RGB(82, 97, 84);    // 辅助灰青
inline constexpr COLORREF kAccent    = RGB(59, 100, 52);   // 品牌主色
inline constexpr COLORREF kAccentHov = RGB(45, 81, 39);
inline constexpr COLORREF kAccentDn  = RGB(36, 66, 31);
inline constexpr COLORREF kDanger    = RGB(178, 52, 46);
inline constexpr COLORREF kDangerHov = RGB(148, 39, 34);
inline constexpr COLORREF kWarnBg    = RGB(255, 247, 224);
inline constexpr COLORREF kWarnBd    = RGB(230, 184, 76);
inline constexpr COLORREF kWarnInk   = RGB(116, 75, 12);
inline constexpr COLORREF kInfoBg    = RGB(234, 244, 231);

inline Gdiplus::Color C(COLORREF c, BYTE a = 255) {
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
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

inline void FillRound(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, COLORREF color) {
    if (w <= 0 || h <= 0) return;
    Gdiplus::GraphicsPath p;
    AddRoundPath(p, x, y, w, h, r);
    Gdiplus::SolidBrush br(C(color));
    g.FillPath(&br, &p);
}

inline void StrokeRound(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, COLORREF color, float width = 1.0f) {
    if (w <= 0 || h <= 0) return;
    Gdiplus::GraphicsPath p;
    AddRoundPath(p, x, y, w, h, r);
    Gdiplus::Pen pen(C(color), width);
    g.DrawPath(&pen, &p);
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
    COLORREF fill = checked ? (enabled ? kAccent : RGB(150, 165, 150)) : (hovered ? kSoft : kCard);
    COLORREF bd = checked ? fill : (hovered ? kAccent : kBorder);
    FillRound(g, x, y, size, size, 4.0f, fill);
    StrokeRound(g, x, y, size, size, 4.0f, bd, 1.2f);
    if (checked) {
        Gdiplus::Pen ck(C(kCard), 2.0f);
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
    COLORREF bg = kSoft;
    COLORREF fg = enabled ? kInk : RGB(145, 156, 147);
    if (primary) {
        bg = enabled ? (dn ? kAccentDn : (hov ? kAccentHov : kAccent)) : RGB(166, 180, 161);
        fg = kCard;
    } else if (danger) {
        bg = enabled ? (dn ? RGB(126, 32, 28) : (hov ? kDangerHov : kDanger)) : RGB(196, 150, 148);
        fg = kCard;
    } else {
        bg = enabled ? (dn ? kSoftDown : (hov ? kSoftHover : kSoft)) : RGB(240, 243, 239);
    }
    FillRound(g, x, y, w, h, 8.0f, bg);
    if (!primary && !danger) {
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

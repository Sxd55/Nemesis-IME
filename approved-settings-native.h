// Approved Mnemosyne settings (2026-12-30 unified restrained design language): native Win32/GDI+ view.
// Matches Right-Click UI (#web-menu) flat-tonal grammar with dual Mnemosyne Twin-Springs palettes:
//   uiTheme == 0 (default): A · 极光玉白 (Helios Porcelain, light cool white + #4F46E5)
//   uiTheme == 1          : B · 极光静曜 (Helios Matte Slate, pure matte dark #141520 + #6366F1, zero glow)
// Instant-apply UX: clicking presets, UI theme, font size, or toggles saves immediately (no "保存并应用" button).
#pragma once
#include <windows.h>
#include <objidl.h>
#include <shlobj.h>
#include <gdiplus.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "approved-settings-thumbnails.h"
#include "approved-brand-png.h"

namespace mnsettings {
enum Action {
    NavAppearance = 8000, NavTyping, NavMemory, NavUpdates,
    UiThemeLight = 8040, UiThemeDark = 8041,
    FontMinus = 8050, FontPlus, FontReset, RepoSave, AutoUpdates, CheckUpdates, OpenRelease, RepoEdit,
    InstallUpdate, CancelUpdate, SkipUpdate,
    PresetBase = 8100
};
struct Actions {
    int minimize = 0, close = 0, save = 0, fontMenu = 0, punctuation = 0, manage = 0,
        importWords = 0, exportWords = 0, clear = 0, openData = 0, diagnostic = 0,
        install = 0, uninstall = 0, refresh = 0, openInstall = 0;
};
struct Model {
    int preset = 35, font = 14, uiTheme = 0; // 0 = A 极光玉白（默认）, 1 = B 极光静曜
    bool punctuation = true, installed = false, diagnosticActive = false, automatic = false, updateBusy = false, hasRelease = false;
    bool canOneClickUpdate = false, updateDownloading = false;
    int updatePercent = 0;
    std::wstring presetName, diagnosticText, repository, updateText, version = L"", notice;
    std::wstring updateVersion, updateSizeText, updateNotes, updateProgressText;
    Actions actions;
};
struct Hit { RECT rect{}; int action = 0; };
struct View {
    int section = 0, scroll = 0, maxScroll = 0, viewportHeight = 0, hover = 0, pressed = 0, focus = 0;
    bool keyboardFocus = false;
    RECT thumb{}, viewport{}, repositoryRect{};
    std::vector<Hit> hits;
};

// 16 套保留预设（已彻底移除 27 液态光学），顺序与全称与右键菜单 (#web-menu / approved-bridge.js) 100% 一致
inline constexpr int kPresetIds[] = {35, 8, 10, 11, 17, 18, 19, 25, 26, 28, 29, 30, 31, 32, 33, 34};
inline constexpr const wchar_t* kPresetTitles[] = {
    L"赫利孔极光液 · Helios Ether",
    L"字符故障 · LetterGlitch",
    L"分形脉冲",
    L"液态玻璃 · iOS 26/27",
    L"酸性切片",
    L"波普艺术",
    L"合成波",
    L"Dot Field · 立体透镜点阵",
    L"Micro Slats · 信号微板光栅",
    L"电子墨水屏",
    L"瑞士网格",
    L"磁针场 · Magnetic Needles",
    L"有序抖动场 · Bayer Dither",
    L"水下焦散 · Caustic Pool",
    L"测绘等高线 · Topo Contour",
    L"半调印刷 · Halftone Screen"
};

struct ThemePalette {
    COLORREF surface;      // 窗口主底色
    COLORREF sidebar;      // 侧栏与底栏底色
    COLORREF tile;         // 卡片与次级按钮底色
    COLORREF tileHover;    // 悬停色
    COLORREF tileDown;     // 按下色
    COLORREF tileSelected; // 选中卡片 / 选中导航底色
    COLORREF inputBg;      // 输入框底色
    COLORREF line;         // 1px 分割线与控件细边
    COLORREF outerBorder;  // 窗口外框细边
    COLORREF ink;          // 主文字
    COLORREF muted;        // 次文字
    COLORREF accent;       // 单色实心主色 & 1px 选中边框
    COLORREF accentHover;  // 主按钮悬停
    COLORREF accentDown;   // 主按钮按下
    COLORREF accentText;   // 强调文字（「使用中」/ 版本号 / 选中导航）
    COLORREF accentSoft;   // 淡色标签底（「默认」）
    COLORREF track;        // 开关与进度条底轨
    COLORREF danger;       // 危险红 / 关闭悬停
    COLORREF dangerText;   // 失败提示文字
    COLORREF scrollThumb;  // 滚动条滑块
    COLORREF disabledBg;   // 禁用按钮底色
};

inline const ThemePalette& GetThemePalette(bool dark) {
    // A · 极光玉白（浅 · 默认）
    static const ThemePalette kLight{
        RGB(248, 249, 252), // #F8F9FC surface
        RGB(241, 243, 249), // #F1F3F9 sidebar
        RGB(236, 239, 247), // #ECEFF7 tile
        RGB(227, 231, 243), // #E3E7F3 tileHover
        RGB(217, 223, 238), // #D9DFEE tileDown
        RGB(231, 232, 251), // #E7E8FB tileSelected
        RGB(255, 255, 255), // #FFFFFF inputBg
        RGB(213, 220, 233), // #D5DCE9 line
        RGB(199, 203, 227), // #C7CBE3 outerBorder
        RGB(26,  30,  46),  // #1A1E2E ink
        RGB(91,  98,  122), // #5B627A muted
        RGB(79,  70,  229), // #4F46E5 accent
        RGB(67,  56,  202), // #4338CA accentHover
        RGB(55,  48,  163), // #3730A3 accentDown
        RGB(67,  56,  202), // #4338CA accentText
        RGB(235, 238, 254), // #EBEEFE accentSoft
        RGB(221, 226, 239), // #DDE2EF track
        RGB(220, 38,  38),  // #DC2626 danger
        RGB(185, 28,  28),  // #B91C1C dangerText
        RGB(181, 191, 212), // #B5BFD4 scrollThumb
        RGB(239, 241, 246)  // disabledBg
    };
    // B · 极光静曜（深 · 纯哑光零光晕）
    static const ThemePalette kDark{
        RGB(20,  21,  32),  // #141520 surface
        RGB(16,  17,  26),  // #10111A sidebar
        RGB(28,  30,  44),  // #1C1E2C tile
        RGB(36,  39,  56),  // #242738 tileHover
        RGB(44,  48,  70),  // #2C3046 tileDown
        RGB(35,  36,  66),  // #232442 tileSelected
        RGB(15,  16,  25),  // #0F1019 inputBg
        RGB(43,  46,  67),  // #2B2E43 line
        RGB(47,  51,  77),  // #2F334D outerBorder
        RGB(238, 240, 250), // #EEF0FA ink
        RGB(147, 152, 180), // #9398B4 muted
        RGB(99,  102, 241), // #6366F1 accent
        RGB(116, 119, 246), // #7477F6 accentHover
        RGB(82,  85,  220), // #5255DC accentDown
        RGB(165, 180, 252), // #A5B4FC accentText
        RGB(34,  36,  70),  // #222446 accentSoft
        RGB(38,  41,  61),  // #26293D track
        RGB(220, 76,  76),  // #DC4C4C danger
        RGB(248, 113, 113), // #F87171 dangerText
        RGB(63,  68,  99),  // #3F4463 scrollThumb
        RGB(24,  25,  37)   // disabledBg
    };
    return dark ? kDark : kLight;
}

inline int ReadSavedUiThemeFromIni() {
    wchar_t localApp[MAX_PATH] = { 0 };
    std::wstring iniPath = L"tip_config.ini";
    if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localApp) == S_OK) {
        iniPath = std::wstring(localApp) + L"\\MMfreeIME\\tip_config.ini";
    }
    std::ifstream fin(iniPath);
    if (!fin.is_open()) fin.open("tip_config.ini");
    if (!fin.is_open()) return 0; // 默认 A · 极光玉白
    std::string line;
    while (std::getline(fin, line)) {
        if (line.rfind("ui_theme=", 0) == 0) {
            return std::atoi(line.substr(9).c_str()) == 1 ? 1 : 0;
        }
    }
    return 0;
}

inline Gdiplus::Color C(COLORREF c, BYTE alpha = 255) {
    return Gdiplus::Color(alpha, GetRValue(c), GetGValue(c), GetBValue(c));
}

inline void BuildRoundPath(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float radius) {
    const float r = (std::min)(radius, (std::min)(w, h) / 2.f), d = r * 2.f;
    if (d <= 0.5f) { path.AddRectangle(Gdiplus::RectF(x, y, w, h)); return; }
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
}

inline void Round(Gdiplus::Graphics& g, float x, float y, float w, float h, float radius, COLORREF color, BYTE alpha = 255) {
    if (w <= 0 || h <= 0) return;
    Gdiplus::GraphicsPath path;
    BuildRoundPath(path, x, y, w, h, radius);
    Gdiplus::SolidBrush brush(C(color, alpha));
    g.FillPath(&brush, &path);
}

inline void StrokeRound(Gdiplus::Graphics& g, float x, float y, float w, float h, float radius, COLORREF color, float width = 1.f, BYTE alpha = 255) {
    if (w <= 0 || h <= 0) return;
    Gdiplus::GraphicsPath path;
    BuildRoundPath(path, x, y, w, h, radius);
    Gdiplus::Pen pen(C(color, alpha), width);
    g.DrawPath(&pen, &path);
}

inline void DrawFlatBackdrop(Gdiplus::Graphics& g, float w, float h, const ThemePalette& T) {
    g.Clear(C(T.surface));
    Gdiplus::Pen border(C(T.outerBorder), 1.f);
    g.DrawRectangle(&border, 0.5f, 0.5f, w - 1.f, h - 1.f);
}

inline void Text(Gdiplus::Graphics& g, const std::wstring& text, float x, float y, float w, float h, float size,
                 COLORREF color, bool bold = false, bool center = false, bool alignRight = false) {
    Gdiplus::Font font(L"Microsoft YaHei UI", size, bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush brush(C(color));
    Gdiplus::StringFormat format;
    format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    if (center) format.SetAlignment(Gdiplus::StringAlignmentCenter);
    else if (alignRight) format.SetAlignment(Gdiplus::StringAlignmentFar);
    g.DrawString(text.c_str(), (INT)text.size(), &font, Gdiplus::RectF(x, y, w, h), &format, &brush);
}

inline void WrapText(Gdiplus::Graphics& g, const std::wstring& text, float x, float y, float w, float h, float size,
                     COLORREF color, bool bold = false) {
    Gdiplus::Font font(L"Microsoft YaHei UI", size, bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush brush(C(color));
    Gdiplus::StringFormat format;
    format.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
    format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    g.DrawString(text.c_str(), (INT)text.size(), &font, Gdiplus::RectF(x, y, w, h), &format, &brush);
}

inline void Rule(Gdiplus::Graphics& g, float x, float y, float w, COLORREF color) {
    Gdiplus::Pen p(C(color), 1.f);
    g.DrawLine(&p, x, y, x + w, y);
}

struct Image {
    IStream* stream = nullptr;
    Gdiplus::Bitmap* bitmap = nullptr;
    ~Image() { delete bitmap; if (stream) stream->Release(); }
};
inline std::vector<std::unique_ptr<Image>>& Images() { static std::vector<std::unique_ptr<Image>> values; return values; }
inline Gdiplus::Bitmap* Asset(int id) {
    auto& images = Images();
    if (images.empty()) {
        for (const auto& png : kPngAssets) {
            auto value = std::make_unique<Image>();
            HGLOBAL bytes = GlobalAlloc(GMEM_MOVEABLE, png.size);
            if (bytes) {
                void* memory = GlobalLock(bytes);
                if (memory) {
                    memcpy(memory, png.data, png.size);
                    GlobalUnlock(bytes);
                    if (SUCCEEDED(CreateStreamOnHGlobal(bytes, TRUE, &value->stream)))
                        value->bitmap = Gdiplus::Bitmap::FromStream(value->stream);
                    else GlobalFree(bytes);
                } else GlobalFree(bytes);
            }
            images.push_back(std::move(value));
        }
    }
    for (size_t i = 0; i < sizeof(kPngAssets) / sizeof(kPngAssets[0]); ++i) {
        if (kPngAssets[i].id == id) return images[i]->bitmap;
    }
    return nullptr;
}

inline std::unique_ptr<Image>& BrandImage() { static std::unique_ptr<Image> image; return image; }
inline void BrandMark(Gdiplus::Graphics& g, float x, float y, float size) {
    auto& image = BrandImage();
    if (!image) {
        image = std::make_unique<Image>();
        HGLOBAL bytes = GlobalAlloc(GMEM_MOVEABLE, sizeof(mnbrand::kHeaderPng));
        if (bytes) {
            void* memory = GlobalLock(bytes);
            if (memory) {
                memcpy(memory, mnbrand::kHeaderPng, sizeof(mnbrand::kHeaderPng));
                GlobalUnlock(bytes);
                if (SUCCEEDED(CreateStreamOnHGlobal(bytes, TRUE, &image->stream)))
                    image->bitmap = Gdiplus::Bitmap::FromStream(image->stream);
                else GlobalFree(bytes);
            } else GlobalFree(bytes);
        }
    }
    if (image->bitmap && image->bitmap->GetLastStatus() == Gdiplus::Ok) {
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
        g.DrawImage(image->bitmap, dest, 3, 0.f, 0.f,
                    static_cast<Gdiplus::REAL>(image->bitmap->GetWidth()),
                    static_cast<Gdiplus::REAL>(image->bitmap->GetHeight()),
                    Gdiplus::UnitPixel, &attrs);
        g.Restore(saved);
    }
}
inline void ClearAssets() { Images().clear(); BrandImage().reset(); }

inline void Picture(Gdiplus::Graphics& g, int id, float x, float y, float w, float h) {
    auto* image = Asset(id);
    if (!image || image->GetLastStatus() != Gdiplus::Ok) return;
    const float srcW = static_cast<float>(image->GetWidth()), srcH = static_cast<float>(image->GetHeight());
    if (srcW <= 0.f || srcH <= 0.f) return;
    const float ratio = (std::min)(w / srcW, h / srcH);
    const float dw = srcW * ratio, dh = srcH * ratio;
    const float dx = x, dy = y + (h - dh) / 2.f;

    const auto saved = g.Save();
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    if ((image->GetPixelFormat() & PixelFormatAlpha) == 0) {
        Gdiplus::GraphicsPath fallbackClip;
        BuildRoundPath(fallbackClip, dx, dy, dw, dh, (std::min)(dh * 0.24f, 8.f));
        g.SetClip(&fallbackClip, Gdiplus::CombineModeIntersect);
    }
    Gdiplus::ImageAttributes attrs;
    attrs.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
    const Gdiplus::PointF dest[3] = {
        Gdiplus::PointF(dx, dy),
        Gdiplus::PointF(dx + dw, dy),
        Gdiplus::PointF(dx, dy + dh)
    };
    g.DrawImage(image, dest, 3, 0.f, 0.f, srcW, srcH, Gdiplus::UnitPixel, &attrs);
    g.Restore(saved);
}

inline void Icon(Gdiplus::Graphics& g, int kind, float x, float y, COLORREF color) {
    Gdiplus::Pen pen(C(color), 1.4f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    if (kind == 0) {
        g.DrawRectangle(&pen, x + 2, y + 2, 16.f, 16.f);
        g.DrawLine(&pen, x + 2, y + 11, x + 18, y + 11);
        g.DrawLine(&pen, x + 11, y + 2, x + 11, y + 11);
    } else if (kind == 1) {
        g.DrawLine(&pen, x + 5, y + 2, x + 2, y + 2); g.DrawLine(&pen, x + 2, y + 2, x + 2, y + 18); g.DrawLine(&pen, x + 2, y + 18, x + 5, y + 18);
        g.DrawLine(&pen, x + 15, y + 2, x + 18, y + 2); g.DrawLine(&pen, x + 18, y + 2, x + 18, y + 18); g.DrawLine(&pen, x + 18, y + 18, x + 15, y + 18);
        g.DrawLine(&pen, x + 9, y + 6, x + 7, y + 10); g.DrawLine(&pen, x + 7, y + 10, x + 9, y + 14);
        g.DrawLine(&pen, x + 12, y + 6, x + 14, y + 10); g.DrawLine(&pen, x + 14, y + 10, x + 12, y + 14);
    } else if (kind == 2) {
        g.DrawRectangle(&pen, x + 2, y + 2, 16.f, 16.f);
        g.DrawLine(&pen, x + 6, y + 2, x + 6, y + 18);
        g.DrawLine(&pen, x + 10, y + 7, x + 15, y + 7);
        g.DrawLine(&pen, x + 10, y + 12, x + 15, y + 12);
    } else {
        g.DrawArc(&pen, x + 3, y + 3, 14.f, 14.f, 205.f, 260.f);
        g.DrawLine(&pen, x + 2, y + 3, x + 2, y + 8);
        g.DrawLine(&pen, x + 2, y + 8, x + 7, y + 8);
    }
}

inline int HitTest(const View& v, POINT point) {
    for (const auto& hit : v.hits) if (PtInRect(&hit.rect, point)) return hit.action;
    return 0;
}
inline bool ChangeSection(View& v, int action) {
    if (action < NavAppearance || action > NavUpdates) return false;
    v.section = action - NavAppearance;
    v.scroll = 0;
    v.focus = action;
    return true;
}
inline int CycleFocus(View& v, bool reverse) {
    if (v.hits.empty()) return 0;
    int at = -1;
    for (size_t i = 0; i < v.hits.size(); ++i) if (v.hits[i].action == v.focus) { at = (int)i; break; }
    if (at < 0) at = reverse ? 0 : -1;
    at = (at + (reverse ? -1 : 1) + (int)v.hits.size()) % (int)v.hits.size();
    v.focus = v.hits[at].action;
    v.keyboardFocus = true;
    return v.focus;
}

inline void Render(HDC destination, int pixelWidth, int pixelHeight, float scale, const Model& m, View& v) {
    if (pixelWidth <= 0 || pixelHeight <= 0) return;
    const ThemePalette& T = GetThemePalette(m.uiTheme == 1);
    HDC dc = CreateCompatibleDC(destination);
    HBITMAP bitmap = CreateCompatibleBitmap(destination, pixelWidth, pixelHeight);
    auto old = SelectObject(dc, bitmap);
    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        g.ScaleTransform(scale, scale);
        const float w = pixelWidth / scale, h = pixelHeight / scale, head = 54.f, footer = 56.f;
        DrawFlatBackdrop(g, w, h, T);

        const bool compact = w < 640.f;
        const float side = compact ? 0.f : (w < 780.f ? 156.f : 184.f);
        const float bodyTop = head + (compact ? 56.f : 0.f), bodyBottom = h - footer;
        const float left = side + (compact ? 20.f : 26.f), right = w - 26.f, cw = right - left;
        const float visible = (std::max)(80.f, bodyBottom - bodyTop);
        v.hits.clear();
        v.repositoryRect = {};
        v.viewport = { int(side * scale), int(bodyTop * scale), pixelWidth, int(bodyBottom * scale) };
        v.viewportHeight = int(visible * scale);

        auto hit = [&](float x, float y, float width, float height, int action, bool clip = true) {
            if (!action) return;
            RECT r{ int(x * scale), int(y * scale), int((x + width) * scale), int((y + height) * scale) };
            if (clip) {
                RECT intersect{};
                if (!IntersectRect(&intersect, &r, &v.viewport)) return;
                r = intersect;
            }
            v.hits.push_back({ r, action });
        };
        // 仅在键盘 Tab 导航时显示贴合圆角的外轮廓环，鼠标点击绝不出现直角虚线框
        auto focus = [&](float x, float y, float width, float height, int action, float radius = 8.f) {
            if (v.keyboardFocus && action && v.focus == action) {
                StrokeRound(g, x - 2.f, y - 2.f, width + 4.f, height + 4.f, radius + 2.f, T.accent, 1.5f, 210);
            }
        };
        auto button = [&](const std::wstring& label, float x, float y, float width, int action,
                          bool primary = false, bool enabled = true, float height = 34.f, bool outline = false, bool closeCap = false) {
            const bool over = action == v.hover, down = action == v.pressed;
            COLORREF fg = enabled ? T.ink : T.muted;
            if (primary && enabled) {
                COLORREF bg = down ? T.accentDown : (over ? T.accentHover : T.accent);
                Round(g, x, y, width, height, 7.f, bg);
                fg = RGB(255, 255, 255);
            } else if (closeCap && over && enabled) {
                Round(g, x, y, width, height, 7.f, T.danger);
                fg = RGB(255, 255, 255);
            } else if (outline) {
                COLORREF bg = enabled ? (down ? T.tileDown : (over ? T.tile : T.surface)) : T.disabledBg;
                Round(g, x, y, width, height, 7.f, bg);
                StrokeRound(g, x + 0.5f, y + 0.5f, width - 1.f, height - 1.f, 7.f, T.line, 1.f);
            } else {
                COLORREF bg = enabled ? (down ? T.tileDown : (over ? T.tileHover : T.tile)) : T.disabledBg;
                Round(g, x, y, width, height, 7.f, bg);
            }
            Text(g, label, x + 6.f, y, width - 12.f, height, 12.f, fg, primary, true);
            if (enabled) { hit(x, y, width, height, action); focus(x, y, width, height, action, 7.f); }
        };
        auto toggleSwitch = [&](float tx, float ty, bool on, int action) {
            Round(g, tx, ty, 40.f, 22.f, 11.f, on ? T.accent : T.track);
            Round(g, tx + (on ? 21.f : 3.f), ty + 3.f, 16.f, 16.f, 8.f, RGB(255, 255, 255));
            hit(tx - 8.f, ty - 10.f, 56.f, 42.f, action);
            focus(tx, ty, 40.f, 22.f, action, 11.f);
        };

        // 顶栏（纯平克制：双泉徽标 + Mnemosyne 设置 + 最小化/关闭）
        BrandMark(g, 20.f, 15.f, 23.f);
        Text(g, L"Mnemosyne", 53.f, 0.f, 122.f, head, 17.f, T.ink, true);
        Text(g, L"设置", 174.f, 1.f, 70.f, head, 12.f, T.muted);
        button(L"−", w - 88.f, 12.f, 32.f, m.actions.minimize, false, true, 30.f, false, false);
        hit(w - 88.f, 12.f, 32.f, 30.f, m.actions.minimize, false);
        button(L"×", w - 48.f, 12.f, 32.f, m.actions.close, false, true, 30.f, false, true);
        hit(w - 48.f, 12.f, 32.f, 30.f, m.actions.close, false);
        Rule(g, 1.f, head, w - 2.f, T.line);

        const wchar_t* sections[] = { L"外观与预设", L"输入与标点", L"个人记忆", L"关于与更新" };
        if (!compact) {
            Gdiplus::SolidBrush nav(C(T.sidebar));
            g.FillRectangle(&nav, 1.f, head + 1.f, side - 1.f, h - head - footer - 1.f);
            Gdiplus::Pen divPen(C(T.line), 1.f);
            g.DrawLine(&divPen, side, head, side, h - footer);
            for (int i = 0; i < 4; ++i) {
                const float ny = head + 16.f + i * 46.f;
                const bool selected = v.section == i;
                if (selected) {
                    Round(g, 10.f, ny, side - 20.f, 39.f, 9.f, T.tileSelected);
                    StrokeRound(g, 10.5f, ny + 0.5f, side - 21.f, 38.f, 9.f, T.accent, 1.f);
                } else if (v.hover == NavAppearance + i) {
                    Round(g, 10.f, ny, side - 20.f, 39.f, 9.f, T.tile);
                }
                Icon(g, i, 21.f, ny + 9.5f, selected ? T.accentText : T.muted);
                Text(g, sections[i], 48.f, ny, side - 56.f, 39.f, 12.5f, selected ? T.accentText : T.ink, selected);
                hit(10.f, ny, side - 20.f, 39.f, NavAppearance + i, false);
                focus(10.f, ny, side - 20.f, 39.f, NavAppearance + i, 9.f);
            }
            Rule(g, 16.f, h - footer - 60.f, side - 32.f, T.line);
            Text(g, L"Mnemosyne 双泉", 18.f, h - footer - 52.f, side - 30.f, 20.f, 11.5f, T.ink, true);
            Text(g, L"点击预设与开关即刻生效", 18.f, h - footer - 32.f, side - 30.f, 20.f, 11.f, T.muted);
        } else {
            for (int i = 0; i < 4; ++i) {
                const float width = (w - 24.f) / 4.f, x = 12.f + i * width;
                const bool selected = v.section == i;
                if (selected) {
                    Round(g, x, head + 8.f, width - 4.f, 38.f, 8.f, T.tileSelected);
                    StrokeRound(g, x + 0.5f, head + 8.5f, width - 5.f, 37.f, 8.f, T.accent, 1.f);
                }
                Text(g, sections[i], x, head + 8.f, width - 4.f, 38.f, 12.f, selected ? T.accentText : T.ink, selected, true);
                hit(x, head + 8.f, width - 4.f, 38.f, NavAppearance + i, false);
                focus(x, head + 8.f, width - 4.f, 38.f, NavAppearance + i);
            }
        }

        // 滚动内容区
        const auto clipped = g.Save();
        g.SetClip(Gdiplus::RectF(side + 1.f, bodyTop + 1.f, w - side - 2.f, visible - 1.f));
        v.scroll = (std::max)(0, (std::min)(v.maxScroll, v.scroll));
        const float origin = bodyTop + 20.f - v.scroll / scale;
        float y = origin;

        Text(g, sections[(std::max)(0, (std::min)(3, v.section))], left, y, cw, 28.f, 20.f, T.ink, true);
        y += 30.f;
        const wchar_t* descriptions[] = {
            L"与右键菜单保持一致的 16 套预设与克制卡片风格；点击预设、主题或字号即刻生效。",
            L"只保留有明确作用的输入设置，点击开关立即生效。",
            L"记住确认过的选择，随时查看、撤销和纠正。",
            L"版本、更新来源与系统维护入口放在一起。"
        };
        Text(g, descriptions[v.section], left, y, cw, 24.f, 12.f, T.muted);
        y += 38.f;

        if (v.section == 0) {
            // 顶部「当前预设」预览卡（平实色阶，零光晕零渐变）
            Round(g, left, y, cw, 108.f, 12.f, T.tile);
            StrokeRound(g, left + 0.5f, y + 0.5f, cw - 1.f, 107.f, 12.f, T.line, 1.f);
            Text(g, L"当前预设", left + 16.f, y + 10.f, 64.f, 22.f, 12.f, T.muted);
            Text(g, m.presetName, left + 82.f, y + 10.f, cw - 180.f, 22.f, 13.f, T.ink, true);
            if (m.preset == 35) {
                Round(g, right - 82.f, y + 11.f, 66.f, 20.f, 5.f, T.accentSoft);
                Text(g, L"官方默认", right - 82.f, y + 11.f, 66.f, 20.f, 10.5f, T.accentText, true, true);
            }
            Picture(g, m.preset, left + 16.f, y + 40.f, cw - 32.f, 54.f);
            y += 124.f;

            // 界面主题切换行（A 极光玉白默认 / B 极光静曜深哑光，同步控制右键菜单与设置/安装/卸载/更新）
            Text(g, L"界面主题", left, y + 2.f, cw - 252.f, 22.f, 13.5f, T.ink, true);
            Text(g, L"右键菜单、设置中心与安装/卸载界面同步生效，默认极光玉白。", left, y + 26.f, cw - 252.f, 22.f, 12.f, T.muted);
            const float segW = 236.f, segH = 34.f, segX = right - segW, segY = y + 8.f;
            Round(g, segX, segY, segW, segH, 8.f, T.tile);
            StrokeRound(g, segX + 0.5f, segY + 0.5f, segW - 1.f, segH - 1.f, 8.f, T.line, 1.f);
            const float halfW = (segW - 8.f) * 0.5f;
            const bool isLight = (m.uiTheme != 1);
            // A · 极光玉白
            {
                const float bx = segX + 3.f, by = segY + 3.f, bh = segH - 6.f;
                const bool hov = (v.hover == UiThemeLight);
                if (isLight) Round(g, bx, by, halfW, bh, 6.f, T.accent);
                else if (hov) Round(g, bx, by, halfW, bh, 6.f, T.tileHover);
                Text(g, L"极光玉白（浅）", bx, by, halfW, bh, 11.5f, isLight ? RGB(255, 255, 255) : T.ink, isLight, true);
                hit(bx, by, halfW, bh, UiThemeLight);
                focus(bx, by, halfW, bh, UiThemeLight, 6.f);
            }
            // B · 极光静曜
            {
                const float bx = segX + 5.f + halfW, by = segY + 3.f, bh = segH - 6.f;
                const bool hov = (v.hover == UiThemeDark);
                if (!isLight) Round(g, bx, by, halfW, bh, 6.f, T.accent);
                else if (hov) Round(g, bx, by, halfW, bh, 6.f, T.tileHover);
                Text(g, L"极光静曜（深）", bx, by, halfW, bh, 11.5f, !isLight ? RGB(255, 255, 255) : T.ink, !isLight, true);
                hit(bx, by, halfW, bh, UiThemeDark);
                focus(bx, by, halfW, bh, UiThemeDark, 6.f);
            }
            y += 62.f;
            Rule(g, left, y, cw, T.line);
            y += 14.f;

            // 候选字号行
            Text(g, L"候选字号", left, y + 2.f, cw - 236.f, 22.f, 13.5f, T.ink, true);
            Text(g, L"全部 16 套预设均支持独立调节，点击立即应用并保留高分屏适配。", left, y + 26.f, cw - 236.f, 22.f, 12.f, T.muted);
            const float bx = right - 222.f;
            button(L"−", bx, y + 8.f, 34.f, FontMinus, false, m.font > 14, 32.f);
            button(std::to_wstring(m.font) + L" px", bx + 40.f, y + 8.f, 76.f, m.actions.fontMenu, false, true, 32.f, true);
            button(L"+", bx + 122.f, y + 8.f, 34.f, FontPlus, false, m.font < 36, 32.f);
            button(L"重置", bx + 162.f, y + 8.f, 60.f, FontReset, false, true, 32.f);
            y += 62.f;
            Rule(g, left, y, cw, T.line);
            y += 14.f;

            // 16 套预设网格（与右键菜单完全同款：平实底块 + 1px 选中框 +「使用中」+ 统一全称）
            constexpr int kPresetCount = (int)(sizeof(kPresetIds) / sizeof(kPresetIds[0]));
            Text(g, L"选择预设", left, y, cw - 190.f, 24.f, 13.5f, T.ink, true);
            Text(g, L"共 " + std::to_wstring(kPresetCount) + L" 套（点击即切）", right - 190.f, y, 190.f, 24.f, 11.5f, T.muted, false, false, true);
            y += 32.f;
            const int columns = cw >= 620.f ? 3 : 2;
            const float gap = 9.f, tileW = (cw - gap * (columns - 1)) / columns;
            for (int i = 0; i < kPresetCount; ++i) {
                const float tx = left + (i % columns) * (tileW + gap), ty = y + (i / columns) * 86.f;
                const int pid = kPresetIds[i];
                const int action = PresetBase + pid;
                const bool chosen = (m.preset == pid);
                const bool hov = (v.hover == action);
                Round(g, tx, ty, tileW, 77.f, 10.f, chosen ? T.tileSelected : (hov ? T.tileHover : T.tile));
                if (chosen) StrokeRound(g, tx + 0.5f, ty + 0.5f, tileW - 1.f, 76.f, 10.f, T.accent, 1.f);
                Picture(g, pid, tx + 10.f, ty + 8.f, tileW - 20.f, 40.f);

                // 底部名称 + 右对齐角标（默认 / 使用中；留足 GDI+ 字符边距防「使用中」被省略）
                float badgeW = 0.f;
                if (chosen) {
                    Text(g, L"使用中", tx + tileW - 60.f, ty + 51.f, 50.f, 20.f, 11.f, T.accentText, true, false, true);
                    badgeW += 48.f;
                }
                if (pid == 35) {
                    const float pillX = tx + tileW - 10.f - badgeW - 34.f;
                    Round(g, pillX, ty + 53.f, 34.f, 16.f, 4.f, T.accentSoft);
                    Text(g, L"默认", pillX, ty + 53.f, 34.f, 16.f, 10.f, T.accentText, true, true);
                    badgeW += 40.f;
                }
                Text(g, kPresetTitles[i], tx + 10.f, ty + 51.f, (std::max)(40.f, tileW - 20.f - badgeW), 20.f, 11.5f, T.ink, chosen);
                hit(tx, ty, tileW, 77.f, action);
                focus(tx, ty, tileW, 77.f, action, 10.f);
            }
            y += ((kPresetCount + columns - 1) / columns) * 86.f;
        } else if (v.section == 1) {
            Round(g, left, y, cw, 74.f, 12.f, T.tile);
            StrokeRound(g, left + 0.5f, y + 0.5f, cw - 1.f, 73.f, 12.f, T.line, 1.f);
            Text(g, L"成对标点智能匹配", left + 16.f, y + 12.f, cw - 96.f, 24.f, 13.5f, T.ink, true);
            Text(g, L"默认开启。自动补齐右符号并将光标置中，再次输入闭符时平滑越过。", left + 16.f, y + 38.f, cw - 96.f, 24.f, 12.f, T.muted);
            toggleSwitch(right - 56.f, y + 26.f, m.punctuation, m.actions.punctuation);
            y += 92.f;
            Rule(g, left, y, cw, T.line);
            y += 20.f;
            Text(g, L"在同一处继续书写", left, y, cw, 24.f, 13.5f, T.ink, true);
            y += 32.f;
            Round(g, left, y, cw, 72.f, 12.f, T.tile);
            StrokeRound(g, left + 0.5f, y + 0.5f, cw - 1.f, 71.f, 12.f, T.line, 1.f);
            Text(g, L"「 继续书写 」", left + 20.f, y, cw - 40.f, 72.f, 22.f, T.ink, true);
            y += 86.f;
            WrapText(g, L"配对、嵌套、选区包裹保留在同一功能内。全拼和标准简拼继续使用。", left, y, cw, 34.f, 12.f, T.muted);
            y += 50.f;
            Rule(g, left, y, cw, T.line);
            y += 20.f;
            Text(g, L"限时诊断", left, y, cw, 24.f, 13.5f, T.ink, true);
            y += 30.f;
            WrapText(g, L"默认关闭，仅记录事件、耗时和错误码，不记录输入原文，5 分钟后自动停止。", left, y, cw, 34.f, 12.f, T.muted);
            y += 44.f;
            button(m.diagnosticActive ? L"停止诊断" : L"开始 5 分钟诊断", left, y, 158.f, m.actions.diagnostic);
            Text(g, m.diagnosticText, left + 172.f, y, cw - 172.f, 34.f, 12.f, T.muted);
            y += 54.f;
        } else if (v.section == 2) {
            Round(g, left, y, cw, 60.f, 12.f, T.tile);
            StrokeRound(g, left + 0.5f, y + 0.5f, cw - 1.f, 59.f, 12.f, T.line, 1.f);
            WrapText(g, L"个人记忆全部留在本机。管理操作只影响个人偏好，不删除基础词库或已经输入的文字。", left + 16.f, y + 6.f, cw - 32.f, 48.f, 12.f, T.muted);
            y += 78.f;
            Text(g, L"词条与读音", left, y, cw, 24.f, 13.5f, T.ink, true);
            y += 30.f;
            WrapText(g, L"搜索词条或拼音，查看个人偏好，按读音忘记词条、切分和相关搭配记忆。其他读音和词条保持不变。", left, y, cw, 40.f, 12.f, T.muted);
            y += 52.f;
            button(L"管理个人词条", left, y, 148.f, m.actions.manage, true);
            button(L"打开数据目录", left + 158.f, y, 140.f, m.actions.openData);
            y += 56.f;
            Rule(g, left, y, cw, T.line);
            y += 20.f;
            Text(g, L"撤销上次学习", left, y, cw, 24.f, 13.5f, T.ink, true);
            y += 30.f;
            WrapText(g, L"在候选窗右键面板选择「撤销上次学习」。只撤回该次确认产生的个人记忆，保留已输入的文字。", left, y, cw, 44.f, 12.f, T.muted);
            y += 60.f;
            Rule(g, left, y, cw, T.line);
            y += 20.f;
            Text(g, L"备份与清空", left, y, cw, 24.f, 13.5f, T.ink, true);
            y += 28.f;
            WrapText(g, L"导入会合并个人词条。完整清空前自动备份解析、词条和搭配三类记忆；备份失败不开始清空。", left, y, cw, 42.f, 12.f, T.muted);
            y += 52.f;
            const float bw = (cw - 18.f) / 3.f;
            button(L"导入词表", left, y, bw, m.actions.importWords);
            button(L"导出个人词条", left + bw + 9.f, y, bw, m.actions.exportWords);
            button(L"备份并清空", left + 2.f * (bw + 9.f), y, bw, m.actions.clear, false, true, 34.f, true);
            y += 56.f;
        } else {
            Text(g, L"Mnemosyne", left, y, 180.f, 34.f, 24.f, T.ink, true);
            Text(g, L"v" + m.version, left + 178.f, y + 6.f, 180.f, 26.f, 12.5f, T.accentText, true);
            y += 38.f;
            Text(g, L"Windows 10/11 双架构中文拼音输入法  ·  双泉徽标 × 赫利孔极光", left, y, cw, 22.f, 12.f, T.muted);
            y += 36.f;
            if (m.updateDownloading) {
                Round(g, left, y, cw, 108.f, 12.f, T.tile);
                StrokeRound(g, left + 0.5f, y + 0.5f, cw - 1.f, 107.f, 12.f, T.accent, 1.f);
                Text(g, L"正在更新至 " + m.updateVersion, left + 16.f, y + 12.f, cw - 140.f, 24.f, 13.5f, T.ink, true);
                Text(g, std::to_wstring((std::max)(0, (std::min)(100, m.updatePercent))) + L"%", right - 68.f, y + 12.f, 52.f, 24.f, 13.f, T.accentText, true, false, true);
                const float barX = left + 16.f, barY = y + 44.f, barW = cw - 32.f, barH = 8.f;
                Round(g, barX, barY, barW, barH, 4.f, T.track);
                const float fw = barW * (float)(std::max)(0, (std::min)(100, m.updatePercent)) / 100.f;
                if (fw > 2.f) Round(g, barX, barY, (std::max)(8.f, fw), barH, 4.f, T.accent);
                Text(g, m.updateProgressText.empty() ? m.updateText : m.updateProgressText, left + 16.f, y + 64.f, cw - 134.f, 26.f, 12.f, T.muted);
                button(L"取消下载", right - 108.f, y + 60.f, 92.f, CancelUpdate, false, true, 34.f, true);
                y += 124.f;
            } else if (m.canOneClickUpdate) {
                const bool hasNotes = !m.updateNotes.empty();
                const float cardH = hasNotes ? 148.f : 98.f;
                Round(g, left, y, cw, cardH, 12.f, T.tile);
                StrokeRound(g, left + 0.5f, y + 0.5f, cw - 1.f, cardH - 1.f, 12.f, T.line, 1.f);
                std::wstring hdr = L"发现新版本 " + m.updateVersion;
                if (!m.updateSizeText.empty()) hdr += L"  ·  " + m.updateSizeText;
                Text(g, hdr, left + 16.f, y + 12.f, cw - 32.f, 24.f, 13.5f, T.accentText, true);
                if (hasNotes) {
                    Gdiplus::Font nf(L"Microsoft YaHei UI", 12.f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
                    Gdiplus::SolidBrush nb(C(T.ink));
                    Gdiplus::StringFormat nfmt;
                    nfmt.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
                    g.DrawString(m.updateNotes.c_str(), (INT)m.updateNotes.size(), &nf, Gdiplus::RectF(left + 16.f, y + 40.f, cw - 32.f, 52.f), &nfmt, &nb);
                } else {
                    Text(g, L"点击「立即更新」将自动下载安装包、校验 SHA256 并无缝覆盖升级。", left + 16.f, y + 38.f, cw - 32.f, 22.f, 12.f, T.ink);
                }
                const float btnY = y + cardH - 46.f;
                button(L"立即更新", left + 16.f, btnY, 126.f, InstallUpdate, true, true, 34.f);
                button(L"打开发布页", left + 150.f, btnY, 110.f, OpenRelease, false, true, 34.f, true);
                button(L"跳过此版本", left + 268.f, btnY, 102.f, SkipUpdate, false, true, 34.f, true);
                y += cardH + 16.f;
            }
            Text(g, L"自动检查更新", left, y, cw - 70.f, 24.f, 13.5f, T.ink, true);
            Text(g, L"每天后台静默检查一次，发现新版弹窗提示并支持一键升级。", left, y + 26.f, cw - 70.f, 26.f, 12.f, T.muted);
            toggleSwitch(right - 44.f, y + 16.f, m.automatic, AutoUpdates);
            y += 68.f;
            Rule(g, left, y, cw, T.line);
            y += 18.f;
            Text(g, L"发布仓库", left, y, cw - 140.f, 24.f, 13.5f, T.ink, true);
            Text(g, m.repository.empty() ? L"尚未配置仓库" : L"已配置来源", right - 132.f, y, 132.f, 24.f, 12.f, T.muted, false, false, true);
            y += 32.f;
            Round(g, left, y, cw, 36.f, 8.f, T.inputBg);
            StrokeRound(g, left + 0.5f, y + 0.5f, cw - 1.f, 35.f, 8.f, T.line, 1.f);
            hit(left, y, cw, 36.f, RepoEdit);
            focus(left, y, cw, 36.f, RepoEdit);
            v.repositoryRect = { int((left + 10.f) * scale), int((y + 6.f) * scale), int((right - 10.f) * scale), int((y + 30.f) * scale) };
            y += 44.f;
            Text(g, L"默认连接官方 GitHub 仓库，支持自定义替换；不发送任何输入或词库数据。", left, y, cw, 28.f, 12.f, T.muted);
            y += 38.f;
            const float bw = (cw - 18.f) / 3.f;
            button(L"保存仓库", left, y, bw, RepoSave);
            button(m.updateBusy ? L"正在检查…" : L"检查更新", left + bw + 9.f, y, bw, CheckUpdates, true, !m.updateBusy);
            button(L"打开发布页", left + 2.f * (bw + 9.f), y, bw, OpenRelease, false, m.hasRelease, 34.f, true);
            y += 46.f;
            WrapText(g, m.updateText, left, y, cw, 36.f, 12.f, T.muted);
            y += 48.f;
            Rule(g, left, y, cw, T.line);
            y += 18.f;
            Text(g, L"维护与兼容", left, y, cw, 24.f, 13.5f, T.ink, true);
            y += 28.f;
            WrapText(g, L"沿用原 TSF 身份、个人数据目录与配置，覆盖升级或更换安装目录均不丢失个人记忆与设置。", left, y, cw, 40.f, 12.f, T.muted);
            y += 50.f;
            button(m.installed ? L"重新安装 / 修复" : L"安装输入法", left, y, (cw - 9.f) / 2.f, m.actions.install, true);
            button(L"打开安装目录", left + (cw + 9.f) / 2.f, y, (cw - 9.f) / 2.f, m.actions.openInstall);
            y += 42.f;
            button(L"重新检测状态", left, y, (cw - 9.f) / 2.f, m.actions.refresh, false, true, 34.f, true);
            button(L"安全卸载", left + (cw + 9.f) / 2.f, y, (cw - 9.f) / 2.f, m.actions.uninstall, false, true, 34.f, true);
            y += 48.f;
            Text(g, m.installed ? L"检测到当前用户安装记录。" : L"未检测到当前用户安装记录。", left, y, cw, 26.f, 12.f, T.muted);
            y += 32.f;
        }

        const float contentHeight = y - origin + 20.f;
        v.maxScroll = (std::max)(0, int((contentHeight - visible + 20.f) * scale));
        v.scroll = (std::min)(v.maxScroll, v.scroll);
        g.Restore(clipped);

        if (v.maxScroll > 0) {
            const float track = visible - 12.f;
            const float thumb = (std::max)(28.f, track * visible / (visible + v.maxScroll / scale));
            const float ty = bodyTop + 6.f + (track - thumb) * v.scroll / v.maxScroll;
            Round(g, w - 8.f, ty, 4.f, thumb, 2.f, T.scrollThumb);
            v.thumb = { int((w - 14.f) * scale), int(ty * scale), pixelWidth, int((ty + thumb) * scale) };
        } else {
            v.thumb = {};
        }

        // 底部栏（平实底栏，即时生效，无「保存并应用」按钮）
        Gdiplus::SolidBrush footerBrush(C(T.sidebar));
        g.FillRectangle(&footerBrush, 1.f, h - footer, w - 2.f, footer - 1.f);
        Rule(g, 1.f, h - footer, w - 2.f, T.line);
        Text(g, m.notice.empty() ? L"预设、主题、字号与标点切换即时生效并自动保存。" : m.notice,
             22.f, h - footer + 10.f, w - 126.f, 36.f, 12.f, m.notice.empty() ? T.muted : T.accentText);
        button(L"关闭", w - 90.f, h - footer + 11.f, 68.f, m.actions.close, false, true, 34.f);
        hit(w - 90.f, h - footer + 11.f, 68.f, 34.f, m.actions.close, false);
    }
    BitBlt(destination, 0, 0, pixelWidth, pixelHeight, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
}
}

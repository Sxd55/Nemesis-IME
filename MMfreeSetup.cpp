// MMfreeSetup.cpp - MMfree 拼音输入法单文件一体化控制中心 (绿色安装器 + 个性化设置面板)
// 特性：纯 Win32 + GDI+ 极清抗锯齿 / 单文件全功能整合 / 自由字号与横竖排 / 词库导入导出 / 一键免安装与安全卸载
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <msctf.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <ctime>
#include <fstream>
#include <sstream>

#include <gdiplus.h>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "comdlg32.lib")

#pragma comment(linker,"\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

// DPI 缩放因子 (Per-Monitor V2)
static float g_scale = 1.0f;
static inline int S(int v) { return (int)(v * g_scale + 0.5f); }

// TIP CLSID 与 Profile GUID
static const wchar_t* kClsidStr = L"{3C914C65-C118-4EF8-B2D6-1A1C62312406}";
static const wchar_t* kProfileGuidStr = L"{9F28DB9E-83AB-4B36-86C5-89CC5C01F58E}";

// Tab 页面枚举
enum AppTab {
    TAB_SETTINGS = 0, // 个性化设置
    TAB_SETUP = 1     // 绿色安装与维护
};

static AppTab g_curTab = TAB_SETUP;

// 配置结构
struct AppConfig {
    int candPerPage = 7;
    int theme = 0; // 0=Auto, 1=Light, 2=Dark
    int style = 0; // 0=Fluent, 1=Linear, 2=LiquidGlass, 3=NeoBrutalism, 4=Neumorphism, 5=RetroCRT, 6=Muji
    bool anim = true;
    int animPreset = 0; // 0=灵动水润, 1=机械触感, 2=未来赛博, 3=禅意气泡
    int fontSize = 25; // 22, 25, 29
    int layoutDir = 0; // 0=横排, 1=竖排
    bool smartPunct = true; // 成对标点与光标置中
    bool assoc = false;
    bool fuzzyEnabled = false; // 默认关闭模糊音，对齐微软拼音
    bool fuzzy_zh_z = false;
    bool fuzzy_ch_c = false;
    bool fuzzy_sh_s = false;
    bool fuzzy_nl = false;
    bool fuzzy_an_ang = false;
    bool fuzzy_en_eng = false;
    bool fuzzy_in_ing = false;
    bool fuzzy_ian_iang = false;
    bool fuzzy_uan_uang = false;
    bool fuzzy_fh = false;
    bool fuzzy_rl = false;
};

static AppConfig g_cfg;
static std::wstring g_iniPath;
static std::wstring g_dataDir;

// 字体系统 (高DPI动态生成)
static HFONT g_fTitle = nullptr;     // 22px Bold
static HFONT g_fSubTitle = nullptr;  // 13px Regular
static HFONT g_fCardTitle = nullptr; // 17px Bold
static HFONT g_fText = nullptr;      // 15px Regular
static HFONT g_fTextBold = nullptr;  // 15px Bold
static HFONT g_fPill = nullptr;      // 14px Regular
static HFONT g_fPillBold = nullptr;  // 14px Bold
static HFONT g_fSmall = nullptr;     // 13px Regular

// 交互操作枚举
enum UIAction {
    ACT_NONE = 0,
    ACT_WIN_MIN, ACT_WIN_CLOSE,
    ACT_TAB_SETTINGS, ACT_TAB_SETUP,

    // 设置项：主题风格与动效全套预设 (一套预设 = 风格化UI + 专属高级动态效果)
    ACT_STYLE_0, ACT_STYLE_1, ACT_STYLE_2, ACT_STYLE_3, ACT_STYLE_4,
    ACT_STYLE_5, ACT_STYLE_6, ACT_STYLE_7, ACT_STYLE_8, ACT_STYLE_9, ACT_STYLE_10,
    ACT_STYLE_11, ACT_STYLE_12, ACT_STYLE_13,
    ACT_THEME_AUTO, ACT_THEME_LIGHT, ACT_THEME_DARK,
    ACT_CAND_5, ACT_CAND_7, ACT_CAND_9,
    ACT_FONT_22, ACT_FONT_25, ACT_FONT_29,
    ACT_LAYOUT_HORZ, ACT_LAYOUT_VERT,
    ACT_CHK_ANIM,
    ACT_ANIM_PRESET_0, ACT_ANIM_PRESET_1, ACT_ANIM_PRESET_2, ACT_ANIM_PRESET_3,
    ACT_CHK_SMART_PUNCT,
    ACT_CHK_ASSOC,
    ACT_CHK_FUZZY_ENABLE,
    ACT_BTN_FUZZY_REC, ACT_BTN_FUZZY_ALL, ACT_BTN_FUZZY_NONE,
    ACT_FUZZY_ZH_Z, ACT_FUZZY_CH_C, ACT_FUZZY_SH_S,
    ACT_FUZZY_NL, ACT_FUZZY_AN_ANG, ACT_FUZZY_EN_ENG,
    ACT_FUZZY_IN_ING, ACT_FUZZY_IAN_IANG, ACT_FUZZY_UAN_UANG,
    ACT_FUZZY_FH, ACT_FUZZY_RL,
    ACT_BTN_IMPORT_WORDS,
    ACT_BTN_EXPORT_WORDS,
    ACT_BTN_OPEN_DIR,
    ACT_BTN_CLEAR_WORDS,
    ACT_BTN_SAVE,
    ACT_BTN_CANCEL,

    // 安装维护项
    ACT_SETUP_INSTALL,
    ACT_SETUP_UNINSTALL,
    ACT_SETUP_OPEN_TARGET_DIR,
    ACT_SETUP_REFRESH,
    ACT_SCROLL_THUMB
};

struct ClickableItem {
    RECT rect;
    UIAction action;
};

static std::vector<ClickableItem> g_items;
static UIAction g_hoverAct = ACT_NONE;
static UIAction g_pressedAct = ACT_NONE;

// 虚拟平滑滚动系统状态
static int g_scrollY = 0;
static int g_maxScrollY = 0;
static int g_viewportH = 0;
static int g_totalContentH = 0;
static RECT g_rcScrollThumb = { 0, 0, 0, 0 };
static bool g_isDraggingThumb = false;
static int g_dragStartMouseY = 0;
static int g_dragStartScrollY = 0;

// 深色模式检测
static bool DetectSystemDarkMode() {
    DWORD val = 1;
    DWORD sz = sizeof(val);
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, nullptr, (LPBYTE)&val, &sz);
        RegCloseKey(hKey);
    }
    return val == 0;
}

static bool IsCurrentDark() {
    if (g_curTab == TAB_SETTINGS) {
        if (g_cfg.theme == 1) return false;
        if (g_cfg.theme == 2) return true;
    }
    return DetectSystemDarkMode();
}

// Fluent 调色板
struct Palette {
    COLORREF bgWnd;
    COLORREF bgCard;
    COLORREF bgCard2;
    COLORREF cardShadow;
    COLORREF borderCard;
    COLORREF textPrimary;
    COLORREF textSecondary;
    COLORREF textTertiary;
    COLORREF accent;
    COLORREF accent2;
    COLORREF accentHover;
    COLORREF accentPress;
    COLORREF btnSecBg;
    COLORREF btnSecHover;
    COLORREF btnSecBorder;
    COLORREF pillSlotBg;
    COLORREF pillSlotBorder;
    COLORREF pillSelBg;
    COLORREF pillSelBg2;
    COLORREF pillSelText;
    COLORREF pillUnselText;
    COLORREF chkUncheckBorder;
    COLORREF divider;
    COLORREF badgeBg;
    COLORREF badgeBorder;
    COLORREF badgeText;
    COLORREF winBtnHover;
    COLORREF winCloseHover;
    COLORREF winClosePress;
    COLORREF greenStatus;
};

static Palette GetPalette(bool dark) {
    Palette p;
    if (dark) {
        p.bgWnd = RGB(21, 22, 28);
        p.bgCard = RGB(33, 35, 44);
        p.bgCard2 = RGB(27, 29, 37);
        p.cardShadow = RGB(0, 0, 0);
        p.borderCard = RGB(45, 48, 61);
        p.textPrimary = RGB(248, 249, 253);
        p.textSecondary = RGB(189, 194, 207);
        p.textTertiary = RGB(134, 139, 154);
        p.accent = RGB(102, 128, 255);
        p.accent2 = RGB(143, 110, 255);
        p.accentHover = RGB(128, 150, 255);
        p.accentPress = RGB(84, 106, 226);
        p.btnSecBg = RGB(41, 43, 54);
        p.btnSecHover = RGB(52, 55, 68);
        p.btnSecBorder = RGB(62, 66, 82);
        p.pillSlotBg = RGB(29, 31, 39);
        p.pillSlotBorder = RGB(46, 49, 61);
        p.pillSelBg = RGB(102, 128, 255);
        p.pillSelBg2 = RGB(143, 110, 255);
        p.pillSelText = RGB(248, 249, 255);
        p.pillUnselText = RGB(178, 183, 197);
        p.chkUncheckBorder = RGB(100, 106, 122);
        p.divider = RGB(42, 45, 57);
        p.badgeBg = RGB(34, 39, 52);
        p.badgeBorder = RGB(54, 62, 82);
        p.badgeText = RGB(128, 174, 255);
        p.winBtnHover = RGB(41, 43, 54);
        p.winCloseHover = RGB(202, 52, 44);
        p.winClosePress = RGB(178, 40, 32);
        p.greenStatus = RGB(112, 208, 142);
    } else {
        p.bgWnd = RGB(238, 240, 247);
        p.bgCard = RGB(255, 255, 255);
        p.bgCard2 = RGB(248, 249, 253);
        p.cardShadow = RGB(62, 70, 102);
        p.borderCard = RGB(226, 229, 240);
        p.textPrimary = RGB(23, 26, 38);
        p.textSecondary = RGB(76, 82, 100);
        p.textTertiary = RGB(124, 131, 149);
        p.accent = RGB(74, 108, 247);
        p.accent2 = RGB(116, 86, 240);
        p.accentHover = RGB(92, 124, 250);
        p.accentPress = RGB(60, 92, 224);
        p.btnSecBg = RGB(255, 255, 255);
        p.btnSecHover = RGB(241, 243, 250);
        p.btnSecBorder = RGB(214, 218, 232);
        p.pillSlotBg = RGB(235, 237, 245);
        p.pillSlotBorder = RGB(220, 224, 236);
        p.pillSelBg = RGB(74, 108, 247);
        p.pillSelBg2 = RGB(116, 86, 240);
        p.pillSelText = RGB(255, 255, 255);
        p.pillUnselText = RGB(66, 72, 90);
        p.chkUncheckBorder = RGB(166, 172, 188);
        p.divider = RGB(228, 231, 241);
        p.badgeBg = RGB(232, 238, 255);
        p.badgeBorder = RGB(198, 212, 255);
        p.badgeText = RGB(58, 88, 220);
        p.winBtnHover = RGB(228, 231, 240);
        p.winCloseHover = RGB(232, 42, 36);
        p.winClosePress = RGB(206, 22, 18);
        p.greenStatus = RGB(22, 128, 70);
    }
    return p;
}

static inline Gdiplus::Color ToGdiplusColor(COLORREF c, BYTE a = 255) {
    return Gdiplus::Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

static void FillRoundRect(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, Gdiplus::Color clr) {
    if (w <= 0.0f || h <= 0.0f || clr.GetAlpha() == 0) return;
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
    Gdiplus::SolidBrush br(clr);
    g.FillPath(&br, &path);
}

static void StrokeRoundRect(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, Gdiplus::Color clr, float penW = 1.0f) {
    if (w <= 0.0f || h <= 0.0f || clr.GetAlpha() == 0 || penW <= 0.0f) return;
    if (r > w * 0.5f) r = w * 0.5f;
    if (r > h * 0.5f) r = h * 0.5f;
    Gdiplus::GraphicsPath path;
    float half = penW * 0.5f;
    float rx = x + half;
    float ry = y + half;
    float rw = w - penW;
    float rh = h - penW;
    if (rw <= 0.0f || rh <= 0.0f) return;
    if (r <= 0.8f) {
        path.AddRectangle(Gdiplus::RectF(rx, ry, rw, rh));
    } else {
        float d = r * 2.0f;
        if (d > rw) d = rw;
        if (d > rh) d = rh;
        path.AddArc(rx, ry, d, d, 180, 90);
        path.AddArc(rx + rw - d, ry, d, d, 270, 90);
        path.AddArc(rx + rw - d, ry + rh - d, d, d, 0, 90);
        path.AddArc(rx, ry + rh - d, d, d, 90, 90);
        path.CloseFigure();
    }
    Gdiplus::Pen pen(clr, penW);
    g.DrawPath(&pen, &path);
}

static void DrawCard(Gdiplus::Graphics& g, int x, int y, int w, int h, const Palette& p) {
    // 柔和投影：三层递进模糊（GDI+ 无真模糊，用低透明度偏移叠加模拟）
    for (int i = 3; i >= 1; --i) {
        int off = i * 2;
        FillRoundRect(g, (float)(x - off), (float)(y - off / 2), (float)(w + off * 2), (float)(h + off * 2),
                      (float)S(12 + off), ToGdiplusColor(p.cardShadow, (BYTE)(10 - i * 2)));
    }
    // 垂直渐变卡面（上浅下深，玻璃质感）
    {
        Gdiplus::GraphicsPath path;
        float r = (float)S(12);
        float fx = (float)x, fy = (float)y, fw = (float)w, fh = (float)h;
        float d = r * 2.0f;
        path.AddArc(fx, fy, d, d, 180, 90);
        path.AddArc(fx + fw - d, fy, d, d, 270, 90);
        path.AddArc(fx + fw - d, fy + fh - d, d, d, 0, 90);
        path.AddArc(fx, fy + fh - d, d, d, 90, 90);
        path.CloseFigure();
        Gdiplus::LinearGradientBrush br(Gdiplus::RectF(fx, fy, fw, fh),
                                        ToGdiplusColor(p.bgCard), ToGdiplusColor(p.bgCard2),
                                        Gdiplus::LinearGradientMode::LinearGradientModeVertical);
        g.FillPath(&br, &path);
    }
    StrokeRoundRect(g, (float)x, (float)y, (float)w, (float)h, (float)S(12), ToGdiplusColor(p.borderCard), 1.0f);
}

// 分区标题：品牌渐变竖条 + 标题文字
static void DrawSectionTitle(Gdiplus::Graphics& g, HDC hdc, int x, int y, const wchar_t* txt, const Palette& p) {
    int barW = S(4), barH = S(20);
    int barY = y + S(3);
    {
        Gdiplus::GraphicsPath path;
        float rad = (float)S(2);
        float fx = (float)x, fy = (float)barY, fw = (float)barW, fh = (float)barH;
        float d = rad * 2.0f;
        if (d > fw) d = fw;
        path.AddArc(fx, fy, d, d, 180, 90);
        path.AddArc(fx + fw - d, fy, d, d, 270, 90);
        path.AddArc(fx + fw - d, fy + fh - d, d, d, 0, 90);
        path.AddArc(fx, fy + fh - d, d, d, 90, 90);
        path.CloseFigure();
        Gdiplus::LinearGradientBrush br(Gdiplus::RectF(fx, fy, fw, fh),
                                        ToGdiplusColor(p.accent), ToGdiplusColor(p.accent2),
                                        Gdiplus::LinearGradientMode::LinearGradientModeVertical);
        g.FillPath(&br, &path);
    }
    SetBkMode(hdc, TRANSPARENT);
    TextOutW(hdc, x + S(14), y, txt, (int)wcslen(txt));
}

static void DrawCheckbox(Gdiplus::Graphics& g, int x, int y, bool checked, bool enabled, UIAction act, const Palette& p) {
    int sz = S(22);
    bool isHover = (g_hoverAct == act);
    COLORREF boxBg = checked ? (enabled ? (isHover ? p.accentHover : p.accent) : RGB(160, 160, 160))
                             : p.bgCard;
    COLORREF borderClr = checked ? boxBg : (isHover ? p.accent : p.chkUncheckBorder);

    FillRoundRect(g, (float)x, (float)y, (float)sz, (float)sz, (float)S(5), ToGdiplusColor(boxBg));
    StrokeRoundRect(g, (float)x, (float)y, (float)sz, (float)sz, (float)S(5), ToGdiplusColor(borderClr), isHover ? 1.6f : 1.0f);

    if (checked) {
        float lineW = (float)(S(2) > 2 ? S(2) : 2);
        Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), lineW);
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        pen.SetLineJoin(Gdiplus::LineJoinRound);

        Gdiplus::PointF pts[3] = {
            Gdiplus::PointF((float)(x + S(5)), (float)(y + S(11))),
            Gdiplus::PointF((float)(x + S(9)), (float)(y + S(16))),
            Gdiplus::PointF((float)(x + S(17)), (float)(y + S(6)))
        };
        g.DrawLines(&pen, pts, 3);
    }
}

static void DrawPill(Gdiplus::Graphics& g, HDC hdc, const RECT& r, bool selected, UIAction act, const wchar_t* txt, const Palette& p) {
    int w = r.right - r.left;
    int h = r.bottom - r.top;
    bool isHover = (g_hoverAct == act);

    COLORREF bg = selected ? p.pillSelBg : (isHover ? p.btnSecHover : p.pillSlotBg);
    COLORREF border = selected ? p.pillSelBg : (isHover ? p.accent : p.pillSlotBorder);
    COLORREF textClr = selected ? p.pillSelText : p.pillUnselText;

    if (selected) {
        // 选中态：品牌渐变填充 + 外发光晕
        Gdiplus::GraphicsPath path;
        float rad = (float)S(8);
        float fx = (float)r.left, fy = (float)r.top, fw = (float)w, fh = (float)h;
        float d = rad * 2.0f;
        path.AddArc(fx, fy, d, d, 180, 90);
        path.AddArc(fx + fw - d, fy, d, d, 270, 90);
        path.AddArc(fx + fw - d, fy + fh - d, d, d, 0, 90);
        path.AddArc(fx, fy + fh - d, d, d, 90, 90);
        path.CloseFigure();
        Gdiplus::LinearGradientBrush br(Gdiplus::RectF(fx, fy, fw, fh),
                                        ToGdiplusColor(p.pillSelBg), ToGdiplusColor(p.pillSelBg2),
                                        25.0f);
        g.FillPath(&br, &path);
        Gdiplus::Pen glow(ToGdiplusColor(p.pillSelBg2, 70), 3.0f);
        g.DrawPath(&glow, &path);
    } else {
        FillRoundRect(g, (float)r.left, (float)r.top, (float)w, (float)h, (float)S(8), ToGdiplusColor(bg));
        StrokeRoundRect(g, (float)r.left, (float)r.top, (float)w, (float)h, (float)S(8), ToGdiplusColor(border), 1.0f);
    }

    HGDIOBJ oldF = SelectObject(hdc, selected ? g_fPillBold : g_fPill);
    SetTextColor(hdc, textClr);
    SetBkMode(hdc, TRANSPARENT);
    RECT tr = r;
    DrawTextW(hdc, txt, (int)wcslen(txt), &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldF);
}

static void DrawFluentButton(Gdiplus::Graphics& g, HDC hdc, const RECT& r, bool isPrimary, UIAction act, const wchar_t* txt, const Palette& p) {
    int w = r.right - r.left;
    int h = r.bottom - r.top;
    bool isHover = (g_hoverAct == act);
    bool isPressed = (g_pressedAct == act);

    COLORREF bg, border, textClr;
    if (isPrimary) {
        // 主按钮：品牌渐变 + 微光晕（悬停加亮，按下内收）
        float rad = (float)S(8);
        Gdiplus::GraphicsPath path;
        float fx = (float)r.left, fy = (float)r.top, fw = (float)w, fh = (float)h;
        float d = rad * 2.0f;
        path.AddArc(fx, fy, d, d, 180, 90);
        path.AddArc(fx + fw - d, fy, d, d, 270, 90);
        path.AddArc(fx + fw - d, fy + fh - d, d, d, 0, 90);
        path.AddArc(fx, fy + fh - d, d, d, 90, 90);
        path.CloseFigure();
        Gdiplus::Color c1 = ToGdiplusColor(isPressed ? p.accentPress : (isHover ? p.accentHover : p.accent));
        Gdiplus::Color c2 = ToGdiplusColor(isHover ? p.accent2 : p.pillSelBg2);
        Gdiplus::LinearGradientBrush br(Gdiplus::RectF(fx, fy, fw, fh), c1, c2, 20.0f);
        g.FillPath(&br, &path);
        if (!isPressed) {
            Gdiplus::Pen glow(ToGdiplusColor(p.accent2, 60), 3.0f);
            g.DrawPath(&glow, &path);
        }
        textClr = RGB(255, 255, 255);
    } else {
        bg = isPressed ? p.btnSecHover : (isHover ? p.btnSecHover : p.btnSecBg);
        border = isHover ? p.accent : p.btnSecBorder;
        textClr = p.textPrimary;
        FillRoundRect(g, (float)r.left, (float)r.top, (float)w, (float)h, (float)S(8), ToGdiplusColor(bg));
        StrokeRoundRect(g, (float)r.left, (float)r.top, (float)w, (float)h, (float)S(8), ToGdiplusColor(border), 1.0f);
    }

    HGDIOBJ oldF = SelectObject(hdc, isPrimary ? g_fTextBold : g_fText);
    SetTextColor(hdc, textClr);
    SetBkMode(hdc, TRANSPARENT);
    RECT tr = r;
    DrawTextW(hdc, txt, (int)wcslen(txt), &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldF);
}

static void FillRoundRectGrad(Gdiplus::Graphics& g, float x, float y, float w, float h, float r, Gdiplus::Color topClr, Gdiplus::Color botClr) {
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
    Gdiplus::LinearGradientBrush br(Gdiplus::PointF(x, y), Gdiplus::PointF(x, y + h), topClr, botClr);
    g.FillPath(&br, &path);
}


static void RegisterItem(int x, int y, int w, int h, UIAction act) {
    ClickableItem ci;
    ci.rect = { x, y, x + w, y + h };
    ci.action = act;
    g_items.push_back(ci);
}

static void RegisterScrollItem(int x, int y, int w, int h, UIAction act, int viewportTop, int viewportBottom) {
    int itemTop = (std::max)(y, viewportTop);
    int itemBottom = (std::min)(y + h, viewportBottom);
    if (itemBottom > itemTop) {
        ClickableItem ci;
        ci.rect = { x, itemTop, x + w, itemBottom };
        ci.action = act;
        g_items.push_back(ci);
    }
}

// 目标安装路径
static std::wstring GetTargetInstallDir() {
    wchar_t localApp[MAX_PATH] = { 0 };
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
        std::wstring p = std::wstring(localApp) + L"\\MMfreeIME";
        CreateDirectoryW(p.c_str(), NULL);
        return p;
    }
    return L".";
}

static std::wstring GetCurrentExeDir() {
    wchar_t path[MAX_PATH] = { 0 };
    GetModuleFileNameW(NULL, path, MAX_PATH);
    wchar_t* pSlash = wcsrchr(path, L'\\');
    if (pSlash) *pSlash = 0;
    return path;
}

static bool CheckIsInstalled() {
    HKEY hKey = nullptr;
    std::wstring subKey = std::wstring(L"CLSID\\") + kClsidStr;
    if (RegOpenKeyExW(HKEY_CLASSES_ROOT, subKey.c_str(), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        RegCloseKey(hKey);
        std::wstring dllPath = GetTargetInstallDir() + L"\\tip_x64.dll";
        DWORD attr = GetFileAttributesW(dllPath.c_str());
        return (attr != INVALID_FILE_ATTRIBUTES);
    }
    return false;
}

static bool IsRunAsAdmin() {
    BOOL isAdmin = FALSE;
    PSID adminGroup = NULL;
    SID_IDENTIFIER_AUTHORITY ntAuth = SECURITY_NT_AUTHORITY;
    if (AllocateAndInitializeSid(&ntAuth, 2, SECURITY_BUILTIN_DOMAIN_RID,
                                 DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &adminGroup)) {
        CheckTokenMembership(NULL, adminGroup, &isAdmin);
        FreeSid(adminGroup);
    }
    return isAdmin != FALSE;
}

static bool ElevateNow(HWND hWnd, const wchar_t* params = L"") {
    wchar_t szExe[MAX_PATH] = { 0 };
    GetModuleFileNameW(NULL, szExe, MAX_PATH);

    SHELLEXECUTEINFOW sei = { sizeof(sei) };
    sei.lpVerb = L"runas";
    sei.lpFile = szExe;
    sei.lpParameters = params;
    sei.hwnd = hWnd;
    sei.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&sei)) {
        PostQuitMessage(0);
        return true;
    }
    return false;
}

// ---------------- 词库与多编码支持 ----------------
static size_t CountTsvLines(const std::wstring& filePath) {
    std::ifstream fin(filePath);
    if (!fin.is_open()) return 0;
    size_t cnt = 0;
    std::string line;
    while (std::getline(fin, line)) {
        if (!line.empty() && line[0] != '#') cnt++;
    }
    return cnt;
}

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (sz <= 0) return L"";
    std::wstring ws(sz, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &ws[0], sz);
    return ws;
}

static std::string WideToUtf8(const std::wstring& ws) {
    if (ws.empty()) return "";
    int sz = WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), (int)ws.size(), nullptr, 0, nullptr, nullptr);
    if (sz <= 0) return "";
    std::string s(sz, 0);
    WideCharToMultiByte(CP_UTF8, 0, ws.c_str(), (int)ws.size(), &s[0], sz, nullptr, nullptr);
    return s;
}

static std::wstring AnsiToWide(const std::string& s) {
    if (s.empty()) return L"";
    int sz = MultiByteToWideChar(CP_ACP, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (sz <= 0) return L"";
    std::wstring ws(sz, 0);
    MultiByteToWideChar(CP_ACP, 0, s.c_str(), (int)s.size(), &ws[0], sz);
    return ws;
}

static bool ReadLinesAutoEncoding(const std::wstring& filePath, std::vector<std::wstring>& outLines) {
    outLines.clear();
    FILE* fp = nullptr;
    if (_wfopen_s(&fp, filePath.c_str(), L"rb") != 0 || !fp) return false;
    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsize <= 0) {
        fclose(fp);
        return true;
    }
    std::vector<unsigned char> buf(fsize);
    size_t readBytes = fread(buf.data(), 1, fsize, fp);
    fclose(fp);
    if (readBytes == 0) return true;

    std::wstring fullText;
    if (readBytes >= 2 && buf[0] == 0xFF && buf[1] == 0xFE) {
        size_t wcharCount = (readBytes - 2) / sizeof(wchar_t);
        const wchar_t* wptr = (const wchar_t*)(buf.data() + 2);
        fullText.assign(wptr, wcharCount);
    } else if (readBytes >= 3 && buf[0] == 0xEF && buf[1] == 0xBB && buf[2] == 0xBF) {
        std::string s((const char*)(buf.data() + 3), readBytes - 3);
        fullText = Utf8ToWide(s);
    } else {
        auto IsValidUtf8Bytes = [](const unsigned char* data, size_t len) -> bool {
            size_t i = 0;
            while (i < len) {
                unsigned char c = data[i];
                if (c <= 0x7F) i++;
                else if ((c & 0xE0) == 0xC0) {
                    if (i + 1 >= len || ((data[i+1] & 0xC0) != 0x80)) return false;
                    i += 2;
                } else if ((c & 0xF0) == 0xE0) {
                    if (i + 2 >= len || ((data[i+1] & 0xC0) != 0x80) || ((data[i+2] & 0xC0) != 0x80)) return false;
                    i += 3;
                } else if ((c & 0xF8) == 0xF0) {
                    if (i + 3 >= len || ((data[i+1] & 0xC0) != 0x80) || ((data[i+2] & 0xC0) != 0x80) || ((data[i+3] & 0xC0) != 0x80)) return false;
                    i += 4;
                } else return false;
            }
            return true;
        };
        if (IsValidUtf8Bytes(buf.data(), readBytes)) {
            std::string s((const char*)buf.data(), readBytes);
            fullText = Utf8ToWide(s);
        } else {
            std::string s((const char*)buf.data(), readBytes);
            fullText = AnsiToWide(s);
        }
    }

    std::wstring curLine;
    for (size_t i = 0; i < fullText.size(); ++i) {
        wchar_t ch = fullText[i];
        if (ch == L'\r') {
            if (i + 1 < fullText.size() && fullText[i + 1] == L'\n') i++;
            outLines.push_back(curLine);
            curLine.clear();
        } else if (ch == L'\n') {
            outLines.push_back(curLine);
            curLine.clear();
        } else {
            curLine.push_back(ch);
        }
    }
    if (!curLine.empty()) outLines.push_back(curLine);
    return true;
}

static inline bool IsHanzi(wchar_t c) {
    return (c >= 0x4E00 && c <= 0x9FA5) || (c >= 0x3400 && c <= 0x4DBF);
}

static bool HasHanzi(const std::wstring& s) {
    for (wchar_t c : s) {
        if (IsHanzi(c)) return true;
    }
    return false;
}

static bool IsPinyinStr(const std::wstring& s) {
    if (s.empty()) return false;
    for (wchar_t c : s) {
        if (!((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'\'' || c == L' ' || c == L'-')) {
            return false;
        }
    }
    return true;
}

static void NormalizePinyin(std::wstring& py) {
    std::wstring res;
    for (wchar_t c : py) {
        if (c >= L'A' && c <= L'Z') c = c - L'A' + L'a';
        if (c == L' ' || c == L'\'') {
            if (!res.empty() && res.back() != L'\'') res.push_back(L'\'');
        } else {
            res.push_back(c);
        }
    }
    py = res;
}

static bool ParseWordLine(const std::wstring& line, std::wstring& outWord, std::wstring& outPinyin, int& outFreq) {
    if (line.empty() || line[0] == L'#' || line[0] == L';') return false;

    size_t s = line.find_first_not_of(L" \t\r\n");
    if (s == std::wstring::npos) return false;
    size_t e = line.find_last_not_of(L" \t\r\n");
    std::wstring trimmed = line.substr(s, e - s + 1);
    if (trimmed.empty()) return false;

    std::vector<std::wstring> tokens;
    wchar_t sep = L'\t';
    if (trimmed.find(L'\t') == std::wstring::npos) {
        if (trimmed.find(L',') != std::wstring::npos) sep = L',';
        else if (trimmed.find(L' ') != std::wstring::npos) sep = L' ';
    }

    std::wstring tok;
    for (wchar_t c : trimmed) {
        if (c == sep) {
            if (!tok.empty() || sep != L' ') {
                tokens.push_back(tok);
                tok.clear();
            }
        } else tok.push_back(c);
    }
    if (!tok.empty()) tokens.push_back(tok);
    if (tokens.empty()) return false;

    outFreq = 100;
    outWord.clear();
    outPinyin.clear();

    if (tokens.size() == 1) {
        if (HasHanzi(tokens[0])) {
            outWord = tokens[0];
            return true;
        }
        return false;
    }

    std::wstring t0 = tokens[0];
    std::wstring t1 = tokens[1];
    std::wstring t2 = (tokens.size() > 2) ? tokens[2] : L"";

    if (HasHanzi(t0) && !HasHanzi(t1)) {
        outWord = t0;
        if (IsPinyinStr(t1)) {
            outPinyin = t1;
            if (!t2.empty()) {
                int f = _wtoi(t2.c_str());
                if (f > 0) outFreq = f;
            }
        } else {
            int f = _wtoi(t1.c_str());
            if (f > 0) outFreq = f;
        }
        return true;
    } else if (!HasHanzi(t0) && HasHanzi(t1)) {
        outWord = t1;
        if (IsPinyinStr(t0)) outPinyin = t0;
        if (!t2.empty()) {
            int f = _wtoi(t2.c_str());
            if (f > 0) outFreq = f;
        }
        return true;
    } else if (HasHanzi(t0) && HasHanzi(t1)) {
        outWord = t0;
        return true;
    }
    return false;
}

static void DoExportUserWords(HWND hWnd) {
    wchar_t szFile[MAX_PATH] = L"MMfree_UserWords_Backup.txt";
    OPENFILENAMEW ofn = { sizeof(ofn) };
    ofn.hwndOwner = hWnd;
    ofn.lpstrFilter = L"文本词库文件 (*.txt;*.tsv)\0*.txt;*.tsv\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    ofn.lpstrDefExt = L"txt";

    if (!GetSaveFileNameW(&ofn)) return;

    std::wstring uWordsFile = g_dataDir + L"\\tip_user_words.tsv";
    std::vector<std::wstring> lines;
    ReadLinesAutoEncoding(uWordsFile, lines);

    FILE* fp = nullptr;
    if (_wfopen_s(&fp, szFile, L"wb") != 0 || !fp) {
        MessageBoxW(hWnd, L"导出失败：无法创建或写入目标备份文件！", L"导出错误", MB_OK | MB_ICONERROR);
        return;
    }

    const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
    fwrite(bom, 1, 3, fp);

    time_t now = time(nullptr);
    tm tmNow;
    localtime_s(&tmNow, &now);
    char header[512];
    sprintf_s(header,
        "# ========================================================\n"
        "# MMfree 拼音输入法 - 用户自造词库备份\n"
        "# 导出时间: %04d-%02d-%02d %02d:%02d:%02d\n"
        "# 格式规范: 词条 [Tab] 拼音 [Tab] 词频\n"
        "# ========================================================\n",
        tmNow.tm_year + 1900, tmNow.tm_mon + 1, tmNow.tm_mday,
        tmNow.tm_hour, tmNow.tm_min, tmNow.tm_sec
    );
    fwrite(header, 1, strlen(header), fp);

    size_t exportedCount = 0;
    for (const auto& line : lines) {
        if (line.empty() || line[0] == L'#') continue;
        std::string u8 = WideToUtf8(line);
        fwrite(u8.c_str(), 1, u8.size(), fp);
        fwrite("\n", 1, 1, fp);
        exportedCount++;
    }
    fclose(fp);

    wchar_t tip[512];
    swprintf_s(tip, L"词库备份导出成功！\n\n共成功导出 %zu 条用户自造词条。\n文件已安全保存至：\n%s", exportedCount, szFile);
    MessageBoxW(hWnd, tip, L"词库导出成功", MB_OK | MB_ICONINFORMATION);
}

static void DoImportUserWords(HWND hWnd) {
    wchar_t szFile[MAX_PATH] = L"";
    OPENFILENAMEW ofn = { sizeof(ofn) };
    ofn.hwndOwner = hWnd;
    ofn.lpstrFilter = L"词库文件 (*.txt;*.tsv)\0*.txt;*.tsv\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (!GetOpenFileNameW(&ofn)) return;

    std::vector<std::wstring> lines;
    if (!ReadLinesAutoEncoding(szFile, lines)) {
        MessageBoxW(hWnd, L"读取外部词库文件失败，请检查文件是否存在或权限是否充足！", L"导入错误", MB_OK | MB_ICONERROR);
        return;
    }

    std::wstring uWordsFile = g_dataDir + L"\\tip_user_words.tsv";
    std::vector<std::wstring> curLines;
    ReadLinesAutoEncoding(uWordsFile, curLines);

    std::map<std::pair<std::wstring, std::wstring>, int> wordMap;
    for (const auto& line : curLines) {
        std::wstring w, py;
        int freq = 100;
        if (ParseWordLine(line, w, py, freq)) {
            NormalizePinyin(py);
            wordMap[{w, py}] = freq;
        }
    }

    size_t oldCount = wordMap.size();
    size_t parsedCount = 0;

    for (const auto& line : lines) {
        std::wstring w, py;
        int freq = 100;
        if (ParseWordLine(line, w, py, freq)) {
            NormalizePinyin(py);
            auto it = wordMap.find({w, py});
            if (it != wordMap.end()) {
                if (freq > it->second) it->second = freq;
            } else {
                wordMap[{w, py}] = freq;
            }
            parsedCount++;
        }
    }

    size_t newCount = wordMap.size();
    size_t addedCount = newCount - oldCount;

    FILE* fp = nullptr;
    if (_wfopen_s(&fp, uWordsFile.c_str(), L"wb") != 0 || !fp) {
        MessageBoxW(hWnd, L"写入用户词库文件失败！请检查数据目录写入权限。", L"导入错误", MB_OK | MB_ICONERROR);
        return;
    }

    for (const auto& kv : wordMap) {
        std::wstring line = kv.first.first + L"\t" + kv.first.second + L"\t" + std::to_wstring(kv.second) + L"\n";
        std::string u8 = WideToUtf8(line);
        fwrite(u8.c_str(), 1, u8.size(), fp);
    }
    fclose(fp);

    wchar_t tip[512];
    swprintf_s(tip, L"外部词库导入成功！\n\n已成功解析外部词条：%zu 条\n新增独立词条：%zu 条\n当前总记忆词条：%zu 条\n（已自动识别编码并完成去重合并）",
               parsedCount, addedCount, newCount);
    MessageBoxW(hWnd, tip, L"词库导入完成", MB_OK | MB_ICONINFORMATION);
}

// ---------------- 配置读写 ----------------
static void LoadConfig() {
    g_dataDir = GetTargetInstallDir();
    g_iniPath = g_dataDir + L"\\tip_config.ini";

    std::ifstream fin(g_iniPath);
    if (!fin.is_open()) {
        fin.open("tip_config.ini");
        if (fin.is_open()) g_iniPath = L"tip_config.ini";
    }
    if (!fin.is_open()) return;

    std::string line;
    while (std::getline(fin, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos || line[0] == '#') continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
        while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r')) v.pop_back();
        size_t vs = v.find_first_not_of(" \t");
        if (vs != std::string::npos) v = v.substr(vs);

        bool on = (v == "1" || v == "true" || v == "on");
        if (k == "cand_per_page") g_cfg.candPerPage = std::atoi(v.c_str());
        else if (k == "theme") g_cfg.theme = std::atoi(v.c_str());
        else if (k == "style") {
            int sv = std::atoi(v.c_str());
            if (sv == 12) sv = 11;   // 旧 13 项表残留值自愈：12=生成式经典 -> 新编号 11
            g_cfg.style = (sv >= 0 && sv <= 13) ? sv : 0;
        }
        else if (k == "anim") g_cfg.anim = on;
        else if (k == "anim_preset") g_cfg.animPreset = std::atoi(v.c_str());
        else if (k == "font_size") {
            int val = std::atoi(v.c_str());
            if (val >= 16 && val <= 36) g_cfg.fontSize = val;
        }
        else if (k == "layout_dir") {
            int val = std::atoi(v.c_str());
            if (val >= 0 && val <= 1) g_cfg.layoutDir = val;
        }
        else if (k == "smart_punct") g_cfg.smartPunct = on;
        else if (k == "assoc") g_cfg.assoc = on;
        else if (k == "fuzzy_enabled") g_cfg.fuzzyEnabled = on;
        else if (k == "fuzzy_zh_z") g_cfg.fuzzy_zh_z = on;
        else if (k == "fuzzy_ch_c") g_cfg.fuzzy_ch_c = on;
        else if (k == "fuzzy_sh_s") g_cfg.fuzzy_sh_s = on;
        else if (k == "fuzzy_nl") g_cfg.fuzzy_nl = on;
        else if (k == "fuzzy_an_ang") g_cfg.fuzzy_an_ang = on;
        else if (k == "fuzzy_en_eng") g_cfg.fuzzy_en_eng = on;
        else if (k == "fuzzy_in_ing") g_cfg.fuzzy_in_ing = on;
        else if (k == "fuzzy_ian_iang") g_cfg.fuzzy_ian_iang = on;
        else if (k == "fuzzy_uan_uang") g_cfg.fuzzy_uan_uang = on;
        else if (k == "fuzzy_f_h") g_cfg.fuzzy_fh = on;
        else if (k == "fuzzy_r_l") g_cfg.fuzzy_rl = on;
    }
}

static bool SaveConfig() {
    auto writeTo = [](const std::wstring& path) -> bool {
        if (path.empty()) return false;
        std::ofstream fout(path);
        if (!fout.is_open()) return false;

        fout << "# MMfree 拼音输入法设置 (UTF-8 / ASCII)\n";
        fout << "assoc=" << (g_cfg.assoc ? "1" : "0") << "\n";
        fout << "keylog=0\n";
        fout << "cand_per_page=" << g_cfg.candPerPage << "\n";
        fout << "theme=" << g_cfg.theme << "\n";
        fout << "style=" << g_cfg.style << "\n";
        fout << "anim=" << (g_cfg.anim ? "1" : "0") << "\n";
        fout << "anim_preset=" << g_cfg.animPreset << "\n";
        fout << "font_size=" << g_cfg.fontSize << "\n";
        fout << "layout_dir=" << g_cfg.layoutDir << "\n";
        fout << "smart_punct=" << (g_cfg.smartPunct ? "1" : "0") << "\n\n";

        fout << "# ---- 模糊音细项配置 ----\n";
        fout << "fuzzy_enabled=" << (g_cfg.fuzzyEnabled ? "1" : "0") << "\n";
        fout << "fuzzy_nl=" << (g_cfg.fuzzy_nl ? "1" : "0") << "\n";
        fout << "fuzzy_zh_z=" << (g_cfg.fuzzy_zh_z ? "1" : "0") << "\n";
        fout << "fuzzy_ch_c=" << (g_cfg.fuzzy_ch_c ? "1" : "0") << "\n";
        fout << "fuzzy_sh_s=" << (g_cfg.fuzzy_sh_s ? "1" : "0") << "\n";
        fout << "fuzzy_f_h=" << (g_cfg.fuzzy_fh ? "1" : "0") << "\n";
        fout << "fuzzy_r_l=" << (g_cfg.fuzzy_rl ? "1" : "0") << "\n";
        fout << "fuzzy_an_ang=" << (g_cfg.fuzzy_an_ang ? "1" : "0") << "\n";
        fout << "fuzzy_en_eng=" << (g_cfg.fuzzy_en_eng ? "1" : "0") << "\n";
        fout << "fuzzy_in_ing=" << (g_cfg.fuzzy_in_ing ? "1" : "0") << "\n";
        fout << "fuzzy_ian_iang=" << (g_cfg.fuzzy_ian_iang ? "1" : "0") << "\n";
        fout << "fuzzy_uan_uang=" << (g_cfg.fuzzy_uan_uang ? "1" : "0") << "\n";

        fout.flush();
        return true;
    };

    bool ok = writeTo(g_iniPath);
    std::wstring altIni = GetTargetInstallDir() + L"\\tip_config.ini";
    if (altIni != g_iniPath) {
        writeTo(altIni);
    }

    // 全局广播通知所有活跃宿主程序立即热重载输入法设置！
    UINT msgReload = RegisterWindowMessageW(L"MMFREE_CONFIG_RELOAD");
    PostMessageW(HWND_BROADCAST, msgReload, 0, 0);

    return ok;
}

// ---------------- 安装与卸载逻辑 ----------------
static bool DoInstallIME(HWND hWnd) {
    if (!IsRunAsAdmin()) {
        if (ElevateNow(hWnd, L"/install")) return true;
        MessageBoxW(hWnd, L"安装输入法需要管理员权限，请在系统提示时点击“允许”！", L"权限提示", MB_OK | MB_ICONWARNING);
        return false;
    }

    std::wstring srcDir = GetCurrentExeDir();
    std::wstring dstDir = GetTargetInstallDir();

    const wchar_t* kFilesToCopy[] = {
        L"tip_x64.dll",
        L"dict_index.bin",
        L"dict_pinyin.bin",
        L"dict_words.bin",
        L"tip_enable.exe",
        L"MMfreeSetup.exe"
    };

    for (const auto& f : kFilesToCopy) {
        std::wstring s = srcDir + L"\\" + f;
        std::wstring d = dstDir + L"\\" + f;
        if (GetFileAttributesW(s.c_str()) != INVALID_FILE_ATTRIBUTES) {
            if (!CopyFileW(s.c_str(), d.c_str(), FALSE)) {
                if (wcscmp(f, L"tip_x64.dll") == 0) {
                    std::wstring bak = dstDir + L"\\tip_x64.old.dll";
                    MoveFileExW(d.c_str(), bak.c_str(), MOVEFILE_REPLACE_EXISTING);
                    CopyFileW(s.c_str(), d.c_str(), FALSE);
                }
            }
        }
    }

    std::wstring targetDll = dstDir + L"\\tip_x64.dll";
    HMODULE hDll = LoadLibraryW(targetDll.c_str());
    if (hDll) {
        typedef HRESULT (STDAPICALLTYPE *DllRegisterServerFunc)();
        auto pReg = (DllRegisterServerFunc)GetProcAddress(hDll, "DllRegisterServer");
        if (pReg) pReg();
        FreeLibrary(hDll);
    } else {
        std::wstring cmd = L"/s \"" + targetDll + L"\"";
        ShellExecuteW(hWnd, L"open", L"regsvr32.exe", cmd.c_str(), NULL, SW_HIDE);
    }

    std::wstring enableExe = dstDir + L"\\tip_enable.exe";
    if (GetFileAttributesW(enableExe.c_str()) != INVALID_FILE_ATTRIBUTES) {
        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        sei.lpFile = enableExe.c_str();
        sei.lpParameters = L"enable";
        sei.nShow = SW_HIDE;
        ShellExecuteExW(&sei);
    }

    std::wstring psCmd = L"-WindowStyle Hidden -Command \"$s = Get-WinUserLanguageList; "
                         L"$tip = '0804:" + std::wstring(kClsidStr) + std::wstring(kProfileGuidStr) + L"'; "
                         L"if ($s.Count -gt 0 -and $s[0].InputMethodTips -notcontains $tip) { "
                         L"$s[0].InputMethodTips.Add($tip); Set-WinUserLanguageList -LanguageList $s -Force }\"";
    ShellExecuteW(NULL, L"open", L"powershell.exe", psCmd.c_str(), NULL, SW_HIDE);

    MessageBoxW(hWnd,
                L"🎉 MMfree 拼音输入法安装/更新成功！\n\n"
                L"• 核心 TSF 组件与离线字典已就绪\n"
                L"• 语言档案已自动激活\n"
                L"• 您可直接在任何输入框按「Win + 空格」切换并使用！",
                L"安装成功", MB_OK | MB_ICONINFORMATION);
    return true;
}

static bool DoUninstallIME(HWND hWnd) {
    if (MessageBoxW(hWnd, L"确定要从系统中安全卸载 MMfree 拼音输入法吗？", L"卸载确认", MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return false;
    }

    if (!IsRunAsAdmin()) {
        if (ElevateNow(hWnd, L"/uninstall")) return true;
        MessageBoxW(hWnd, L"卸载输入法需要管理员权限！", L"权限提示", MB_OK | MB_ICONWARNING);
        return false;
    }

    std::wstring dstDir = GetTargetInstallDir();
    std::wstring enableExe = dstDir + L"\\tip_enable.exe";
    if (GetFileAttributesW(enableExe.c_str()) != INVALID_FILE_ATTRIBUTES) {
        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        sei.lpFile = enableExe.c_str();
        sei.lpParameters = L"disable";
        sei.nShow = SW_HIDE;
        ShellExecuteExW(&sei);
    }

    std::wstring psCmd = L"-WindowStyle Hidden -Command \"$s = Get-WinUserLanguageList; "
                         L"$tip = '0804:" + std::wstring(kClsidStr) + std::wstring(kProfileGuidStr) + L"'; "
                         L"if ($s.Count -gt 0) { $s[0].InputMethodTips.Remove($tip); Set-WinUserLanguageList -LanguageList $s -Force }\"";
    ShellExecuteW(NULL, L"open", L"powershell.exe", psCmd.c_str(), NULL, SW_HIDE);

    std::wstring targetDll = dstDir + L"\\tip_x64.dll";
    HMODULE hDll = LoadLibraryW(targetDll.c_str());
    if (hDll) {
        typedef HRESULT (STDAPICALLTYPE *DllUnregisterServerFunc)();
        auto pUnreg = (DllUnregisterServerFunc)GetProcAddress(hDll, "DllUnregisterServer");
        if (pUnreg) pUnreg();
        FreeLibrary(hDll);
    } else {
        std::wstring cmd = L"/u /s \"" + targetDll + L"\"";
        ShellExecuteW(hWnd, L"open", L"regsvr32.exe", cmd.c_str(), NULL, SW_HIDE);
    }

    MessageBoxW(hWnd, L"MMfree 拼音输入法已成功从系统中安全卸载！", L"卸载完成", MB_OK | MB_ICONINFORMATION);
    return true;
}

// ---------------- 字体管理 ----------------
static void RecreateFonts() {
    if (g_fTitle) DeleteObject(g_fTitle);
    if (g_fSubTitle) DeleteObject(g_fSubTitle);
    if (g_fCardTitle) DeleteObject(g_fCardTitle);
    if (g_fText) DeleteObject(g_fText);
    if (g_fTextBold) DeleteObject(g_fTextBold);
    if (g_fPill) DeleteObject(g_fPill);
    if (g_fPillBold) DeleteObject(g_fPillBold);
    if (g_fSmall) DeleteObject(g_fSmall);

    g_fTitle = CreateFontW(S(22), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    g_fSubTitle = CreateFontW(S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    g_fCardTitle = CreateFontW(S(17), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    g_fText = CreateFontW(S(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    g_fTextBold = CreateFontW(S(15), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    g_fPill = CreateFontW(S(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    g_fPillBold = CreateFontW(S(14), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    g_fSmall = CreateFontW(S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
}

static void ApplyDwmWindowAttributes(HWND hWnd, bool dark) {
    HMODULE hDwm = LoadLibraryW(L"dwmapi.dll");
    if (hDwm) {
        typedef HRESULT (WINAPI *DwmSetWindowAttributeFunc)(HWND, DWORD, LPCVOID, DWORD);
        auto pDwmSet = (DwmSetWindowAttributeFunc)GetProcAddress(hDwm, "DwmSetWindowAttribute");
        if (pDwmSet) {
            BOOL darkVal = dark ? TRUE : FALSE;
            pDwmSet(hWnd, 20, &darkVal, sizeof(darkVal));
            DWORD corner = 2; // DWMWCP_ROUND
            pDwmSet(hWnd, 33, &corner, sizeof(corner));
        }
    }
}

// ---------------- 界面渲染 ----------------
static void RenderUI(HWND hWnd, HDC hdc, int winW, int winH) {
    bool dark = IsCurrentDark();
    Palette p = GetPalette(dark);
    bool isInstalled = CheckIsInstalled();

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, winW, winH);
    HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

    HBRUSH bgBrush = CreateSolidBrush(p.bgWnd);
    RECT rcClient = { 0, 0, winW, winH };
    FillRect(memDC, &rcClient, bgBrush);
    DeleteObject(bgBrush);

    Gdiplus::Graphics g(memDC);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

    g_items.clear();

    const int kTopH = S(68);
    const int kBottomH = S(72);
    const int kPadX = S(24);
    const int viewportY = kTopH;
    const int viewportH = (std::max)(S(100), winH - kTopH - kBottomH);
    const int viewportBottom = viewportY + viewportH;
    g_viewportH = viewportH;

    // 限制当前滚动偏移范围
    if (g_scrollY > g_maxScrollY) g_scrollY = g_maxScrollY;
    if (g_scrollY < 0) g_scrollY = 0;

    // 滚动条存在时右侧预留微空间，避免遮盖卡片边框
    int cardRightPad = (g_maxScrollY > 0) ? S(14) : 0;
    int kCardW = winW - kPadX * 2 - cardRightPad;

    // ========================================================
    // [1] 中间可滚动视口绘制 (受视口矩形精准裁剪，支持丝滑滚动)
    // ========================================================
    g.SetClip(Gdiplus::Rect(0, viewportY, winW, viewportH));

    int curY = viewportY + S(12) - g_scrollY;

    if (g_curTab == TAB_SETTINGS) {
        // ---- [Tab 0: 设置页面] ----
        // 卡片一：🎨 界面外观与主题个性化 (独立分行排布，充足高度 S(456)，彻底杜绝任何水平溢出)
        int yCard1 = curY;
        int hCard1 = S(456);
        DrawCard(g, kPadX, yCard1, kCardW, hCard1, p);
        {
            int cx = kPadX + S(20);
            int cy = yCard1 + S(16);

            SelectObject(memDC, g_fCardTitle);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kC1Title = L"🎨  界面外观与主题个性化";
            DrawSectionTitle(g, memDC, cx, cy, kC1Title, p);
            cy += S(30);

            // 1. 主题风格与动效全套预设 (一套预设 = 风格化UI + 专属高级动效)
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textSecondary);
            const wchar_t* kLblStyle = L"主题预设：";
            TextOutW(memDC, cx, cy + S(4), kLblStyle, (int)wcslen(kLblStyle));

            const struct { const wchar_t* name; UIAction act; int w; } kStylesRow1[] = {
                { L"琉璃幻彩", ACT_STYLE_0, S(130) },
                { L"极简磁吸", ACT_STYLE_1, S(130) },
                { L"莫奈睡莲", ACT_STYLE_2, S(130) },
                { L"故障艺术", ACT_STYLE_3, S(130) },
                { L"生成式·流场", ACT_STYLE_4, S(130) },
            };
            const struct { const wchar_t* name; UIAction act; int w; } kStylesRow2[] = {
                { L"现代原生", ACT_STYLE_5, S(130) },
                { L"苹果玻璃", ACT_STYLE_6, S(130) },
                { L"新野兽派", ACT_STYLE_7, S(130) },
                { L"赛博终端", ACT_STYLE_8, S(130) },
                { L"生成式·粒子星云", ACT_STYLE_9, S(130) },
            };
            const struct { const wchar_t* name; UIAction act; int w; } kStylesRow3[] = {
                { L"生成式·分形脉冲", ACT_STYLE_10, S(130) },
                { L"生成式·经典", ACT_STYLE_11, S(130) },
                { L"纸白", ACT_STYLE_12, S(130) },
                { L"墨色", ACT_STYLE_13, S(130) },
            };

            int sx = cx + S(80);
            int sy = cy;
            // 自适应药丸宽度：按可用空间均分 5 列，任何窗口宽度/DPI 下绝不水平溢出
            int pillRight = kPadX + kCardW - S(20);
            int availW = pillRight - sx;
            int gapW = S(8);
            int pillW = (availW - gapW * 4) / 5;
            if (pillW > S(200)) pillW = S(200);
            if (pillW < S(96)) pillW = S(96);
            for (const auto& item : kStylesRow1) {
                RECT r = { sx, sy, sx + pillW, sy + S(30) };
                DrawPill(g, memDC, r, g_cfg.style == (item.act - ACT_STYLE_0), item.act, item.name, p);
                RegisterScrollItem(sx, sy, pillW, S(30), item.act, viewportY, viewportBottom);
                sx += pillW + gapW;
            }
            sx = cx + S(80);
            sy += S(36);
            for (const auto& item : kStylesRow2) {
                RECT r = { sx, sy, sx + pillW, sy + S(30) };
                DrawPill(g, memDC, r, g_cfg.style == (item.act - ACT_STYLE_0), item.act, item.name, p);
                RegisterScrollItem(sx, sy, pillW, S(30), item.act, viewportY, viewportBottom);
                sx += pillW + gapW;
            }
            sx = cx + S(80);
            sy += S(36);
            for (const auto& item : kStylesRow3) {
                RECT r = { sx, sy, sx + pillW, sy + S(30) };
                DrawPill(g, memDC, r, g_cfg.style == (item.act - ACT_STYLE_0), item.act, item.name, p);
                RegisterScrollItem(sx, sy, pillW, S(30), item.act, viewportY, viewportBottom);
                sx += pillW + gapW;
            }
            sy += S(34);

            // 动态手感与视觉特性说明（随选中预设即刻动态切换）
            const wchar_t* kPresetTips[] = {
                L"✨ 琉璃幻彩：深紫底 + 粉青金渐变流动高光 · 外圈彩虹描边旋转",
                L"✨ 极简磁吸：磁吸滑块弹性跟随 · 红色呼吸光边 · 击键顿挫瞬弹",
                L"✨ 莫奈睡莲：水面色斑与晨雾光 · 选中项落笔式晕开淡入",
                L"✨ 故障艺术：RGB 错位与扫描线撕裂 · 选中项抖动撕裂",
                L"✨ 生成式·流场：流动线场与缓慢漂移的噪声纹理",
                L"✨ 现代原生 (Win11 Fluent)：系统级分层材质 · 滑行胶囊 · 天际蓝指示条",
                L"✨ 苹果玻璃 (macOS)：毛玻璃面板 · 青绿果冻胶囊 · 弹性滑动",
                L"✨ 新野兽派：粗黑边框 + 硬阴影 · 高亮按压下陷弹跳",
                L"✨ 赛博终端：荧光绿等宽字 · 扫描线与闪烁光标 · 点阵打字机",
                L"✨ 生成式·粒子星云：漂移粒子与星云光晕 · 选中项脉冲",
                L"✨ 生成式·分形脉冲：同心环脉冲扩散 · 选中项心跳光",
                L"✨ 生成式·经典：点阵流动 + 斜纹漂移 · 选中项呼吸光晕",
                L"纸白：柔和纸色与绿色高亮 · 专注日常输入",
                L"墨色：清晰墨蓝与柔和高亮 · 沉浸书写",
            };
            int tipIdx = (g_cfg.style >= 0 && g_cfg.style <= 13) ? g_cfg.style : 0;
            SelectObject(memDC, g_fSmall);
            SetTextColor(memDC, p.accent);
            TextOutW(memDC, cx + S(80), sy, kPresetTips[tipIdx], (int)wcslen(kPresetTips[tipIdx]));
            cy = sy + S(32);

            // 2. 候选字号 (单列一行，宽裕舒展绝不溢出)
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textSecondary);
            const wchar_t* kLblFont = L"候选字号：";
            TextOutW(memDC, cx, cy + S(4), kLblFont, (int)wcslen(kLblFont));

            int fx = cx + S(80);
            const struct { const wchar_t* name; UIAction act; int w; int val; } kFonts[] = {
                { L"标准 22px", ACT_FONT_22, S(100), 22 },
                { L"大字 25px", ACT_FONT_25, S(100), 25 },
                { L"超大 29px", ACT_FONT_29, S(100), 29 },
            };
            for (const auto& item : kFonts) {
                RECT r = { fx, cy, fx + item.w, cy + S(30) };
                DrawPill(g, memDC, r, g_cfg.fontSize == item.val, item.act, item.name, p);
                RegisterScrollItem(fx, cy, item.w, S(30), item.act, viewportY, viewportBottom);
                fx += item.w + S(8);
            }
            cy += S(36);

            // 3. 排版方向 (单列一行)
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textSecondary);
            const wchar_t* kLblLayout = L"排版方向：";
            TextOutW(memDC, cx, cy + S(4), kLblLayout, (int)wcslen(kLblLayout));

            int lx = cx + S(80);
            const struct { const wchar_t* name; UIAction act; int w; int val; } kLayouts[] = {
                { L"↔ 横排候选", ACT_LAYOUT_HORZ, S(110), 0 },
                { L"↕ 竖排候选", ACT_LAYOUT_VERT, S(110), 1 },
            };
            for (const auto& item : kLayouts) {
                RECT r = { lx, cy, lx + item.w, cy + S(30) };
                DrawPill(g, memDC, r, g_cfg.layoutDir == item.val, item.act, item.name, p);
                RegisterScrollItem(lx, cy, item.w, S(30), item.act, viewportY, viewportBottom);
                lx += item.w + S(8);
            }
            cy += S(36);

            // 4. 主题色彩 (单列一行)
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textSecondary);
            const wchar_t* kLblTheme = L"主题色彩：";
            TextOutW(memDC, cx, cy + S(4), kLblTheme, (int)wcslen(kLblTheme));

            int tx = cx + S(80);
            const struct { const wchar_t* name; UIAction act; int w; int val; } kThemes[] = {
                { L"💻 跟随系统", ACT_THEME_AUTO, S(100), 0 },
                { L"☀️ 浅色明亮", ACT_THEME_LIGHT, S(100), 1 },
                { L"🌙 深色夜间", ACT_THEME_DARK, S(100), 2 },
            };
            for (const auto& item : kThemes) {
                RECT r = { tx, cy, tx + item.w, cy + S(30) };
                DrawPill(g, memDC, r, g_cfg.theme == item.val, item.act, item.name, p);
                RegisterScrollItem(tx, cy, item.w, S(30), item.act, viewportY, viewportBottom);
                tx += item.w + S(8);
            }
            cy += S(36);

            // 5. 候选词数 (单列一行)
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textSecondary);
            const wchar_t* kLblCand = L"候选词数：";
            TextOutW(memDC, cx, cy + S(4), kLblCand, (int)wcslen(kLblCand));

            int cnx = cx + S(80);
            const struct { const wchar_t* name; UIAction act; int w; int val; } kCands[] = {
                { L"5 项", ACT_CAND_5, S(80), 5 },
                { L"7 项 (推荐)", ACT_CAND_7, S(110), 7 },
                { L"9 项", ACT_CAND_9, S(80), 9 },
            };
            for (const auto& item : kCands) {
                RECT r = { cnx, cy, cnx + item.w, cy + S(30) };
                DrawPill(g, memDC, r, g_cfg.candPerPage == item.val, item.act, item.name, p);
                RegisterScrollItem(cnx, cy, item.w, S(30), item.act, viewportY, viewportBottom);
                cnx += item.w + S(8);
            }
            cy += S(38);

            // 6. 动效开关 Checkbox (合为一体后，动效手感完全随选中预设绑定，此处仅为主开关)
            DrawCheckbox(g, cx, cy + S(2), g_cfg.anim, true, ACT_CHK_ANIM, p);
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kAnimTxt = L"开启灵动动态效果 (常驻 60fps 轨道流光/呼吸 + 击键冲量能量叠加；关闭时纯静态)";
            TextOutW(memDC, cx + S(30), cy + S(2), kAnimTxt, (int)wcslen(kAnimTxt));
            RegisterScrollItem(cx, cy, kCardW - S(40), S(26), ACT_CHK_ANIM, viewportY, viewportBottom);
            cy += S(34);
        }
        curY = yCard1 + hCard1 + S(14);

        // 卡片二：✍ 输入习惯与拼音模糊音 (充足高度 S(344)，彻底防止选项溢出)
        int yCard2 = curY;
        int hCard2 = S(344);
        DrawCard(g, kPadX, yCard2, kCardW, hCard2, p);
        {
            int cx = kPadX + S(20);
            int cy = yCard2 + S(16);

            SelectObject(memDC, g_fCardTitle);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kC2Title = L"✍  输入习惯与拼音模糊音";
            DrawSectionTitle(g, memDC, cx, cy, kC2Title, p);
            cy += S(32);

            // 二元词语联想
            DrawCheckbox(g, cx, cy + S(2), g_cfg.assoc, true, ACT_CHK_ASSOC, p);
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kAssocTxt = L"启用二元词语联想 (单字/词语上屏后，按 Tab 键可快速补全下一词)";
            TextOutW(memDC, cx + S(30), cy + S(2), kAssocTxt, (int)wcslen(kAssocTxt));
            RegisterScrollItem(cx, cy, kCardW - S(40), S(26), ACT_CHK_ASSOC, viewportY, viewportBottom);
            cy += S(32);

            // 成对标点与光标置中
            DrawCheckbox(g, cx, cy + S(2), g_cfg.smartPunct, true, ACT_CHK_SMART_PUNCT, p);
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kSmartPunctTxt = L"成对标点智能匹配 (输入“”‘’《》（）【】自动补全并将光标居中)";
            TextOutW(memDC, cx + S(30), cy + S(2), kSmartPunctTxt, (int)wcslen(kSmartPunctTxt));
            RegisterScrollItem(cx, cy, kCardW - S(40), S(26), ACT_CHK_SMART_PUNCT, viewportY, viewportBottom);
            cy += S(34);

            // 分割线
            Gdiplus::Pen pDiv(ToGdiplusColor(p.divider), 1.0f);
            g.DrawLine(&pDiv, (float)cx, (float)cy, (float)(kPadX + kCardW - S(20)), (float)cy);
            cy += S(12);

            // 模糊音总开关与快捷操作
            DrawCheckbox(g, cx, cy + S(2), g_cfg.fuzzyEnabled, true, ACT_CHK_FUZZY_ENABLE, p);
            SelectObject(memDC, g_fTextBold);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kFuzzyHead = L"拼音模糊音支持";
            TextOutW(memDC, cx + S(30), cy + S(2), kFuzzyHead, (int)wcslen(kFuzzyHead));
            RegisterScrollItem(cx, cy, S(160), S(26), ACT_CHK_FUZZY_ENABLE, viewportY, viewportBottom);

            int fBtnW = S(86);
            int bx = kPadX + kCardW - S(20) - (fBtnW * 3 + S(16));
            RECT rRec = { bx, cy - S(2), bx + fBtnW, cy + S(26) };
            DrawFluentButton(g, memDC, rRec, false, ACT_BTN_FUZZY_REC, L"推荐预设", p);
            RegisterScrollItem(bx, cy - S(2), fBtnW, S(28), ACT_BTN_FUZZY_REC, viewportY, viewportBottom);
            bx += fBtnW + S(8);

            RECT rAll = { bx, cy - S(2), bx + fBtnW, cy + S(26) };
            DrawFluentButton(g, memDC, rAll, false, ACT_BTN_FUZZY_ALL, L"全部勾选", p);
            RegisterScrollItem(bx, cy - S(2), fBtnW, S(28), ACT_BTN_FUZZY_ALL, viewportY, viewportBottom);
            bx += fBtnW + S(8);

            RECT rNone = { bx, cy - S(2), bx + fBtnW, cy + S(26) };
            DrawFluentButton(g, memDC, rNone, false, ACT_BTN_FUZZY_NONE, L"全部清空", p);
            RegisterScrollItem(bx, cy - S(2), fBtnW, S(28), ACT_BTN_FUZZY_NONE, viewportY, viewportBottom);
            cy += S(38);

            bool fen = g_cfg.fuzzyEnabled;
            const struct { const wchar_t* txt; bool* val; UIAction act; } kFuzzies[] = {
                { L"平翘舌  z ↔ zh", &g_cfg.fuzzy_zh_z, ACT_FUZZY_ZH_Z },
                { L"平翘舌  c ↔ ch", &g_cfg.fuzzy_ch_c, ACT_FUZZY_CH_C },
                { L"平翘舌  s ↔ sh", &g_cfg.fuzzy_sh_s, ACT_FUZZY_SH_S },
                { L"鼻边音  n ↔ l",  &g_cfg.fuzzy_nl,   ACT_FUZZY_NL },
                { L"前后鼻  an ↔ ang", &g_cfg.fuzzy_an_ang, ACT_FUZZY_AN_ANG },
                { L"前后鼻  en ↔ eng", &g_cfg.fuzzy_en_eng, ACT_FUZZY_EN_ENG },
                { L"前后鼻  in ↔ ing", &g_cfg.fuzzy_in_ing, ACT_FUZZY_IN_ING },
                { L"复合音  ian ↔ iang", &g_cfg.fuzzy_ian_iang, ACT_FUZZY_IAN_IANG },
                { L"复合音  uan ↔ uang", &g_cfg.fuzzy_uan_uang, ACT_FUZZY_UAN_UANG },
                { L"唇齿音  f ↔ h",  &g_cfg.fuzzy_fh,   ACT_FUZZY_FH },
                { L"边卷舌  r ↔ l",  &g_cfg.fuzzy_rl,   ACT_FUZZY_RL },
            };

            int colW = (kCardW - S(40)) / 3;
            int rowH = S(32);
            for (int i = 0; i < 11; ++i) {
                int col = i % 3;
                int row = i / 3;
                int fx = cx + col * colW;
                int fy = cy + row * rowH;

                DrawCheckbox(g, fx, fy + S(2), *kFuzzies[i].val, fen, kFuzzies[i].act, p);
                SelectObject(memDC, g_fText);
                SetTextColor(memDC, fen ? p.textSecondary : p.textTertiary);
                TextOutW(memDC, fx + S(28), fy + S(2), kFuzzies[i].txt, (int)wcslen(kFuzzies[i].txt));
                RegisterScrollItem(fx, fy, colW - S(10), rowH, kFuzzies[i].act, viewportY, viewportBottom);
            }
        }
        curY = yCard2 + hCard2 + S(14);

        // 卡片三：📊 词库记忆与数据维护 (充足高度 S(216)，完全包裹所有按钮)
        int yCard3 = curY;
        int hCard3 = S(216);
        DrawCard(g, kPadX, yCard3, kCardW, hCard3, p);
        {
            int cx = kPadX + S(20);
            int cy = yCard3 + S(16);

            SelectObject(memDC, g_fCardTitle);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kC3Title = L"📊  词库记忆与数据维护";
            DrawSectionTitle(g, memDC, cx, cy, kC3Title, p);

            std::wstring uWordsFile = g_dataDir + L"\\tip_user_words.tsv";
            std::wstring uBigramsFile = g_dataDir + L"\\tip_user_bigrams.tsv";
            size_t wCnt = CountTsvLines(uWordsFile);
            size_t bCnt = CountTsvLines(uBigramsFile);

            wchar_t buf[128];
            swprintf_s(buf, L"自造词库已记忆：%zu 条词条    二元搭配习惯：%zu 组", wCnt, bCnt);
            SelectObject(memDC, g_fSmall);
            SetTextColor(memDC, p.textSecondary);
            TextOutW(memDC, cx, cy + S(30), buf, (int)wcslen(buf));

            int by1 = cy + S(56);
            int bW1 = S(230);
            int bW2 = S(180);
            int bH = S(34);
            RECT rImport = { cx, by1, cx + bW1, by1 + bH };
            DrawFluentButton(g, memDC, rImport, false, ACT_BTN_IMPORT_WORDS, L"📥 导入外部词库 (搜狗/微软)", p);
            RegisterScrollItem(cx, by1, bW1, bH, ACT_BTN_IMPORT_WORDS, viewportY, viewportBottom);

            RECT rExport = { cx + bW1 + S(16), by1, cx + bW1 + S(16) + bW2, by1 + bH };
            DrawFluentButton(g, memDC, rExport, false, ACT_BTN_EXPORT_WORDS, L"📤 导出备份我的词库", p);
            RegisterScrollItem(cx + bW1 + S(16), by1, bW2, bH, ACT_BTN_EXPORT_WORDS, viewportY, viewportBottom);

            int by2 = by1 + S(44);
            RECT rOpen = { cx, by2, cx + bW2, by2 + bH };
            DrawFluentButton(g, memDC, rOpen, false, ACT_BTN_OPEN_DIR, L"📁 打开数据目录", p);
            RegisterScrollItem(cx, by2, bW2, bH, ACT_BTN_OPEN_DIR, viewportY, viewportBottom);

            RECT rClear = { cx + bW2 + S(16), by2, cx + bW2 * 2 + S(16), by2 + bH };
            DrawFluentButton(g, memDC, rClear, false, ACT_BTN_CLEAR_WORDS, L"🗑 清空用户记忆", p);
            RegisterScrollItem(cx + bW2 + S(16), by2, bW2, bH, ACT_BTN_CLEAR_WORDS, viewportY, viewportBottom);
        }
        curY = yCard3 + hCard3 + S(16);

        int totalH = curY - (viewportY + S(12) - g_scrollY);
        g_totalContentH = totalH;
        g_maxScrollY = (std::max)(0, totalH - viewportH + S(24));

    } else {
        // ---- [Tab 1: 绿色安装与维护页面] ----
        // 卡片一：系统部署状态与路径
        int yCard1 = curY;
        int hCard1 = S(170);
        DrawCard(g, kPadX, yCard1, kCardW, hCard1, p);
        {
            int cx = kPadX + S(20);
            int cy = yCard1 + S(18);

            SelectObject(memDC, g_fCardTitle);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kC1 = L"📌  输入法部署状态与安装位置";
            DrawSectionTitle(g, memDC, cx, cy, kC1, p);
            cy += S(32);

            // 状态指示小圆点与文本
            float dotR = (float)S(5);
            float dotX = (float)cx;
            float dotY = (float)(cy + S(6));
            Gdiplus::SolidBrush dotBrush(isInstalled ? ToGdiplusColor(p.greenStatus) : Gdiplus::Color(255, 160, 160, 160));
            g.FillEllipse(&dotBrush, dotX, dotY, dotR * 2, dotR * 2);

            SelectObject(memDC, g_fTextBold);
            SetTextColor(memDC, isInstalled ? p.greenStatus : p.textSecondary);
            const wchar_t* statusTxt = isInstalled ? L"输入法已就绪 (已安装至系统并在语言栏生效)" : L"尚未安装到本系统";
            TextOutW(memDC, cx + S(18), cy + S(1), statusTxt, (int)wcslen(statusTxt));
            cy += S(28);

            std::wstring dstDir = GetTargetInstallDir();
            wchar_t bufPath[256];
            swprintf_s(bufPath, L"部署目标目录：%s", dstDir.c_str());
            SelectObject(memDC, g_fSmall);
            SetTextColor(memDC, p.textTertiary);
            TextOutW(memDC, cx, cy, bufPath, (int)wcslen(bufPath));
            cy += S(24);

            const wchar_t* tipArch = L"运行架构：Windows x64 原生 TSF TIP | 纯 C++ 零外部依赖 | 冷启动 < 10ms | 内存 < 10MB";
            TextOutW(memDC, cx, cy, tipArch, (int)wcslen(tipArch));
        }
        curY = yCard1 + hCard1 + S(14);

        // 卡片二：核心快捷操作
        int yCard2 = curY;
        int hCard2 = S(224);
        DrawCard(g, kPadX, yCard2, kCardW, hCard2, p);
        {
            int cx = kPadX + S(20);
            int cy = yCard2 + S(18);

            SelectObject(memDC, g_fCardTitle);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kC2 = L"⚡  快捷操作";
            DrawSectionTitle(g, memDC, cx, cy, kC2, p);
            cy += S(36);

            int bW = kCardW - S(40);
            int bH = S(40);

            // ① 一键安装 / 覆盖更新
            const wchar_t* instTxt = isInstalled ? L"🔄 一键覆盖更新 / 重新部署输入法到系统" : L"🚀 一键安装到系统 (推荐，免命令行便携安装)";
            RECT rInst = { cx, cy, cx + bW, cy + bH };
            DrawFluentButton(g, memDC, rInst, true, ACT_SETUP_INSTALL, instTxt, p);
            RegisterScrollItem(cx, cy, bW, bH, ACT_SETUP_INSTALL, viewportY, viewportBottom);
            cy += bH + S(12);

            // ② 打开安装目录 & 刷新状态
            int subW = (bW - S(12)) / 2;
            RECT rDir = { cx, cy, cx + subW, cy + bH };
            DrawFluentButton(g, memDC, rDir, false, ACT_SETUP_OPEN_TARGET_DIR, L"📁 打开本地安装目录", p);
            RegisterScrollItem(cx, cy, subW, bH, ACT_SETUP_OPEN_TARGET_DIR, viewportY, viewportBottom);

            RECT rRef = { cx + subW + S(12), cy, cx + bW, cy + bH };
            DrawFluentButton(g, memDC, rRef, false, ACT_SETUP_REFRESH, L"🔄 重新检测安装状态", p);
            RegisterScrollItem(cx + subW + S(12), cy, subW, bH, ACT_SETUP_REFRESH, viewportY, viewportBottom);
            cy += bH + S(12);

            // ③ 一键安全卸载
            RECT rUninst = { cx, cy, cx + bW, cy + bH };
            DrawFluentButton(g, memDC, rUninst, false, ACT_SETUP_UNINSTALL, L"🗑 一键安全卸载 MMfree 输入法", p);
            RegisterScrollItem(cx, cy, bW, bH, ACT_SETUP_UNINSTALL, viewportY, viewportBottom);
        }
        curY = yCard2 + hCard2 + S(14);

        // 卡片三：快捷指引
        int yCard3 = curY;
        int hCard3 = S(248);
        DrawCard(g, kPadX, yCard3, kCardW, hCard3, p);
        {
            int cx = kPadX + S(20);
            int cy = yCard3 + S(18);

            SelectObject(memDC, g_fCardTitle);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kC3 = L"💡  日常使用与高阶模式速查";
            DrawSectionTitle(g, memDC, cx, cy, kC3, p);
            cy += S(32);

            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textSecondary);
            const wchar_t* tips[] = {
                L"• 切换输入法：按 Win + 空格 键在已安装的输入法之间自由轮换；",
                L"• 中英快速切换：单按一次 Shift 键立即在中英文模式间无缝切换；",
                L"• 智能成对标点：输入 “” ‘’ 《》 （） 【】 自动补全并精准将插入光标置中；",
                L"• V 模式即时计算：输入 v1+2*3 或 v2^10 或 v((2+3)*4)/(5-3) 即时输出纯数值与完整等式；",
                L"• V 模式动态日期：输入 vrq (日期)、vsj (时间)、vnow (当前时间戳)、vxq (星期几) 即刻生成；",
                L"• V 模式大写金额：输入 v1234.56 即刻输出「壹仟贰佰叁拾肆元伍角陆分」。",
            };
            for (const auto* t : tips) {
                TextOutW(memDC, cx, cy, t, (int)wcslen(t));
                cy += S(28);
            }
        }
        curY = yCard3 + hCard3 + S(16);

        int totalH = curY - (viewportY + S(12) - g_scrollY);
        g_totalContentH = totalH;
        g_maxScrollY = (std::max)(0, totalH - viewportH + S(24));
    }

    // 视口裁剪复位
    g.ResetClip();

    // ========================================================
    // [2] 一体化沉浸式 Sticky Header 顶部栏 (固定于 y: 0 ~ kTopH)
    // ========================================================
    {
        RECT rcHead = { 0, 0, winW, kTopH };
        HBRUSH brHead = CreateSolidBrush(p.bgWnd);
        FillRect(memDC, &rcHead, brHead);
        DeleteObject(brHead);

        Gdiplus::Pen pDiv(ToGdiplusColor(p.divider), 1.0f);
        g.DrawLine(&pDiv, 0.0f, (float)kTopH, (float)winW, (float)kTopH);

        int btnW = S(48), btnH = S(36);
        int closeX = winW - btnW;
        int minX = closeX - btnW;

        // 最小化按钮
        if (g_hoverAct == ACT_WIN_MIN) {
            RECT r = { minX, 0, minX + btnW, btnH };
            HBRUSH br = CreateSolidBrush(p.winBtnHover);
            FillRect(memDC, &r, br);
            DeleteObject(br);
        }
        Gdiplus::Pen penSym(ToGdiplusColor(p.textPrimary), 1.2f);
        g.DrawLine(&penSym, (float)(minX + S(19)), (float)(btnH / 2), (float)(minX + btnW - S(19)), (float)(btnH / 2));
        RegisterItem(minX, 0, btnW, btnH, ACT_WIN_MIN);

        // 关闭按钮
        if (g_hoverAct == ACT_WIN_CLOSE) {
            RECT r = { closeX, 0, closeX + btnW, btnH };
            HBRUSH br = CreateSolidBrush(g_pressedAct == ACT_WIN_CLOSE ? p.winClosePress : p.winCloseHover);
            FillRect(memDC, &r, br);
            DeleteObject(br);
        }
        Gdiplus::Pen penClose(g_hoverAct == ACT_WIN_CLOSE ? Gdiplus::Color(255, 255, 255, 255) : ToGdiplusColor(p.textPrimary), 1.2f);
        penClose.SetStartCap(Gdiplus::LineCapRound);
        penClose.SetEndCap(Gdiplus::LineCapRound);
        float cxClose = (float)(closeX + btnW / 2);
        float cyClose = (float)(btnH / 2);
        float d = (float)S(5);
        g.DrawLine(&penClose, cxClose - d, cyClose - d, cxClose + d, cyClose + d);
        g.DrawLine(&penClose, cxClose + d, cyClose - d, cxClose - d, cyClose + d);
        RegisterItem(closeX, 0, btnW, btnH, ACT_WIN_CLOSE);

        // 左侧 Logo + 标题
        int iconX = kPadX, iconY = S(14), iconSz = S(40);
        {
            Gdiplus::GraphicsPath path;
            float rad = (float)S(9);
            float fx = (float)iconX, fy = (float)iconY, fw = (float)iconSz, fh = (float)iconSz;
            float d = rad * 2.0f;
            path.AddArc(fx, fy, d, d, 180, 90);
            path.AddArc(fx + fw - d, fy, d, d, 270, 90);
            path.AddArc(fx + fw - d, fy + fh - d, d, d, 0, 90);
            path.AddArc(fx, fy + fh - d, d, d, 90, 90);
            path.CloseFigure();
            Gdiplus::LinearGradientBrush br(Gdiplus::RectF(fx, fy, fw, fh),
                                            ToGdiplusColor(p.accent), ToGdiplusColor(p.accent2), 45.0f);
            g.FillPath(&br, &path);
        }
        SelectObject(memDC, g_fTitle);
        SetTextColor(memDC, RGB(255, 255, 255));
        SetBkMode(memDC, TRANSPARENT);
        RECT rM = { iconX, iconY - S(2), iconX + iconSz, iconY + iconSz };
        DrawTextW(memDC, L"M", 1, &rM, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        SelectObject(memDC, g_fTitle);
        SetTextColor(memDC, p.textPrimary);
        const wchar_t* kTitleTxt = L"MMfree 拼音输入法";
        TextOutW(memDC, iconX + iconSz + S(12), iconY, kTitleTxt, (int)wcslen(kTitleTxt));

        SelectObject(memDC, g_fSubTitle);
        SetTextColor(memDC, p.textTertiary);
        const wchar_t* kSubTxt = L"单文件便携绿色版 · MatMul-free 纯 Win32 极客引擎";
        TextOutW(memDC, iconX + iconSz + S(13), iconY + S(24), kSubTxt, (int)wcslen(kSubTxt));

        // 顶部一体化导航 Tabs（自适应宽度，绝不与左侧标题/右侧窗口按钮重合）
        int tabH = S(32);
        int tabY = S(18);
        int tabRight = minX - S(14);
        int titleEnd = iconX + iconSz + S(12) + S(300);   // 标题+副标题大致右界
        int availTabs = tabRight - titleEnd - S(16);
        int tabW = (availTabs - S(8)) / 2;
        if (tabW > S(122)) tabW = S(122);
        if (tabW < S(92)) tabW = S(92);
        int tab2X = tabRight - tabW;
        int tab1X = tab2X - S(8) - tabW;

        RECT rTab1 = { tab1X, tabY, tab1X + tabW, tabY + tabH };
        DrawPill(g, memDC, rTab1, g_curTab == TAB_SETUP, ACT_TAB_SETUP, L"🚀 安装与维护", p);
        RegisterItem(tab1X, tabY, tabW, tabH, ACT_TAB_SETUP);

        RECT rTab2 = { tab2X, tabY, tab2X + tabW, tabY + tabH };
        DrawPill(g, memDC, rTab2, g_curTab == TAB_SETTINGS, ACT_TAB_SETTINGS, L"⚙️ 个性化设置", p);
        RegisterItem(tab2X, tabY, tabW, tabH, ACT_TAB_SETTINGS);
    }

    // ========================================================
    // [3] Sticky Footer 底部固定操作栏 (固定于 y: winH - kBottomH ~ winH)
    // ========================================================
    {
        int by = winH - kBottomH;
        RECT rcFoot = { 0, by, winW, winH };
        HBRUSH brFoot = CreateSolidBrush(p.bgWnd);
        FillRect(memDC, &rcFoot, brFoot);
        DeleteObject(brFoot);

        Gdiplus::Pen pDiv(ToGdiplusColor(p.divider), 1.0f);
        g.DrawLine(&pDiv, 0.0f, (float)by, (float)winW, (float)by);

        int btnY = by + S(16);
        if (g_curTab == TAB_SETTINGS) {
            int saveW = S(154), saveH = S(40);
            int saveX = winW - kPadX - saveW;
            RECT rSave = { saveX, btnY, saveX + saveW, btnY + saveH };
            DrawFluentButton(g, memDC, rSave, true, ACT_BTN_SAVE, L"保存并应用", p);
            RegisterItem(saveX, btnY, saveW, saveH, ACT_BTN_SAVE);

            int cancelW = S(96), cancelH = S(40);
            int cancelX = saveX - cancelW - S(14);
            RECT rCancel = { cancelX, btnY, cancelX + cancelW, btnY + cancelH };
            DrawFluentButton(g, memDC, rCancel, false, ACT_BTN_CANCEL, L"退出", p);
            RegisterItem(cancelX, btnY, cancelW, cancelH, ACT_BTN_CANCEL);
        } else {
            int cancelW = S(120), cancelH = S(40);
            int cancelX = winW - kPadX - cancelW;
            RECT rCancel = { cancelX, btnY, cancelX + cancelW, btnY + cancelH };
            DrawFluentButton(g, memDC, rCancel, false, ACT_BTN_CANCEL, L"关闭向导", p);
            RegisterItem(cancelX, btnY, cancelW, cancelH, ACT_BTN_CANCEL);
        }
    }

    // ========================================================
    // [4] 精致 Win11 Fluent 细窄滚动条 (仅在内容超出视口时呈现)
    // ========================================================
    if (g_maxScrollY > 0) {
        int trackX = winW - S(9);
        int trackW = S(5);
        int trackY = viewportY + S(4);
        int trackH = viewportH - S(8);

        int thumbH = (std::max)(S(36), (int)((float)viewportH / (float)g_totalContentH * (float)trackH));
        int thumbY = trackY + (int)((float)g_scrollY / (float)g_maxScrollY * (float)(trackH - thumbH));
        g_rcScrollThumb = { trackX - S(4), thumbY, trackX + trackW + S(4), thumbY + thumbH };

        BYTE alpha = (g_isDraggingThumb || g_hoverAct == ACT_SCROLL_THUMB) ? 190 : 100;
        FillRoundRect(g, (float)trackX, (float)thumbY, (float)trackW, (float)thumbH, (float)(trackW / 2.0f),
                      ToGdiplusColor(p.textTertiary, alpha));
        RegisterItem(trackX - S(4), thumbY, trackW + S(8), thumbH, ACT_SCROLL_THUMB);
    } else {
        g_rcScrollThumb = { 0, 0, 0, 0 };
    }

    // 双缓冲极速呈现 (彻底防止重影与撕裂)
    BitBlt(hdc, 0, 0, winW, winH, memDC, 0, 0, SRCCOPY);

    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

static UIAction HitTest(int x, int y) {
    for (const auto& item : g_items) {
        if (x >= item.rect.left && x <= item.rect.right &&
            y >= item.rect.top && y <= item.rect.bottom) {
            return item.action;
        }
    }
    return ACT_NONE;
}

// ---------------- 窗口回调 ----------------
static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        typedef UINT (WINAPI *GetDpiForWindowFunc)(HWND);
        HMODULE hUser = GetModuleHandleW(L"user32.dll");
        auto pGetDpi = (GetDpiForWindowFunc)GetProcAddress(hUser, "GetDpiForWindow");
        if (pGetDpi) {
            UINT dpi = pGetDpi(hWnd);
            g_scale = (float)dpi / 96.0f;
            if (g_scale < 1.0f) g_scale = 1.0f;
        }
        RecreateFonts();
        ApplyDwmWindowAttributes(hWnd, IsCurrentDark());
        break;
    }

    case WM_DPICHANGED: {
        UINT newDpi = HIWORD(wp);
        g_scale = (float)newDpi / 96.0f;
        RecreateFonts();
        RECT* prc = (RECT*)lp;
        SetWindowPos(hWnd, nullptr, prc->left, prc->top,
                     prc->right - prc->left, prc->bottom - prc->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0;
    }

    case WM_SIZE: {
        InvalidateRect(hWnd, nullptr, TRUE);
        return 0;
    }

    case WM_GETMINMAXINFO: {
        MINMAXINFO* mmi = (MINMAXINFO*)lp;
        mmi->ptMinTrackSize.x = S(680);
        mmi->ptMinTrackSize.y = S(500);
        return 0;
    }

    case WM_MOUSEWHEEL: {
        if (g_maxScrollY > 0) {
            short zDelta = (short)HIWORD(wp);
            int step = S(56);
            int newScroll = g_scrollY - (zDelta / WHEEL_DELTA) * step;
            newScroll = (std::max)(0, (std::min)(g_maxScrollY, newScroll));
            if (newScroll != g_scrollY) {
                g_scrollY = newScroll;
                InvalidateRect(hWnd, nullptr, FALSE);
            }
        }
        return 0;
    }

    case WM_NCCALCSIZE: {
        if (wp == TRUE) return 0;
        break;
    }

    case WM_NCHITTEST: {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        ScreenToClient(hWnd, &pt);
        RECT rc;
        GetClientRect(hWnd, &rc);
        int w = rc.right - rc.left;
        int h = rc.bottom - rc.top;
        int b = S(6);

        if (pt.y < b && pt.x < b) return HTTOPLEFT;
        if (pt.y < b && pt.x > w - b) return HTTOPRIGHT;
        if (pt.y < b) return HTTOP;
        if (pt.y > h - b && pt.x < b) return HTBOTTOMLEFT;
        if (pt.y > h - b && pt.x > w - b) return HTBOTTOMRIGHT;
        if (pt.y > h - b) return HTBOTTOM;
        if (pt.x < b) return HTLEFT;
        if (pt.x > w - b) return HTRIGHT;

        if (pt.x >= w - S(100) && pt.y < S(40)) return HTCLIENT;
        if (pt.y < S(60)) return HTCAPTION;
        return HTCLIENT;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        RenderUI(hWnd, hdc, rc.right - rc.left, rc.bottom - rc.top);
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_MOUSEMOVE: {
        int x = (int)(short)LOWORD(lp);
        int y = (int)(short)HIWORD(lp);
        if (g_isDraggingThumb) {
            int deltaY = y - g_dragStartMouseY;
            int trackH = g_viewportH - S(8);
            int thumbH = g_rcScrollThumb.bottom - g_rcScrollThumb.top;
            int availTrack = trackH - thumbH;
            if (availTrack > 0) {
                int newScroll = g_dragStartScrollY + (int)((float)deltaY / (float)availTrack * (float)g_maxScrollY);
                newScroll = (std::max)(0, (std::min)(g_maxScrollY, newScroll));
                if (newScroll != g_scrollY) {
                    g_scrollY = newScroll;
                    InvalidateRect(hWnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        UIAction act = HitTest(x, y);
        if (act != g_hoverAct) {
            g_hoverAct = act;
            InvalidateRect(hWnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hWnd, 0 };
        TrackMouseEvent(&tme);
        return 0;
    }

    case WM_MOUSELEAVE: {
        if (g_hoverAct != ACT_NONE) {
            g_hoverAct = ACT_NONE;
            InvalidateRect(hWnd, nullptr, FALSE);
        }
        return 0;
    }

    case WM_LBUTTONDOWN: {
        int x = (int)(short)LOWORD(lp);
        int y = (int)(short)HIWORD(lp);
        RECT rcClient;
        GetClientRect(hWnd, &rcClient);
        int winW = rcClient.right - rcClient.left;
        int winH = rcClient.bottom - rcClient.top;

        // 检查是否点在滚动条轨道或滑块上
        if (g_maxScrollY > 0 && x >= winW - S(20)) {
            if (y >= g_rcScrollThumb.top && y <= g_rcScrollThumb.bottom) {
                g_isDraggingThumb = true;
                g_dragStartMouseY = y;
                g_dragStartScrollY = g_scrollY;
                SetCapture(hWnd);
                InvalidateRect(hWnd, nullptr, FALSE);
                return 0;
            } else if (y >= S(68) && y < winH - S(72)) {
                if (y < g_rcScrollThumb.top) {
                    g_scrollY = (std::max)(0, g_scrollY - g_viewportH + S(30));
                } else if (y > g_rcScrollThumb.bottom) {
                    g_scrollY = (std::min)(g_maxScrollY, g_scrollY + g_viewportH - S(30));
                }
                InvalidateRect(hWnd, nullptr, FALSE);
                return 0;
            }
        }
        g_pressedAct = HitTest(x, y);
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0;
    }

    case WM_LBUTTONUP: {
        if (g_isDraggingThumb) {
            g_isDraggingThumb = false;
            ReleaseCapture();
            InvalidateRect(hWnd, nullptr, FALSE);
            return 0;
        }
        int x = (int)(short)LOWORD(lp);
        int y = (int)(short)HIWORD(lp);
        UIAction act = HitTest(x, y);
        UIAction trigger = (act == g_pressedAct) ? act : ACT_NONE;
        g_pressedAct = ACT_NONE;

        if (trigger != ACT_NONE) {
            switch (trigger) {
            case ACT_WIN_MIN:
                ShowWindow(hWnd, SW_MINIMIZE);
                break;
            case ACT_WIN_CLOSE:
            case ACT_BTN_CANCEL:
                DestroyWindow(hWnd);
                break;

            case ACT_TAB_SETTINGS:
                g_curTab = TAB_SETTINGS;
                g_scrollY = 0;
                ApplyDwmWindowAttributes(hWnd, IsCurrentDark());
                break;
            case ACT_TAB_SETUP:
                g_curTab = TAB_SETUP;
                g_scrollY = 0;
                ApplyDwmWindowAttributes(hWnd, IsCurrentDark());
                break;

            // 风格预设：内部 id 0–13 与网页一致（显示编号 1–14）
            case ACT_STYLE_0: g_cfg.style = 0; break;
            case ACT_STYLE_1: g_cfg.style = 1; break;
            case ACT_STYLE_2: g_cfg.style = 2; break;
            case ACT_STYLE_3: g_cfg.style = 3; break;
            case ACT_STYLE_4: g_cfg.style = 4; break;
            case ACT_STYLE_5: g_cfg.style = 5; break;
            case ACT_STYLE_6: g_cfg.style = 6; break;
            case ACT_STYLE_7: g_cfg.style = 7; break;
            case ACT_STYLE_8: g_cfg.style = 8; break;
            case ACT_STYLE_9: g_cfg.style = 9; break;
            case ACT_STYLE_10: g_cfg.style = 10; break;
            case ACT_STYLE_11: g_cfg.style = 11; break;
            case ACT_STYLE_12: g_cfg.style = 12; break;
            case ACT_STYLE_13: g_cfg.style = 13; break;

            case ACT_THEME_AUTO:
                g_cfg.theme = 0;
                ApplyDwmWindowAttributes(hWnd, IsCurrentDark());
                break;
            case ACT_THEME_LIGHT:
                g_cfg.theme = 1;
                ApplyDwmWindowAttributes(hWnd, false);
                break;
            case ACT_THEME_DARK:
                g_cfg.theme = 2;
                ApplyDwmWindowAttributes(hWnd, true);
                break;

            case ACT_CAND_5: g_cfg.candPerPage = 5; break;
            case ACT_CAND_7: g_cfg.candPerPage = 7; break;
            case ACT_CAND_9: g_cfg.candPerPage = 9; break;

            case ACT_FONT_22: g_cfg.fontSize = 22; break;
            case ACT_FONT_25: g_cfg.fontSize = 25; break;
            case ACT_FONT_29: g_cfg.fontSize = 29; break;

            case ACT_LAYOUT_HORZ: g_cfg.layoutDir = 0; break;
            case ACT_LAYOUT_VERT: g_cfg.layoutDir = 1; break;

            case ACT_CHK_ANIM: g_cfg.anim = !g_cfg.anim; break;
            case ACT_ANIM_PRESET_0: g_cfg.animPreset = 0; break;
            case ACT_ANIM_PRESET_1: g_cfg.animPreset = 1; break;
            case ACT_ANIM_PRESET_2: g_cfg.animPreset = 2; break;
            case ACT_ANIM_PRESET_3: g_cfg.animPreset = 3; break;
            case ACT_CHK_SMART_PUNCT: g_cfg.smartPunct = !g_cfg.smartPunct; break;
            case ACT_CHK_ASSOC: g_cfg.assoc = !g_cfg.assoc; break;
            case ACT_CHK_FUZZY_ENABLE: g_cfg.fuzzyEnabled = !g_cfg.fuzzyEnabled; break;

            case ACT_BTN_FUZZY_REC:
                g_cfg.fuzzy_zh_z = g_cfg.fuzzy_ch_c = g_cfg.fuzzy_sh_s = g_cfg.fuzzy_nl = true;
                g_cfg.fuzzy_an_ang = g_cfg.fuzzy_en_eng = g_cfg.fuzzy_in_ing = true;
                g_cfg.fuzzy_ian_iang = g_cfg.fuzzy_uan_uang = true;
                g_cfg.fuzzy_fh = g_cfg.fuzzy_rl = false;
                break;

            case ACT_BTN_FUZZY_ALL:
                g_cfg.fuzzy_zh_z = g_cfg.fuzzy_ch_c = g_cfg.fuzzy_sh_s = g_cfg.fuzzy_nl = true;
                g_cfg.fuzzy_an_ang = g_cfg.fuzzy_en_eng = g_cfg.fuzzy_in_ing = true;
                g_cfg.fuzzy_ian_iang = g_cfg.fuzzy_uan_uang = g_cfg.fuzzy_fh = g_cfg.fuzzy_rl = true;
                break;

            case ACT_BTN_FUZZY_NONE:
                g_cfg.fuzzy_zh_z = g_cfg.fuzzy_ch_c = g_cfg.fuzzy_sh_s = g_cfg.fuzzy_nl = false;
                g_cfg.fuzzy_an_ang = g_cfg.fuzzy_en_eng = g_cfg.fuzzy_in_ing = false;
                g_cfg.fuzzy_ian_iang = g_cfg.fuzzy_uan_uang = g_cfg.fuzzy_fh = g_cfg.fuzzy_rl = false;
                break;

            case ACT_FUZZY_ZH_Z: if (g_cfg.fuzzyEnabled) g_cfg.fuzzy_zh_z = !g_cfg.fuzzy_zh_z; break;
            case ACT_FUZZY_CH_C: if (g_cfg.fuzzyEnabled) g_cfg.fuzzy_ch_c = !g_cfg.fuzzy_ch_c; break;
            case ACT_FUZZY_SH_S: if (g_cfg.fuzzyEnabled) g_cfg.fuzzy_sh_s = !g_cfg.fuzzy_sh_s; break;
            case ACT_FUZZY_NL: if (g_cfg.fuzzyEnabled) g_cfg.fuzzy_nl = !g_cfg.fuzzy_nl; break;
            case ACT_FUZZY_AN_ANG: if (g_cfg.fuzzyEnabled) g_cfg.fuzzy_an_ang = !g_cfg.fuzzy_an_ang; break;
            case ACT_FUZZY_EN_ENG: if (g_cfg.fuzzyEnabled) g_cfg.fuzzy_en_eng = !g_cfg.fuzzy_en_eng; break;
            case ACT_FUZZY_IN_ING: if (g_cfg.fuzzyEnabled) g_cfg.fuzzy_in_ing = !g_cfg.fuzzy_in_ing; break;
            case ACT_FUZZY_IAN_IANG: if (g_cfg.fuzzyEnabled) g_cfg.fuzzy_ian_iang = !g_cfg.fuzzy_ian_iang; break;
            case ACT_FUZZY_UAN_UANG: if (g_cfg.fuzzyEnabled) g_cfg.fuzzy_uan_uang = !g_cfg.fuzzy_uan_uang; break;
            case ACT_FUZZY_FH: if (g_cfg.fuzzyEnabled) g_cfg.fuzzy_fh = !g_cfg.fuzzy_fh; break;
            case ACT_FUZZY_RL: if (g_cfg.fuzzyEnabled) g_cfg.fuzzy_rl = !g_cfg.fuzzy_rl; break;

            case ACT_BTN_IMPORT_WORDS:
                DoImportUserWords(hWnd);
                break;

            case ACT_BTN_EXPORT_WORDS:
                DoExportUserWords(hWnd);
                break;

            case ACT_BTN_OPEN_DIR:
                ShellExecuteW(hWnd, L"open", g_dataDir.c_str(), NULL, NULL, SW_SHOWNORMAL);
                break;

            case ACT_BTN_CLEAR_WORDS:
                if (MessageBoxW(hWnd, L"确定要清空所有已记忆的自造词和二元搭配习惯吗？此操作不可逆！",
                                L"清空确认", MB_YESNO | MB_ICONWARNING) == IDYES) {
                    DeleteFileW((g_dataDir + L"\\tip_user_words.tsv").c_str());
                    DeleteFileW((g_dataDir + L"\\tip_user_bigrams.tsv").c_str());
                    MessageBoxW(hWnd, L"用户词库已清空！", L"提示", MB_OK | MB_ICONINFORMATION);
                }
                break;

            case ACT_BTN_SAVE:
                if (SaveConfig()) {
                    MessageBoxW(hWnd, L"设置已成功保存并立即生效！\n（支持热重载，无需重启正在打字的程序）",
                                L"保存成功", MB_OK | MB_ICONINFORMATION);
                    DestroyWindow(hWnd);
                } else {
                    MessageBoxW(hWnd, L"保存配置文件失败，请检查写入权限！", L"错误", MB_OK | MB_ICONERROR);
                }
                break;

            // 安装维护动作
            case ACT_SETUP_INSTALL:
                DoInstallIME(hWnd);
                break;

            case ACT_SETUP_UNINSTALL:
                DoUninstallIME(hWnd);
                break;

            case ACT_SETUP_OPEN_TARGET_DIR:
                ShellExecuteW(hWnd, L"open", GetTargetInstallDir().c_str(), NULL, NULL, SW_SHOWNORMAL);
                break;

            case ACT_SETUP_REFRESH:
                break;

            default:
                break;
            }
            InvalidateRect(hWnd, nullptr, FALSE);
        }
        return 0;
    }

    case WM_DESTROY:
        if (g_fTitle) DeleteObject(g_fTitle);
        if (g_fSubTitle) DeleteObject(g_fSubTitle);
        if (g_fCardTitle) DeleteObject(g_fCardTitle);
        if (g_fText) DeleteObject(g_fText);
        if (g_fTextBold) DeleteObject(g_fTextBold);
        if (g_fPill) DeleteObject(g_fPill);
        if (g_fPillBold) DeleteObject(g_fPillBold);
        if (g_fSmall) DeleteObject(g_fSmall);
        PostQuitMessage(0);
        break;

    default:
        return DefWindowProcW(hWnd, msg, wp, lp);
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR pCmdLine, int) {
    if (pCmdLine) {
        if (wcsstr(pCmdLine, L"/install")) {
            DoInstallIME(NULL);
            return 0;
        } else if (wcsstr(pCmdLine, L"/uninstall")) {
            DoUninstallIME(NULL);
            return 0;
        } else if (wcsstr(pCmdLine, L"/setup")) {
            g_curTab = TAB_SETUP;
        } else if (wcsstr(pCmdLine, L"/settings")) {
            g_curTab = TAB_SETTINGS;
        }
    } else {
        // 无命令行参数（直接双击单文件安装器），默认呈现【安装与维护向导】
        g_curTab = TAB_SETUP;
    }

    typedef BOOL (WINAPI *SetProcessDpiAwarenessContextFunc)(DPI_AWARENESS_CONTEXT);
    HMODULE hUser = GetModuleHandleW(L"user32.dll");
    if (hUser) {
        auto pSetDpi = (SetProcessDpiAwarenessContextFunc)GetProcAddress(hUser, "SetProcessDpiAwarenessContext");
        if (pSetDpi) pSetDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    }

    LoadConfig();

    ULONG_PTR token;
    Gdiplus::GdiplusStartupInput gsi;
    Gdiplus::GdiplusStartup(&token, &gsi, nullptr);

    const wchar_t* kClass = L"MMfreeCenterWindow";
    WNDCLASSEXW wc = { sizeof(WNDCLASSEXW) };
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);

    int baseW = 800;
    int baseH = 680;
    RECT rcWork = { 0 };
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &rcWork, 0);
    int workW = rcWork.right - rcWork.left;
    int workH = rcWork.bottom - rcWork.top;

    int winInitW = S(baseW);
    int winInitH = S(baseH);
    if (winInitH > workH - S(40)) winInitH = workH - S(40);
    if (winInitW > workW - S(40)) winInitW = workW - S(40);

    int x = rcWork.left + (workW - winInitW) / 2;
    int y = rcWork.top + (workH - winInitH) / 2;

    HWND hWnd = CreateWindowExW(
        WS_EX_APPWINDOW,
        kClass,
        L"MMfree 拼音输入法管理中心",
        WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU,
        x, y, winInitW, winInitH,
        NULL, NULL, hInstance, NULL
    );

    if (!hWnd) return 1;

    typedef UINT (WINAPI *GetDpiForWindowFunc)(HWND);
    auto pGetDpi = (GetDpiForWindowFunc)GetProcAddress(hUser, "GetDpiForWindow");
    if (pGetDpi) {
        UINT dpi = pGetDpi(hWnd);
        g_scale = (float)dpi / 96.0f;
        if (g_scale < 1.0f) g_scale = 1.0f;
        RecreateFonts();
        int realW = S(baseW);
        int realH = S(baseH);
        if (realH > workH - S(40)) realH = workH - S(40);
        if (realW > workW - S(40)) realW = workW - S(40);
        int rx = rcWork.left + (workW - realW) / 2;
        int ry = rcWork.top + (workH - realH) / 2;
        SetWindowPos(hWnd, nullptr, rx, ry, realW, realH, SWP_NOZORDER | SWP_FRAMECHANGED);
    }

    ShowWindow(hWnd, SW_SHOWNORMAL);
    UpdateWindow(hWnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Gdiplus::GdiplusShutdown(token);
    return (int)msg.wParam;
}

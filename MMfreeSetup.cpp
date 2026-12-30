// MMfreeSetup.cpp - Mnemosyne 输入法单文件一体化控制中心 (绿色安装器 + 个性化设置面板)
// 特性：纯 Win32 + GDI+ 极清抗锯齿 / 单文件全功能整合 / 自由字号与横竖排 / 词库导入导出 / 一键免安装与安全卸载
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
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
#include "settings-memory.h"
#include "memory-manager.h"
#include "settings-diagnostics.h"
#include "settings-updates.h"
#include "build-version.h"
#include "brand-icons.h"
#include "approved-settings-native.h"
#include "update-prompt-window.h"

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
    int theme = 0; // 0=Auto, 1=Light, 2=Dark (旧候选窗明暗字段)
    int uiTheme = 0; // 0=A 极光玉白（浅·默认）, 1=B 极光静曜（深·哑光）
    int style = 35; // 默认：35=赫利孔极光液 (Helios Ether / ds-ether)
    int uiSlide = -1, uiDynamic = -1, uiPage = -1;
    bool anim = true;
    int animPreset = 0; // 0=灵动水润, 1=机械触感, 2=未来赛博, 3=禅意气泡
    int fontSize = 14; // Compact logical pixels; Windows monitor DPI is applied once.
    int layoutDir = 0; // 0=横排, 1=竖排
    bool smartPunct = true; // 成对标点与光标置中
    bool clipboardHistory = true; // 剪贴板历史开关（保留 tip_config.ini 既有设置）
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
static imesettings::UpdateController g_updates;
static mnsettings::View g_settingsView;
static HWND g_repositoryEdit=nullptr;
static WNDPROC g_repositoryProc=nullptr;
static std::wstring g_settingsNotice;
static bool g_settingsInitial=true;
static std::wstring g_iniPath;
static std::wstring g_dataDir;
static UINT g_uMsgConfigReload = 0;

static bool IsRetainedStyle(int id){switch(id){case 35:case 8:case 10:case 11:case 17:case 18:case 19:case 25:case 26:case 28:case 29:case 30:case 31:case 32:case 33:case 34:return true;default:return false;}}
static const wchar_t* kPresetNames[]={L"琉璃幻彩",L"极简磁吸",L"莫奈睡莲",L"故障艺术",L"生成式 · 流场",L"现代原生",L"苹果玻璃",L"新野兽派",L"字符故障 · LetterGlitch",L"生成式 · 粒子星云",L"分形脉冲",L"液态玻璃 · iOS 26/27",L"纸白",L"墨色",L"新拟物派",L"赛博朋克霓虹",L"街机 CRT",L"酸性切片",L"波普艺术",L"合成波",L"暗夜聚光",L"电光脉冲",L"极光流体",L"矩阵解码",L"流金铬影",L"Dot Field · 立体透镜点阵",L"Micro Slats · 信号微板光栅",L"Glass Surface · 液态光学",L"电子墨水屏",L"瑞士网格",L"磁针场 · Magnetic Needles",L"有序抖动场 · Bayer Dither",L"水下焦散 · Caustic Pool",L"测绘等高线 · Topo Contour",L"半调印刷 · Halftone Screen",L"赫利孔极光液 · Helios Ether"};
static const wchar_t* kslideNames[]={L"跟随预设",L"预设原效",L"无滑动",L"流体滑动",L"弹簧滑动",L"胶冻形变",L"惯性回弹",L"像素步进",L"扫光滑块",L"目标锁定",L"磁吸滑动"};
static const wchar_t* kdynamicNames[]={L"跟随预设",L"预设原效",L"无动态",L"弹性磁吸",L"雾光呼吸 · 增强",L"虹彩相位",L"扫描显影",L"故障切片",L"像素解构",L"卡通挤压",L"运动残像",L"墨色晕染",L"轮廓描画",L"光束巡游",L"聚光灯",L"电光流边",L"极光流体",L"矩阵脉冲",L"流金反光"};
static const wchar_t* kpageFxNames[]={L"跟随预设",L"无翻页文字特效",L"轻淡入",L"上浮",L"错位波浪",L"立体翻转",L"微缩放",L"横向滑入",L"字符解码",L"瞬时故障"};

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
    ACT_STYLE_MENU, ACT_SLIDE_MENU, ACT_DYNAMIC_MENU, ACT_PAGE_MENU,
    ACT_WIN_MIN, ACT_WIN_CLOSE,
    ACT_TAB_SETTINGS, ACT_TAB_SETUP,

    // 设置项：主题风格与动效全套预设 (一套预设 = 风格化UI + 专属高级动态效果)
    ACT_STYLE_0, ACT_STYLE_1, ACT_STYLE_2, ACT_STYLE_3, ACT_STYLE_4,
    ACT_STYLE_5, ACT_STYLE_6, ACT_STYLE_7, ACT_STYLE_8, ACT_STYLE_9, ACT_STYLE_10,
    ACT_STYLE_11, ACT_STYLE_12, ACT_STYLE_13,
    ACT_THEME_AUTO, ACT_THEME_LIGHT, ACT_THEME_DARK,
    ACT_CAND_5, ACT_CAND_7, ACT_CAND_9,
    ACT_FONT_MENU, ACT_FONT_22, ACT_FONT_25, ACT_FONT_29,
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
    ACT_SCROLL_THUMB,
    ACT_BTN_MANAGE_MEMORY,
    ACT_BTN_LIMITED_DIAGNOSTICS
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

static bool IsCurrentDark() { return g_cfg.uiTheme == 1; }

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

static std::wstring GetActualProgramInstallDir() {
    HKEY hKey = nullptr;
    std::wstring subKey = std::wstring(L"CLSID\\") + kClsidStr + L"\\InprocServer32";
    if (RegOpenKeyExW(HKEY_CLASSES_ROOT, subKey.c_str(), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        wchar_t regPath[MAX_PATH] = { 0 };
        DWORD bytes = sizeof(regPath) - sizeof(wchar_t);
        DWORD type = 0;
        LONG lr = RegQueryValueExW(hKey, nullptr, nullptr, &type, reinterpret_cast<LPBYTE>(regPath), &bytes);
        RegCloseKey(hKey);
        if (lr == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && regPath[0] != 0) {
            std::wstring p(regPath);
            size_t slash = p.find_last_of(L"\\/");
            if (slash != std::wstring::npos) {
                std::wstring dir = p.substr(0, slash);
                if (GetFileAttributesW(dir.c_str()) != INVALID_FILE_ATTRIBUTES) return dir;
            }
        }
    }
    std::wstring exeDir = GetCurrentExeDir();
    if (GetFileAttributesW((exeDir + L"\\tip_x64.dll").c_str()) != INVALID_FILE_ATTRIBUTES) return exeDir;
    return GetTargetInstallDir();
}

static bool CheckIsInstalled() {
    HKEY hKey = nullptr;
    std::wstring subKey = std::wstring(L"CLSID\\") + kClsidStr + L"\\InprocServer32";
    if (RegOpenKeyExW(HKEY_CLASSES_ROOT, subKey.c_str(), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        wchar_t regPath[MAX_PATH] = { 0 };
        DWORD bytes = sizeof(regPath) - sizeof(wchar_t);
        DWORD type = 0;
        LONG lr = RegQueryValueExW(hKey, nullptr, nullptr, &type, reinterpret_cast<LPBYTE>(regPath), &bytes);
        RegCloseKey(hKey);
        if (lr == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && regPath[0] != 0) {
            return GetFileAttributesW(regPath) != INVALID_FILE_ATTRIBUTES;
        }
        std::wstring dllPath = GetCurrentExeDir() + L"\\tip_x64.dll";
        if (GetFileAttributesW(dllPath.c_str()) != INVALID_FILE_ATTRIBUTES) return true;
        dllPath = GetTargetInstallDir() + L"\\tip_x64.dll";
        return GetFileAttributesW(dllPath.c_str()) != INVALID_FILE_ATTRIBUTES;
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
    wchar_t szFile[MAX_PATH] = L"Mnemosyne_UserWords_Backup.txt";
    OPENFILENAMEW ofn = { sizeof(ofn) };
    ofn.hwndOwner = hWnd;
    ofn.lpstrFilter = L"文本词库文件 (*.txt;*.tsv)\0*.txt;*.tsv\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    ofn.lpstrDefExt = L"txt";

    if (!GetSaveFileNameW(&ofn)) return;

    std::wstring uWordsFile = g_dataDir + L"\\tip_windows_words.tsv";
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
        "# Mnemosyne 输入法 - 用户自造词库备份\n"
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

    const std::wstring uWordsFile = g_dataDir + L"\\tip_windows_words.tsv";
    std::map<std::pair<std::wstring, std::wstring>, int> wordMap;
    size_t parsedCount = 0;
    size_t unsegmentedCount = 0;
    for (const auto& line : lines) {
        std::wstring word, pinyin;
        int frequency = 100;
        if (!ParseWordLine(line, word, pinyin, frequency)) continue;
        NormalizePinyin(pinyin);
        std::replace(pinyin.begin(), pinyin.end(), L'\'', L' ');
        while (!pinyin.empty() && pinyin.back() == L' ') pinyin.pop_back();
        if (word.empty() || pinyin.empty()) continue;
        // Do not guess ambiguous multi-character spellings such as xian.
        if (word.size() > 1 && pinyin.find(L' ') == std::wstring::npos) {
            ++unsegmentedCount;
            continue;
        }
        auto& stored = wordMap[{word, pinyin}];
        stored = (std::max)(stored, frequency);
        ++parsedCount;
    }
    if (wordMap.empty()) {
        MessageBoxW(hWnd, L"文件中没有可导入的有效词条。多字词的拼音请按音节分隔（如 ni hao 或 ni'hao）。原有记忆未改变。", L"导入提示", MB_OK | MB_ICONINFORMATION);
        return;
    }
    std::vector<py::memory::ImportRow> imported;
    for (const auto& entry : wordMap) {
        imported.push_back({{WideToUtf8(entry.first.second), WideToUtf8(entry.first.first)},
                            (std::max)(1, entry.second), (double)time(nullptr)});
    }
    py::memory::ImportResult result;
    if (!py::memory::ImportMerge(WideToUtf8(uWordsFile), 2, imported, &result)) {
        MessageBoxW(hWnd, L"词库合并未完成，可能有其他程序正在保存记忆，请稍后重试。", L"导入错误", MB_OK | MB_ICONERROR);
        return;
    }
    imesettings::NotifyMemoryReload();
    wchar_t tip[512];
    swprintf_s(tip, L"外部词库导入成功！\n\n有效词条：%zu 条\n新增词条：%zu 条\n当前记忆词条：%zu 条\n未分隔音节的多字词已跳过：%zu 条\n已保留其他应用的学习结果。",
               parsedCount, result.added, result.after, unsegmentedCount);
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
        else if (k == "ui_theme") g_cfg.uiTheme = (std::atoi(v.c_str()) == 1) ? 1 : 0;
        else if (k == "style") {
            int sv = std::atoi(v.c_str());
            g_cfg.style = IsRetainedStyle(sv) ? sv : 35;
        }
        else if(k=="ui_slide")g_cfg.uiSlide=std::atoi(v.c_str());else if(k=="ui_dynamic")g_cfg.uiDynamic=std::atoi(v.c_str());else if(k=="ui_page")g_cfg.uiPage=std::atoi(v.c_str());else if (k == "anim") g_cfg.anim = on;
        else if (k == "anim_preset") g_cfg.animPreset = std::atoi(v.c_str());
        else if (k == "font_size") {
            int val = std::atoi(v.c_str());
            if (val >= 14 && val <= 36) g_cfg.fontSize = val;
        }
        else if (k == "layout_dir") {
            int val = std::atoi(v.c_str());
            if (val >= 0 && val <= 1) g_cfg.layoutDir = val;
        }
        else if (k == "smart_punct") g_cfg.smartPunct = on;
        else if (k == "clipboard_history") g_cfg.clipboardHistory = on;
        else if (k == "assoc") g_cfg.assoc = false;
        else if (k == "fuzzy_enabled") g_cfg.fuzzyEnabled = false;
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
        const std::wstring tmpPath = path + L".tmp";
        std::ofstream fout(tmpPath, std::ios::trunc);
        if (!fout.is_open()) return false;

        fout << "# Mnemosyne 输入法设置 (UTF-8 / ASCII)\n";
        fout << "assoc=" << (g_cfg.assoc ? "1" : "0") << "\n";
        fout << "keylog=0\n";
        fout << "cand_per_page=" << g_cfg.candPerPage << "\n";
        fout << "theme=" << g_cfg.theme << "\n";
        fout << "ui_theme=" << (g_cfg.uiTheme == 1 ? 1 : 0) << "\n";
        fout << "ui_slide=" << g_cfg.uiSlide << "\nui_dynamic=" << g_cfg.uiDynamic << "\nui_page=" << g_cfg.uiPage << "\n";
        fout << "style=" << g_cfg.style << "\n";
        fout << "anim=" << (g_cfg.anim ? "1" : "0") << "\n";
        fout << "anim_preset=" << g_cfg.animPreset << "\n";
        fout << "font_size=" << g_cfg.fontSize << "\n";
        fout << "layout_dir=" << g_cfg.layoutDir << "\n";
        fout << "smart_punct=" << (g_cfg.smartPunct ? "1" : "0") << "\n";
        fout << "clipboard_history=" << (g_cfg.clipboardHistory ? "1" : "0") << "\n\n";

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

        g_updates.WriteFields(fout);
        fout.flush();
        const bool ok = fout.good();
        fout.close();
        if (!ok) {
            DeleteFileW(tmpPath.c_str());
            return false;
        }
        if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(tmpPath.c_str());
            return false;
        }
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
    std::wstring dstDir = GetActualProgramInstallDir();
    if (dstDir.empty()) dstDir = srcDir;

    const wchar_t* kFilesToCopy[] = {
        L"tip_x64.dll",
        L"tip_x86.dll",
        L"tip_lex.dat",
        L"tip_lex_ref10k.tsv",
        L"tip_enable.exe",
        L"MMfreeSetup.exe",
        L"MMfreeWebUI.exe",
        L"cand_web.html"
    };

    if (_wcsicmp(srcDir.c_str(), dstDir.c_str()) != 0) {
        for (const auto& f : kFilesToCopy) {
            std::wstring s = srcDir + L"\\" + f;
            std::wstring d = dstDir + L"\\" + f;
            if (GetFileAttributesW(s.c_str()) != INVALID_FILE_ATTRIBUTES) {
                if (!CopyFileW(s.c_str(), d.c_str(), FALSE)) {
                    if (wcscmp(f, L"tip_x64.dll") == 0 || wcscmp(f, L"tip_x86.dll") == 0) {
                        std::wstring bak = d + L".old";
                        MoveFileExW(d.c_str(), bak.c_str(), MOVEFILE_REPLACE_EXISTING);
                        CopyFileW(s.c_str(), d.c_str(), FALSE);
                    }
                }
            }
        }
    }

    auto runHiddenWait = [](const std::wstring& exe, const std::wstring& args) {
        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.lpFile = exe.c_str();
        sei.lpParameters = args.c_str();
        sei.nShow = SW_HIDE;
        if (ShellExecuteExW(&sei) && sei.hProcess) {
            WaitForSingleObject(sei.hProcess, 15000);
            CloseHandle(sei.hProcess);
        }
    };

    wchar_t winDir[MAX_PATH] = { 0 };
    GetWindowsDirectoryW(winDir, MAX_PATH);
    std::wstring targetDll64 = dstDir + L"\\tip_x64.dll";
    if (GetFileAttributesW(targetDll64.c_str()) != INVALID_FILE_ATTRIBUTES) {
        runHiddenWait(std::wstring(winDir) + L"\\System32\\regsvr32.exe", L"/s \"" + targetDll64 + L"\"");
    }
    std::wstring targetDll86 = dstDir + L"\\tip_x86.dll";
    std::wstring regsvr86 = std::wstring(winDir) + L"\\SysWOW64\\regsvr32.exe";
    if (GetFileAttributesW(targetDll86.c_str()) != INVALID_FILE_ATTRIBUTES &&
        GetFileAttributesW(regsvr86.c_str()) != INVALID_FILE_ATTRIBUTES) {
        runHiddenWait(regsvr86, L"/s \"" + targetDll86 + L"\"");
    }

    std::wstring enableExe = dstDir + L"\\tip_enable.exe";
    if (GetFileAttributesW(enableExe.c_str()) != INVALID_FILE_ATTRIBUTES) {
        runHiddenWait(enableExe, L"enable");
    }

    std::wstring psCmd = L"-WindowStyle Hidden -Command \"$s = Get-WinUserLanguageList; "
                         L"$tip = '0804:" + std::wstring(kClsidStr) + std::wstring(kProfileGuidStr) + L"'; "
                         L"$zh = $s | Where-Object { $_.LanguageTag -like 'zh-Hans*' -or $_.LanguageTag -eq 'zh-CN' } | Select-Object -First 1; "
                         L"if (-not $zh) { $zh = (New-WinUserLanguageList -Language 'zh-Hans-CN' | Select-Object -First 1); if ($zh) { $s.Add($zh) } }; "
                         L"if ($zh -and $zh.InputMethodTips -notcontains $tip) { "
                         L"$zh.InputMethodTips.Add($tip); Set-WinUserLanguageList -LanguageList $s -Force }\"";
    runHiddenWait(L"powershell.exe", psCmd);

    MessageBoxW(hWnd,
                L"Mnemosyne 输入法修复/重新注册成功！\n\n"
                L"• 64/32 位核心 TSF 组件与离线字典已就绪\n"
                L"• 语言档案已自动激活\n"
                L"• 您可直接在任何输入框按「Win + 空格」切换并使用！",
                L"修复成功", MB_OK | MB_ICONINFORMATION);
    return true;
}

static bool DoUninstallIME(HWND hWnd) {
    if (MessageBoxW(hWnd, L"确定要从系统中安全卸载 Mnemosyne 输入法吗？", L"卸载确认", MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return false;
    }

    if (!IsRunAsAdmin()) {
        if (ElevateNow(hWnd, L"/uninstall")) return true;
        MessageBoxW(hWnd, L"卸载输入法需要管理员权限！", L"权限提示", MB_OK | MB_ICONWARNING);
        return false;
    }

    std::wstring dstDir = GetActualProgramInstallDir();
    if (dstDir.empty()) dstDir = GetTargetInstallDir();

    auto runHiddenWait = [](const std::wstring& exe, const std::wstring& args) {
        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.lpFile = exe.c_str();
        sei.lpParameters = args.c_str();
        sei.nShow = SW_HIDE;
        if (ShellExecuteExW(&sei) && sei.hProcess) {
            WaitForSingleObject(sei.hProcess, 15000);
            CloseHandle(sei.hProcess);
        }
    };

    std::wstring enableExe = dstDir + L"\\tip_enable.exe";
    if (GetFileAttributesW(enableExe.c_str()) != INVALID_FILE_ATTRIBUTES) {
        runHiddenWait(enableExe, L"disable");
    }

    std::wstring psCmd = L"-WindowStyle Hidden -Command \"$s = Get-WinUserLanguageList; "
                         L"$tip = '0804:" + std::wstring(kClsidStr) + std::wstring(kProfileGuidStr) + L"'; "
                         L"$changed = $false; foreach ($l in $s) { if ($l.InputMethodTips.Remove($tip)) { $changed = $true } }; "
                         L"if ($changed) { Set-WinUserLanguageList -LanguageList $s -Force }\"";
    runHiddenWait(L"powershell.exe", psCmd);

    wchar_t winDir[MAX_PATH] = { 0 };
    GetWindowsDirectoryW(winDir, MAX_PATH);
    std::wstring targetDll86 = dstDir + L"\\tip_x86.dll";
    std::wstring regsvr86 = std::wstring(winDir) + L"\\SysWOW64\\regsvr32.exe";
    if (GetFileAttributesW(targetDll86.c_str()) != INVALID_FILE_ATTRIBUTES &&
        GetFileAttributesW(regsvr86.c_str()) != INVALID_FILE_ATTRIBUTES) {
        runHiddenWait(regsvr86, L"/u /s \"" + targetDll86 + L"\"");
    }
    std::wstring targetDll64 = dstDir + L"\\tip_x64.dll";
    if (GetFileAttributesW(targetDll64.c_str()) != INVALID_FILE_ATTRIBUTES) {
        runHiddenWait(std::wstring(winDir) + L"\\System32\\regsvr32.exe", L"/u /s \"" + targetDll64 + L"\"");
    }

    MessageBoxW(hWnd, L"Mnemosyne 输入法已成功从系统中安全卸载！", L"卸载完成", MB_OK | MB_ICONINFORMATION);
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
    static HMODULE hDwm = LoadLibraryW(L"dwmapi.dll");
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
static LRESULT CALLBACK RepositoryEditProc(HWND edit,UINT message,WPARAM wp,LPARAM lp){
    if(message==WM_SETFOCUS)g_settingsView.focus=mnsettings::RepoEdit;
    if(message==WM_KEYDOWN&&wp==VK_TAB){HWND owner=GetParent(edit);SetFocus(owner);SendMessageW(owner,WM_KEYDOWN,wp,lp);return 0;}
    if(message==WM_KEYDOWN&&wp==VK_RETURN){HWND owner=GetParent(edit);SetFocus(owner);PostMessageW(owner,WM_COMMAND,4201,0);return 0;}
    if(message==WM_MOUSEWHEEL){return SendMessageW(GetParent(edit),message,wp,lp);}
    return CallWindowProcW(g_repositoryProc,edit,message,wp,lp);
}
static void RenderUI(HWND hWnd, HDC hdc, int winW, int winH) {
    if (winW <= 0 || winH <= 0) return;
    if (g_settingsInitial) { g_settingsView.section = g_curTab == TAB_SETUP ? 3 : 0; g_settingsInitial=false; }
    mnsettings::Model model;
    model.preset=IsRetainedStyle(g_cfg.style)?g_cfg.style:35; model.font=g_cfg.fontSize; model.uiTheme=g_cfg.uiTheme;
    model.presetName=kPresetNames[model.preset]; model.punctuation=g_cfg.smartPunct;
    model.installed=CheckIsInstalled(); model.diagnosticActive=imeprivacy::GetDiagnosticsStatus().active;
    model.diagnosticText=imesettings::DiagnosticLabel(); model.notice=g_settingsNotice;
    const auto update=g_updates.GetSnapshot();
    model.automatic=update.automatic;model.updateBusy=update.busy;model.hasRelease=update.hasRelease;
    model.canOneClickUpdate=update.canOneClick;model.updateDownloading=update.downloading;
    model.updatePercent=update.downloadPercent;
    model.updateVersion=mnemosyne::updates::detail::Utf8ToWide(update.version);
    model.updateSizeText=update.assetSize>0?imesettings::update_detail::FormatBytes(update.assetSize):L"";
    model.updateNotes=update.releaseNotes;model.updateProgressText=update.progressText;
    model.repository=update.repository;model.updateText=update.statusText;model.version=Utf8ToWide(MNEMOSYNE_FILE_VERSION_STRING);
    auto& a=model.actions;
    a.minimize=ACT_WIN_MIN;a.close=ACT_WIN_CLOSE;a.save=ACT_BTN_SAVE;a.fontMenu=ACT_FONT_MENU;
    a.punctuation=ACT_CHK_SMART_PUNCT;a.manage=ACT_BTN_MANAGE_MEMORY;a.importWords=ACT_BTN_IMPORT_WORDS;
    a.exportWords=ACT_BTN_EXPORT_WORDS;a.clear=ACT_BTN_CLEAR_WORDS;a.openData=ACT_BTN_OPEN_DIR;
    a.diagnostic=ACT_BTN_LIMITED_DIAGNOSTICS;a.install=ACT_SETUP_INSTALL;a.uninstall=ACT_SETUP_UNINSTALL;
    a.refresh=ACT_SETUP_REFRESH;a.openInstall=ACT_SETUP_OPEN_TARGET_DIR;
    g_settingsView.hover=g_hoverAct;g_settingsView.pressed=g_pressedAct;g_settingsView.scroll=g_scrollY;
    mnsettings::Render(hdc,winW,winH,g_scale,model,g_settingsView);
    g_scrollY=g_settingsView.scroll;g_maxScrollY=g_settingsView.maxScroll;
    g_viewportH=g_settingsView.viewportHeight;g_rcScrollThumb=g_settingsView.thumb;
    g_items.clear();for(const auto& item:g_settingsView.hits)g_items.push_back({item.rect,static_cast<UIAction>(item.action)});
    if (!g_repositoryEdit) {
        g_repositoryEdit=CreateWindowExW(0,L"EDIT",update.repository.c_str(),WS_CHILD|ES_AUTOHSCROLL,
            0,0,0,0,hWnd,(HMENU)4201,GetModuleHandleW(nullptr),nullptr);
        if(g_repositoryEdit){g_repositoryProc=(WNDPROC)SetWindowLongPtrW(g_repositoryEdit,GWLP_WNDPROC,(LONG_PTR)RepositoryEditProc);
            SendMessageW(g_repositoryEdit,EM_SETLIMITTEXT,512,0);
            SendMessageW(g_repositoryEdit,0x1501,TRUE,(LPARAM)L"github.com/owner/repository");}
    }
    if(g_repositoryEdit){
        SendMessageW(g_repositoryEdit,WM_SETFONT,(WPARAM)g_fText,TRUE);
        const auto& r=g_settingsView.repositoryRect;const auto& v=g_settingsView.viewport;
        const bool visible=g_settingsView.section==3 && r.bottom>r.top && r.top>=v.top && r.bottom<=v.bottom;
        if(visible){SetWindowPos(g_repositoryEdit,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);ShowWindow(g_repositoryEdit,SW_SHOWNA);}
        else ShowWindow(g_repositoryEdit,SW_HIDE);
    }
}

static void ScheduleUpdatePoll(HWND owner){if(g_updates.GetSnapshot().busy)SetTimer(owner,imesettings::kUpdateRepaintTimer,100,nullptr);}
static bool HandleApprovedAction(HWND owner,int action){
    if(action>=mnsettings::NavAppearance&&action<=mnsettings::NavUpdates){
        mnsettings::ChangeSection(g_settingsView,action);
        g_curTab=g_settingsView.section==3?TAB_SETUP:TAB_SETTINGS;g_scrollY=0;return true;
    }
    if(action>=mnsettings::PresetBase&&action<mnsettings::PresetBase+(int)_countof(kPresetNames)){
        const int id=action-mnsettings::PresetBase;
        if(IsRetainedStyle(id)){
            g_cfg.style=id;
            if(SaveConfig())g_settingsNotice=std::wstring(L"已切换并应用：")+kPresetNames[id];
            else g_settingsNotice=L"预设保存失败，请检查配置目录权限。";
        }
        return true;
    }
    switch(action){
    case mnsettings::UiThemeLight:
    case mnsettings::UiThemeDark: {
        g_cfg.uiTheme = (action == mnsettings::UiThemeDark) ? 1 : 0;
        ApplyDwmWindowAttributes(owner, g_cfg.uiTheme == 1);
        if (g_repositoryEdit) InvalidateRect(g_repositoryEdit, nullptr, TRUE);
        if (SaveConfig()) g_settingsNotice = g_cfg.uiTheme == 1 ? L"界面主题已切换为：极光静曜（深）" : L"界面主题已切换为：极光玉白（浅）";
        else g_settingsNotice = L"主题保存失败，请检查配置目录权限。";
        return true;
    }
    case mnsettings::FontMinus:g_cfg.fontSize=(std::max)(14,g_cfg.fontSize-1);break;
    case mnsettings::FontPlus:g_cfg.fontSize=(std::min)(36,g_cfg.fontSize+1);break;
    case mnsettings::FontReset:g_cfg.fontSize=14;break;
    case mnsettings::RepoSave:{
        wchar_t repository[513]{};if(g_repositoryEdit)GetWindowTextW(g_repositoryEdit,repository,513);
        if(g_updates.SetRepository(repository)){SetWindowTextW(g_repositoryEdit,g_updates.GetSnapshot().repository.c_str());g_settingsNotice=L"更新仓库已保存。";}
        else g_settingsNotice=g_updates.GetSnapshot().statusText;
        return true;
    }
    case mnsettings::AutoUpdates:{const auto state=g_updates.GetSnapshot();
        if(g_updates.SetAutomatic(!state.automatic))g_settingsNotice=L"更新检查偏好已保存。";
        else g_settingsNotice=g_updates.GetSnapshot().statusText;
        g_updates.MaybeCheckAutomatic();ScheduleUpdatePoll(owner);return true;}
    case mnsettings::CheckUpdates:g_updates.CheckNow();ScheduleUpdatePoll(owner);return true;
    case mnsettings::InstallUpdate:
        if(g_updates.StartOneClickUpdate()){g_settingsNotice=L"正在后台下载并校验新版安装包…";ScheduleUpdatePoll(owner);}
        return true;
    case mnsettings::CancelUpdate:g_updates.CancelDownload();g_settingsNotice=L"已取消下载。";return true;
    case mnsettings::SkipUpdate:
        if(g_updates.SkipAvailableVersion())g_settingsNotice=L"已跳过该版本，下次新版发布时再提醒。";
        return true;
    case mnsettings::OpenRelease:g_updates.OpenReleasePage(owner);return true;
    case mnsettings::RepoEdit:if(g_repositoryEdit)SetFocus(g_repositoryEdit);return true;
    default:return false;
    }
    if(SaveConfig())g_settingsNotice=L"字号已即时应用："+std::to_wstring(g_cfg.fontSize)+L" px";
    else g_settingsNotice=L"字号保存失败，请检查配置目录权限。";
    return true;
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
        g_uMsgConfigReload = RegisterWindowMessageW(L"MMFREE_CONFIG_RELOAD");
        mnbrand::ApplyWindowIcons(hWnd,GetModuleHandleW(nullptr));
        ApplyDwmWindowAttributes(hWnd, IsCurrentDark());
        g_updates.MaybeCheckAutomatic();ScheduleUpdatePoll(hWnd);
        break;
    }

    case WM_DPICHANGED: {
        UINT newDpi = HIWORD(wp);
        mnbrand::ApplyWindowIcons(hWnd,GetModuleHandleW(nullptr),newDpi);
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
        mmi->ptMinTrackSize.x = S(600);
        mmi->ptMinTrackSize.y = S(480);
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

    case WM_KEYDOWN: {
        if(wp==VK_TAB){mnsettings::CycleFocus(g_settingsView,(GetKeyState(VK_SHIFT)&0x8000)!=0);if(g_settingsView.focus==mnsettings::RepoEdit&&g_repositoryEdit)SetFocus(g_repositoryEdit);InvalidateRect(hWnd,nullptr,FALSE);return 0;}
        if(wp==VK_NEXT||wp==VK_PRIOR||wp==VK_HOME||wp==VK_END){
            if(wp==VK_HOME)g_scrollY=0;else if(wp==VK_END)g_scrollY=g_maxScrollY;
            else g_scrollY=(std::max)(0,(std::min)(g_maxScrollY,g_scrollY+(wp==VK_NEXT?1:-1)*(g_viewportH-S(32))));
            InvalidateRect(hWnd,nullptr,FALSE);return 0;
        }
        const int action=(wp=='S'&&(GetKeyState(VK_CONTROL)&0x8000))?ACT_BTN_SAVE:g_settingsView.focus;
        if((wp==VK_RETURN||wp==VK_SPACE||(wp=='S'&&(GetKeyState(VK_CONTROL)&0x8000)))&&!(lp&(1LL<<30))){
            for(const auto& item:g_items)if(item.action==action){const int x=(item.rect.left+item.rect.right)/2,y=(item.rect.top+item.rect.bottom)/2;
                SendMessageW(hWnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));SendMessageW(hWnd,WM_LBUTTONUP,0,MAKELPARAM(x,y));break;}
            return 0;
        }break;
    }
    case WM_CTLCOLOREDIT:{
        const auto& T = mnsettings::GetThemePalette(g_cfg.uiTheme == 1);
        static HBRUSH lightEdit = CreateSolidBrush(mnsettings::GetThemePalette(false).inputBg);
        static HBRUSH darkEdit  = CreateSolidBrush(mnsettings::GetThemePalette(true).inputBg);
        SetTextColor((HDC)wp, T.ink);
        SetBkColor((HDC)wp, T.inputBg);
        return (LRESULT)(g_cfg.uiTheme == 1 ? darkEdit : lightEdit);
    }
    case WM_COMMAND:if(LOWORD(wp)==4201&&HIWORD(wp)==0){HandleApprovedAction(hWnd,mnsettings::RepoSave);InvalidateRect(hWnd,nullptr,FALSE);return 0;}break;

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

        if (pt.x >= w - S(100) && pt.y < S(50)) return HTCLIENT;
        if (pt.y < S(55)) return HTCAPTION;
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
        SetFocus(hWnd);
        g_settingsView.keyboardFocus = false;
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
            g_settingsView.focus=trigger;
            g_settingsView.keyboardFocus=false;
            if(HandleApprovedAction(hWnd,trigger)){InvalidateRect(hWnd,nullptr,FALSE);return 0;}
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
case ACT_STYLE_MENU: {HMENU popup=CreatePopupMenu();for(int i=0;i<(int)_countof(kPresetNames);i++)if(IsRetainedStyle(i))AppendMenuW(popup,MF_STRING|(g_cfg.style==i+(0)?MF_CHECKED:0),i+1,kPresetNames[i]);POINT pt;GetCursorPos(&pt);int choice=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,hWnd,nullptr);DestroyMenu(popup);if(choice)g_cfg.style=choice-1+(0);break;}
case ACT_SLIDE_MENU: {HMENU popup=CreatePopupMenu();for(int i=0;i<11;i++)AppendMenuW(popup,MF_STRING|(g_cfg.uiSlide==i+(-1)?MF_CHECKED:0),i+1,kslideNames[i]);POINT pt;GetCursorPos(&pt);int choice=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,hWnd,nullptr);DestroyMenu(popup);if(choice)g_cfg.uiSlide=choice-1+(-1);break;}
case ACT_DYNAMIC_MENU: {HMENU popup=CreatePopupMenu();for(int i=0;i<19;i++)AppendMenuW(popup,MF_STRING|(g_cfg.uiDynamic==i+(-1)?MF_CHECKED:0),i+1,kdynamicNames[i]);POINT pt;GetCursorPos(&pt);int choice=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,hWnd,nullptr);DestroyMenu(popup);if(choice)g_cfg.uiDynamic=choice-1+(-1);break;}
case ACT_PAGE_MENU: {HMENU popup=CreatePopupMenu();for(int i=0;i<10;i++)AppendMenuW(popup,MF_STRING|(g_cfg.uiPage==i+(-1)?MF_CHECKED:0),i+1,kpageFxNames[i]);POINT pt;GetCursorPos(&pt);int choice=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,hWnd,nullptr);DestroyMenu(popup);if(choice)g_cfg.uiPage=choice-1+(-1);break;}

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

            case ACT_FONT_MENU: {
                HMENU popup=CreatePopupMenu();
                for(int size=14;size<=36;size++){std::wstring label=std::to_wstring(size)+L" px";AppendMenuW(popup,MF_STRING|(g_cfg.fontSize==size?MF_CHECKED:0),size,label.c_str());}
                POINT pt;GetCursorPos(&pt);int choice=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,hWnd,nullptr);DestroyMenu(popup);
                if(choice>=14&&choice<=36){
                    g_cfg.fontSize=choice;
                    if(SaveConfig())g_settingsNotice=L"字号已即时应用："+std::to_wstring(g_cfg.fontSize)+L" px";
                    else g_settingsNotice=L"字号保存失败，请检查配置目录权限。";
                }
                break;
            }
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
            case ACT_CHK_SMART_PUNCT:
                g_cfg.smartPunct = !g_cfg.smartPunct;
                if (SaveConfig()) g_settingsNotice = g_cfg.smartPunct ? L"已开启成对标点智能匹配。" : L"已关闭成对标点智能匹配。";
                else g_settingsNotice = L"设置保存失败，请检查配置目录权限。";
                break;
            case ACT_BTN_IMPORT_WORDS:
                DoImportUserWords(hWnd);
                break;

            case ACT_BTN_EXPORT_WORDS:
                DoExportUserWords(hWnd);
                break;

            case ACT_BTN_LIMITED_DIAGNOSTICS:
                imesettings::ToggleDiagnostics(hWnd);
                break;

            case ACT_BTN_MANAGE_MEMORY:
                imemanager::Open(hWnd, g_dataDir);
                break;

            case ACT_BTN_OPEN_DIR:
                ShellExecuteW(hWnd, L"open", g_dataDir.c_str(), NULL, NULL, SW_SHOWNORMAL);
                break;

            case ACT_BTN_CLEAR_WORDS:
                if (MessageBoxW(hWnd, L"将先备份，再清空已记忆的词条、选词排序和词语搭配。是否继续？",
                                L"清空确认", MB_YESNO | MB_ICONWARNING) == IDYES) {
                    std::vector<std::string> failed;
                    std::string backup;
                    const bool cleared = imesettings::BackupAndClearLocalMemory(WideToUtf8(g_dataDir), &backup, &failed);
                    imesettings::NotifyMemoryReload();
                    if (cleared) {
                        const auto notice = L"本地记忆已备份并清空。备份目录：\n" + Utf8ToWide(backup);
                        MessageBoxW(hWnd, notice.c_str(), L"提示", MB_OK | MB_ICONINFORMATION);
                    } else {
                        std::wstring detail = L"备份或清空未能全部完成，请查看以下项目并稍后重试：";
                        for (const auto& name : failed) detail += L"\n" + Utf8ToWide(name);
                        MessageBoxW(hWnd, detail.c_str(), L"清空未完成", MB_OK | MB_ICONWARNING);
                    }
                }
                break;

            case ACT_BTN_SAVE:
                if (SaveConfig()) {
                    g_settingsNotice=L"设置已保存。候选窗将读取新设置。";
                } else {
                    MessageBoxW(hWnd, L"保存配置文件失败，请检查写入权限！", L"错误", MB_OK | MB_ICONERROR);
                }
                break;

            // 安装维护动作
            case ACT_SETUP_INSTALL:
                DoInstallIME(hWnd);
                break;

            case ACT_SETUP_UNINSTALL: {
                std::wstring uninst = GetActualProgramInstallDir() + L"\\Uninstall.exe";
                if (GetFileAttributesW(uninst.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    ShellExecuteW(hWnd, L"open", uninst.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                } else {
                    DoUninstallIME(hWnd);
                }
                break;
            }

            case ACT_SETUP_OPEN_TARGET_DIR:
                ShellExecuteW(hWnd, L"open", GetActualProgramInstallDir().c_str(), NULL, NULL, SW_SHOWNORMAL);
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

    case WM_TIMER:
        if(wp==imesettings::kUpdateRepaintTimer){
            const bool stillBusy=g_updates.Poll(hWnd);
            std::wstring readyPath;
            if(g_updates.TakeReadyInstaller(readyPath)){
                KillTimer(hWnd,imesettings::kUpdateRepaintTimer);
                if(imesettings::UpdateController::LaunchDownloadedInstaller(hWnd,readyPath,true)){
                    DestroyWindow(hWnd);
                }else{
                    g_updates.NotifyLaunchCancelled();
                    g_settingsNotice=L"已取消管理员授权，可随时重新点击「立即更新」。";
                    InvalidateRect(hWnd,nullptr,FALSE);
                }
                return 0;
            }
            if(!stillBusy)KillTimer(hWnd,imesettings::kUpdateRepaintTimer);
            return 0;
        }
        if (imesettings::DiagnosticTimer(hWnd, wp)) return 0;
        break;

    case WM_DESTROY:
        mnbrand::ReleaseWindowIcons(hWnd);
        g_updates.Shutdown();KillTimer(hWnd,imesettings::kUpdateRepaintTimer);
        mnsettings::ClearAssets();g_repositoryEdit=nullptr;
        KillTimer(hWnd, imesettings::kDiagnosticRepaintTimer);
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
        if (g_uMsgConfigReload != 0 && msg == g_uMsgConfigReload) {
            LoadConfig();
            ApplyDwmWindowAttributes(hWnd, IsCurrentDark());
            if (g_repositoryEdit) InvalidateRect(g_repositoryEdit, nullptr, TRUE);
            InvalidateRect(hWnd, nullptr, FALSE);
            return 0;
        }
        return DefWindowProcW(hWnd, msg, wp, lp);
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR pCmdLine, int) {
    const bool memoryMode = pCmdLine && wcsstr(pCmdLine, L"/memory");
    bool updatePromptMode = false;
    std::wstring promptPreviewState, promptPreviewPng;
    int promptPreviewTheme = -1;
    {
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argv) {
            for (int i = 1; i < argc; ++i) {
                if (_wcsicmp(argv[i], L"/update-prompt") == 0) {
                    updatePromptMode = true;
                } else if (_wcsicmp(argv[i], L"/update-prompt-preview") == 0 && i + 2 < argc) {
                    updatePromptMode = true;
                    promptPreviewState = argv[i + 1];
                    promptPreviewPng = argv[i + 2];
                    i += 2;
                } else if (_wcsicmp(argv[i], L"/theme") == 0 && i + 1 < argc) {
                    const wchar_t* tv = argv[++i];
                    if (_wcsicmp(tv, L"dark") == 0 || _wcsicmp(tv, L"1") == 0) promptPreviewTheme = 1;
                    else promptPreviewTheme = 0;
                }
            }
            LocalFree(argv);
        }
    }
    if (pCmdLine && !updatePromptMode) {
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
    } else if (!updatePromptMode) {
        // 无命令行参数（直接双击单文件安装器），默认呈现【安装与维护向导】
        g_curTab = TAB_SETUP;
    }

    typedef BOOL (WINAPI *SetProcessDpiAwarenessContextFunc)(DPI_AWARENESS_CONTEXT);
    HMODULE hUser = GetModuleHandleW(L"user32.dll");
    if (hUser) {
        auto pSetDpi = (SetProcessDpiAwarenessContextFunc)GetProcAddress(hUser, "SetProcessDpiAwarenessContext");
        if (pSetDpi) pSetDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    }

    if (updatePromptMode && !promptPreviewState.empty()) {
        return nemesis_update_ui::RunUpdatePromptWindow(hInstance, g_updates, promptPreviewState, promptPreviewPng, promptPreviewTheme);
    }

    LoadConfig();
    g_updates.Initialize(g_iniPath, MNEMOSYNE_FILE_VERSION_STRING, MNEMOSYNE_DEFAULT_UPDATE_REPO, true);
    if (updatePromptMode) {
        return nemesis_update_ui::RunUpdatePromptWindow(hInstance, g_updates);
    }
    if (memoryMode) {
        HWND memory = imemanager::Open(nullptr, g_dataDir, true);
        if (!memory) return 1;
        MSG message;
        while (GetMessageW(&message, nullptr, 0, 0)) {
            if (!IsDialogMessageW(memory, &message)) { TranslateMessage(&message); DispatchMessageW(&message); }
        }
        return (int)message.wParam;
    }

    ULONG_PTR token;
    Gdiplus::GdiplusStartupInput gsi;
    Gdiplus::GdiplusStartup(&token, &gsi, nullptr);

    const wchar_t* kClass = L"MMfreeCenterWindow";
    WNDCLASSEXW wc = { sizeof(WNDCLASSEXW) };
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance,MAKEINTRESOURCEW(mnbrand::kApplicationIcon));
    wc.hIconSm = (HICON)LoadImageW(hInstance,MAKEINTRESOURCEW(mnbrand::kApplicationIcon),IMAGE_ICON,16,16,LR_SHARED);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);

    int baseW = 980;
    int baseH = 760;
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
        L"Mnemosyne 输入法设置中心",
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
        if (imemanager::HandleMessage(msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    Gdiplus::GdiplusShutdown(token);
    return (int)msg.wParam;
}

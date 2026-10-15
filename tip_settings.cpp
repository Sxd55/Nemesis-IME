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

static AppTab g_curTab = TAB_SETTINGS;

// 配置结构
struct AppConfig {
    int candPerPage = 7;
    int theme = 0; // 0=Auto, 1=Light, 2=Dark
    int style = 0; // 0=Fluent, 1=Linear, 2=LiquidGlass, 3=NeoBrutalism, 4=Neumorphism, 5=RetroCRT, 6=Muji
    bool anim = true;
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

    // 设置项
    ACT_STYLE_0, ACT_STYLE_1, ACT_STYLE_2, ACT_STYLE_3,
    ACT_STYLE_4, ACT_STYLE_5, ACT_STYLE_6,
    ACT_THEME_AUTO, ACT_THEME_LIGHT, ACT_THEME_DARK,
    ACT_CAND_5, ACT_CAND_7, ACT_CAND_9,
    ACT_FONT_22, ACT_FONT_25, ACT_FONT_29,
    ACT_LAYOUT_HORZ, ACT_LAYOUT_VERT,
    ACT_CHK_ANIM,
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
    ACT_SETUP_REFRESH
};

struct ClickableItem {
    RECT rect;
    UIAction action;
};

static std::vector<ClickableItem> g_items;
static UIAction g_hoverAct = ACT_NONE;
static UIAction g_pressedAct = ACT_NONE;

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
    COLORREF borderCard;
    COLORREF textPrimary;
    COLORREF textSecondary;
    COLORREF textTertiary;
    COLORREF accent;
    COLORREF accentHover;
    COLORREF accentPress;
    COLORREF btnSecBg;
    COLORREF btnSecHover;
    COLORREF btnSecBorder;
    COLORREF pillSlotBg;
    COLORREF pillSlotBorder;
    COLORREF pillSelBg;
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
        p.bgWnd = RGB(32, 32, 35);
        p.bgCard = RGB(44, 45, 50);
        p.borderCard = RGB(60, 62, 68);
        p.textPrimary = RGB(250, 250, 252);
        p.textSecondary = RGB(196, 200, 208);
        p.textTertiary = RGB(142, 146, 156);
        p.accent = RGB(76, 194, 255);
        p.accentHover = RGB(96, 205, 255);
        p.accentPress = RGB(57, 157, 223);
        p.btnSecBg = RGB(50, 52, 58);
        p.btnSecHover = RGB(62, 65, 72);
        p.btnSecBorder = RGB(72, 76, 84);
        p.pillSlotBg = RGB(36, 37, 42);
        p.pillSlotBorder = RGB(54, 56, 62);
        p.pillSelBg = RGB(76, 194, 255);
        p.pillSelText = RGB(18, 18, 20);
        p.pillUnselText = RGB(190, 194, 202);
        p.chkUncheckBorder = RGB(105, 110, 120);
        p.divider = RGB(54, 56, 64);
        p.badgeBg = RGB(38, 42, 50);
        p.badgeBorder = RGB(60, 66, 78);
        p.badgeText = RGB(120, 200, 255);
        p.winBtnHover = RGB(50, 52, 58);
        p.winCloseHover = RGB(196, 43, 28);
        p.winClosePress = RGB(180, 36, 22);
        p.greenStatus = RGB(108, 203, 136);
    } else {
        p.bgWnd = RGB(243, 243, 246);
        p.bgCard = RGB(255, 255, 255);
        p.borderCard = RGB(228, 230, 236);
        p.textPrimary = RGB(22, 24, 28);
        p.textSecondary = RGB(82, 86, 96);
        p.textTertiary = RGB(128, 134, 144);
        p.accent = RGB(0, 103, 192);
        p.accentHover = RGB(24, 121, 204);
        p.accentPress = RGB(0, 95, 184);
        p.btnSecBg = RGB(255, 255, 255);
        p.btnSecHover = RGB(245, 247, 250);
        p.btnSecBorder = RGB(216, 220, 226);
        p.pillSlotBg = RGB(236, 238, 242);
        p.pillSlotBorder = RGB(222, 225, 230);
        p.pillSelBg = RGB(0, 103, 192);
        p.pillSelText = RGB(255, 255, 255);
        p.pillUnselText = RGB(72, 76, 86);
        p.chkUncheckBorder = RGB(170, 175, 185);
        p.divider = RGB(234, 236, 240);
        p.badgeBg = RGB(234, 243, 255);
        p.badgeBorder = RGB(196, 222, 255);
        p.badgeText = RGB(0, 103, 192);
        p.winBtnHover = RGB(230, 232, 236);
        p.winCloseHover = RGB(232, 17, 35);
        p.winClosePress = RGB(216, 12, 30);
        p.greenStatus = RGB(16, 124, 65);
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
    FillRoundRect(g, (float)x, (float)y, (float)w, (float)h, (float)S(12), ToGdiplusColor(p.bgCard));
    StrokeRoundRect(g, (float)x, (float)y, (float)w, (float)h, (float)S(12), ToGdiplusColor(p.borderCard), 1.0f);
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

    FillRoundRect(g, (float)r.left, (float)r.top, (float)w, (float)h, (float)S(8), ToGdiplusColor(bg));
    StrokeRoundRect(g, (float)r.left, (float)r.top, (float)w, (float)h, (float)S(8), ToGdiplusColor(border), 1.0f);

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
        bg = isPressed ? p.accentPress : (isHover ? p.accentHover : p.accent);
        border = bg;
        textClr = RGB(255, 255, 255);
    } else {
        bg = isPressed ? p.btnSecHover : (isHover ? p.btnSecHover : p.btnSecBg);
        border = isHover ? p.accent : p.btnSecBorder;
        textClr = p.textPrimary;
    }

    FillRoundRect(g, (float)r.left, (float)r.top, (float)w, (float)h, (float)S(8), ToGdiplusColor(bg));
    StrokeRoundRect(g, (float)r.left, (float)r.top, (float)w, (float)h, (float)S(8), ToGdiplusColor(border), 1.0f);

    HGDIOBJ oldF = SelectObject(hdc, isPrimary ? g_fTextBold : g_fText);
    SetTextColor(hdc, textClr);
    SetBkMode(hdc, TRANSPARENT);
    RECT tr = r;
    DrawTextW(hdc, txt, (int)wcslen(txt), &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldF);
}

static void RegisterItem(int x, int y, int w, int h, UIAction act) {
    ClickableItem ci;
    ci.rect = { x, y, x + w, y + h };
    ci.action = act;
    g_items.push_back(ci);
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
        else if (k == "style") g_cfg.style = std::atoi(v.c_str());
        else if (k == "anim") g_cfg.anim = on;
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
    std::ofstream fout(g_iniPath);
    if (!fout.is_open()) return false;

    fout << "# MMfree 拼音输入法设置 (UTF-8 / ASCII)\n";
    fout << "assoc=" << (g_cfg.assoc ? "1" : "0") << "\n";
    fout << "keylog=0\n";
    fout << "cand_per_page=" << g_cfg.candPerPage << "\n";
    fout << "theme=" << g_cfg.theme << "\n";
    fout << "style=" << g_cfg.style << "\n";
    fout << "anim=" << (g_cfg.anim ? "1" : "0") << "\n";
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
        L"MMfreeSetup.exe",
        L"tip_settings.exe"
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

    const int kPadX = S(24);
    const int kCardW = winW - kPadX * 2;

    // ---- [0] 一体化沉浸式标题栏与 Tab 切换 (y: 0 ~ S(68)) ----
    {
        int btnW = S(48), btnH = S(36);
        int closeX = winW - btnW;
        int minX = closeX - btnW;

        // 最小化
        if (g_hoverAct == ACT_WIN_MIN) {
            RECT r = { minX, 0, minX + btnW, btnH };
            HBRUSH br = CreateSolidBrush(p.winBtnHover);
            FillRect(memDC, &r, br);
            DeleteObject(br);
        }
        Gdiplus::Pen penSym(ToGdiplusColor(p.textPrimary), 1.2f);
        g.DrawLine(&penSym, (float)(minX + S(19)), (float)(btnH / 2), (float)(minX + btnW - S(19)), (float)(btnH / 2));
        RegisterItem(minX, 0, btnW, btnH, ACT_WIN_MIN);

        // 关闭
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
        FillRoundRect(g, (float)iconX, (float)iconY, (float)iconSz, (float)iconSz, (float)S(9), ToGdiplusColor(p.accent));
        SelectObject(memDC, g_fTitle);
        SetTextColor(memDC, RGB(255, 255, 255));
        SetBkMode(memDC, TRANSPARENT);
        RECT rM = { iconX, iconY - S(2), iconX + iconSz, iconY + iconSz };
        DrawTextW(memDC, L"M", 1, &rM, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        SelectObject(memDC, g_fTitle);
        SetTextColor(memDC, p.textPrimary);
        const wchar_t* kTitleTxt = L"MMfree 拼音输入法管理中心";
        TextOutW(memDC, iconX + iconSz + S(12), iconY, kTitleTxt, (int)wcslen(kTitleTxt));

        SelectObject(memDC, g_fSubTitle);
        SetTextColor(memDC, p.textTertiary);
        const wchar_t* kSubTxt = L"单文件便携绿色版 · MatMul-free 纯 Win32 极客引擎";
        TextOutW(memDC, iconX + iconSz + S(13), iconY + S(24), kSubTxt, (int)wcslen(kSubTxt));

        // 顶部一体化导航 Tabs（两个药丸胶囊切页）
        int tabW = S(136), tabH = S(32);
        int tabY = S(20);
        int tab2X = minX - S(16) - tabW;
        int tab1X = tab2X - S(8) - tabW;

        RECT rTab1 = { tab1X, tabY, tab1X + tabW, tabY + tabH };
        DrawPill(g, memDC, rTab1, g_curTab == TAB_SETTINGS, ACT_TAB_SETTINGS, L"⚙️ 个性化设置", p);
        RegisterItem(tab1X, tabY, tabW, tabH, ACT_TAB_SETTINGS);

        RECT rTab2 = { tab2X, tabY, tab2X + tabW, tabY + tabH };
        DrawPill(g, memDC, rTab2, g_curTab == TAB_SETUP, ACT_TAB_SETUP, L"🚀 安装与维护", p);
        RegisterItem(tab2X, tabY, tabW, tabH, ACT_TAB_SETUP);
    }

    if (g_curTab == TAB_SETTINGS) {
        // ---- [Tab 0: 设置页面] ----
        // 卡片一：🎨 界面外观与动效 (y: S(76), h: S(346))
        int yCard1 = S(76);
        int hCard1 = S(346);
        DrawCard(g, kPadX, yCard1, kCardW, hCard1, p);
        {
            int cx = kPadX + S(20);
            int cy = yCard1 + S(16);

            SelectObject(memDC, g_fCardTitle);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kC1Title = L"🎨  界面外观与视觉动效";
            TextOutW(memDC, cx, cy, kC1Title, (int)wcslen(kC1Title));
            cy += S(32);

            // 风格胶囊 (7 项)
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textSecondary);
            const wchar_t* kLblStyle = L"候选风格：";
            TextOutW(memDC, cx, cy + S(4), kLblStyle, (int)wcslen(kLblStyle));

            const struct { const wchar_t* name; UIAction act; int w; } kStyles[] = {
                { L"🪟 Fluent 现代", ACT_STYLE_0, S(126) },
                { L"⚡ Linear 极客", ACT_STYLE_1, S(126) },
                { L"💧 液态玻璃", ACT_STYLE_2, S(112) },
                { L"🟡 新野兽派", ACT_STYLE_3, S(112) },
                { L"🔘 新拟态雕刻", ACT_STYLE_4, S(126) },
                { L"🟩 赛博 CRT", ACT_STYLE_5, S(112) },
                { L"🍵 和纸禅意", ACT_STYLE_6, S(112) },
            };

            int sx = cx + S(80);
            int sy = cy;
            for (int i = 0; i < 4; ++i) {
                RECT r = { sx, sy, sx + kStyles[i].w, sy + S(30) };
                DrawPill(g, memDC, r, g_cfg.style == i, kStyles[i].act, kStyles[i].name, p);
                RegisterItem(sx, sy, kStyles[i].w, S(30), kStyles[i].act);
                sx += kStyles[i].w + S(8);
            }
            sx = cx + S(80);
            sy += S(36);
            for (int i = 4; i < 7; ++i) {
                RECT r = { sx, sy, sx + kStyles[i].w, sy + S(30) };
                DrawPill(g, memDC, r, g_cfg.style == i, kStyles[i].act, kStyles[i].name, p);
                RegisterItem(sx, sy, kStyles[i].w, S(30), kStyles[i].act);
                sx += kStyles[i].w + S(8);
            }
            cy = sy + S(38);

            // 排版方向
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textSecondary);
            const wchar_t* kLblLayout = L"排版方向：";
            TextOutW(memDC, cx, cy + S(4), kLblLayout, (int)wcslen(kLblLayout));

            int lx = cx + S(80);
            const struct { const wchar_t* name; UIAction act; int w; int val; } kLayouts[] = {
                { L"↔ 横排 (现代常用)", ACT_LAYOUT_HORZ, S(140), 0 },
                { L"↕ 竖排 (经典纵列)", ACT_LAYOUT_VERT, S(140), 1 },
            };
            for (const auto& item : kLayouts) {
                RECT r = { lx, cy, lx + item.w, cy + S(30) };
                DrawPill(g, memDC, r, g_cfg.layoutDir == item.val, item.act, item.name, p);
                RegisterItem(lx, cy, item.w, S(30), item.act);
                lx += item.w + S(8);
            }
            cy += S(36);

            // 候选字号缩放
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textSecondary);
            const wchar_t* kLblFont = L"候选字号：";
            TextOutW(memDC, cx, cy + S(4), kLblFont, (int)wcslen(kLblFont));

            int fx = cx + S(80);
            const struct { const wchar_t* name; UIAction act; int w; int val; } kFonts[] = {
                { L"标准 22px", ACT_FONT_22, S(96), 22 },
                { L"大字 25px (推荐)", ACT_FONT_25, S(134), 25 },
                { L"超大 29px", ACT_FONT_29, S(96), 29 },
            };
            for (const auto& item : kFonts) {
                RECT r = { fx, cy, fx + item.w, cy + S(30) };
                DrawPill(g, memDC, r, g_cfg.fontSize == item.val, item.act, item.name, p);
                RegisterItem(fx, cy, item.w, S(30), item.act);
                fx += item.w + S(8);
            }
            cy += S(36);

            // 主题色彩
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textSecondary);
            const wchar_t* kLblTheme = L"主题色彩：";
            TextOutW(memDC, cx, cy + S(4), kLblTheme, (int)wcslen(kLblTheme));

            int tx = cx + S(80);
            const struct { const wchar_t* name; UIAction act; int w; int val; } kThemes[] = {
                { L"💻 跟随系统", ACT_THEME_AUTO, S(106), 0 },
                { L"☀️ 浅色", ACT_THEME_LIGHT, S(78), 1 },
                { L"🌙 深色", ACT_THEME_DARK, S(78), 2 },
            };
            for (const auto& item : kThemes) {
                RECT r = { tx, cy, tx + item.w, cy + S(30) };
                DrawPill(g, memDC, r, g_cfg.theme == item.val, item.act, item.name, p);
                RegisterItem(tx, cy, item.w, S(30), item.act);
                tx += item.w + S(8);
            }
            cy += S(36);

            // 候选词数
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textSecondary);
            const wchar_t* kLblCand = L"候选词数：";
            TextOutW(memDC, cx, cy + S(4), kLblCand, (int)wcslen(kLblCand));

            int cnx = cx + S(80);
            const struct { const wchar_t* name; UIAction act; int w; int val; } kCands[] = {
                { L"5 项", ACT_CAND_5, S(64), 5 },
                { L"7 项 (推荐)", ACT_CAND_7, S(106), 7 },
                { L"9 项", ACT_CAND_9, S(64), 9 },
            };
            for (const auto& item : kCands) {
                RECT r = { cnx, cy, cnx + item.w, cy + S(30) };
                DrawPill(g, memDC, r, g_cfg.candPerPage == item.val, item.act, item.name, p);
                RegisterItem(cnx, cy, item.w, S(30), item.act);
                cnx += item.w + S(8);
            }
            cy += S(38);

            // 平滑动效 Checkbox
            DrawCheckbox(g, cx, cy + S(2), g_cfg.anim, true, ACT_CHK_ANIM, p);
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kAnimTxt = L"开启灵动平滑动效 (滑动高亮胶囊 / 唤起淡入 / 弹性弹簧动力学 / 翻页微滑)";
            TextOutW(memDC, cx + S(30), cy + S(2), kAnimTxt, (int)wcslen(kAnimTxt));
            RegisterItem(cx, cy, kCardW - S(40), S(26), ACT_CHK_ANIM);
        }

        // 卡片二：✍ 输入习惯与模糊音 (y: S(434), h: S(310))
        int yCard2 = yCard1 + hCard1 + S(12);
        int hCard2 = S(310);
        DrawCard(g, kPadX, yCard2, kCardW, hCard2, p);
        {
            int cx = kPadX + S(20);
            int cy = yCard2 + S(16);

            SelectObject(memDC, g_fCardTitle);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kC2Title = L"✍  输入习惯与拼音模糊音";
            TextOutW(memDC, cx, cy, kC2Title, (int)wcslen(kC2Title));
            cy += S(32);

            // 二元词语联想
            DrawCheckbox(g, cx, cy + S(2), g_cfg.assoc, true, ACT_CHK_ASSOC, p);
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kAssocTxt = L"启用二元词语联想 (单字/词语上屏后，按 Tab 键可快速补全下一词)";
            TextOutW(memDC, cx + S(30), cy + S(2), kAssocTxt, (int)wcslen(kAssocTxt));
            RegisterItem(cx, cy, kCardW - S(40), S(26), ACT_CHK_ASSOC);
            cy += S(32);

            // 成对标点与光标置中
            DrawCheckbox(g, cx, cy + S(2), g_cfg.smartPunct, true, ACT_CHK_SMART_PUNCT, p);
            SelectObject(memDC, g_fText);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kSmartPunctTxt = L"成对标点智能匹配 (输入“”‘’《》（）【】自动补全并将光标居中)";
            TextOutW(memDC, cx + S(30), cy + S(2), kSmartPunctTxt, (int)wcslen(kSmartPunctTxt));
            RegisterItem(cx, cy, kCardW - S(40), S(26), ACT_CHK_SMART_PUNCT);
            cy += S(34);

            // 分割线
            Gdiplus::Pen pDiv(ToGdiplusColor(p.divider), 1.0f);
            g.DrawLine(&pDiv, (float)cx, (float)cy, (float)(kPadX + kCardW - S(20)), (float)cy);
            cy += S(12);

            // 模糊音总开关
            DrawCheckbox(g, cx, cy + S(2), g_cfg.fuzzyEnabled, true, ACT_CHK_FUZZY_ENABLE, p);
            SelectObject(memDC, g_fTextBold);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kFuzzyHead = L"拼音模糊音支持";
            TextOutW(memDC, cx + S(30), cy + S(2), kFuzzyHead, (int)wcslen(kFuzzyHead));
            RegisterItem(cx, cy, S(160), S(26), ACT_CHK_FUZZY_ENABLE);

            int fBtnW = S(86);
            int bx = kPadX + kCardW - S(20) - (fBtnW * 3 + S(16));
            RECT rRec = { bx, cy - S(2), bx + fBtnW, cy + S(26) };
            DrawFluentButton(g, memDC, rRec, false, ACT_BTN_FUZZY_REC, L"推荐预设", p);
            RegisterItem(bx, cy - S(2), fBtnW, S(28), ACT_BTN_FUZZY_REC);
            bx += fBtnW + S(8);

            RECT rAll = { bx, cy - S(2), bx + fBtnW, cy + S(26) };
            DrawFluentButton(g, memDC, rAll, false, ACT_BTN_FUZZY_ALL, L"全部勾选", p);
            RegisterItem(bx, cy - S(2), fBtnW, S(28), ACT_BTN_FUZZY_ALL);
            bx += fBtnW + S(8);

            RECT rNone = { bx, cy - S(2), bx + fBtnW, cy + S(26) };
            DrawFluentButton(g, memDC, rNone, false, ACT_BTN_FUZZY_NONE, L"全部清空", p);
            RegisterItem(bx, cy - S(2), fBtnW, S(28), ACT_BTN_FUZZY_NONE);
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
                RegisterItem(fx, fy, colW - S(10), rowH, kFuzzies[i].act);
            }
        }

        // 卡片三：📊 词库记忆与数据维护 (y: S(756), h: S(176))
        int yCard3 = yCard2 + hCard2 + S(12);
        int hCard3 = S(176);
        DrawCard(g, kPadX, yCard3, kCardW, hCard3, p);
        {
            int cx = kPadX + S(20);
            int cy = yCard3 + S(16);

            SelectObject(memDC, g_fCardTitle);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kC3Title = L"📊  词库记忆与数据维护";
            TextOutW(memDC, cx, cy, kC3Title, (int)wcslen(kC3Title));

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
            int bW1 = S(220);
            int bW2 = S(180);
            int bH = S(34);
            RECT rImport = { cx, by1, cx + bW1, by1 + bH };
            DrawFluentButton(g, memDC, rImport, false, ACT_BTN_IMPORT_WORDS, L"📥 导入外部词库 (搜狗/微软)", p);
            RegisterItem(cx, by1, bW1, bH, ACT_BTN_IMPORT_WORDS);

            RECT rExport = { cx + bW1 + S(16), by1, cx + bW1 + S(16) + bW2, by1 + bH };
            DrawFluentButton(g, memDC, rExport, false, ACT_BTN_EXPORT_WORDS, L"📤 导出备份我的词库", p);
            RegisterItem(cx + bW1 + S(16), by1, bW2, bH, ACT_BTN_EXPORT_WORDS);

            int by2 = by1 + S(42);
            RECT rOpen = { cx, by2, cx + bW2, by2 + bH };
            DrawFluentButton(g, memDC, rOpen, false, ACT_BTN_OPEN_DIR, L"📁 打开数据目录", p);
            RegisterItem(cx, by2, bW2, bH, ACT_BTN_OPEN_DIR);

            RECT rClear = { cx + bW2 + S(16), by2, cx + bW2 * 2 + S(16), by2 + bH };
            DrawFluentButton(g, memDC, rClear, false, ACT_BTN_CLEAR_WORDS, L"🗑 清空用户记忆", p);
            RegisterItem(cx + bW2 + S(16), by2, bW2, bH, ACT_BTN_CLEAR_WORDS);
        }

        // 底部固定操作栏 (y: winH - S(76), h: S(76))
        {
            int by = winH - S(76);
            Gdiplus::Pen pDiv(ToGdiplusColor(p.divider), 1.0f);
            g.DrawLine(&pDiv, 0.0f, (float)by, (float)winW, (float)by);

            int btnY = by + S(18);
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
        }
    } else {
        // ---- [Tab 1: 绿色安装与维护页面] ----
        // 卡片一：系统部署状态与路径
        int yCard1 = S(76);
        int hCard1 = S(170);
        DrawCard(g, kPadX, yCard1, kCardW, hCard1, p);
        {
            int cx = kPadX + S(20);
            int cy = yCard1 + S(18);

            SelectObject(memDC, g_fCardTitle);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kC1 = L"📌  输入法部署状态与安装位置";
            TextOutW(memDC, cx, cy, kC1, (int)wcslen(kC1));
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

        // 卡片二：核心操作
        int yCard2 = yCard1 + hCard1 + S(14);
        int hCard2 = S(216);
        DrawCard(g, kPadX, yCard2, kCardW, hCard2, p);
        {
            int cx = kPadX + S(20);
            int cy = yCard2 + S(18);

            SelectObject(memDC, g_fCardTitle);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kC2 = L"⚡  快捷操作";
            TextOutW(memDC, cx, cy, kC2, (int)wcslen(kC2));
            cy += S(36);

            int bW = kCardW - S(40);
            int bH = S(40);

            // ① 一键安装 / 覆盖更新
            const wchar_t* instTxt = isInstalled ? L"🔄 一键覆盖更新 / 重新部署输入法到系统" : L"🚀 一键安装到系统 (推荐，免命令行便携安装)";
            RECT rInst = { cx, cy, cx + bW, cy + bH };
            DrawFluentButton(g, memDC, rInst, true, ACT_SETUP_INSTALL, instTxt, p);
            RegisterItem(cx, cy, bW, bH, ACT_SETUP_INSTALL);
            cy += bH + S(12);

            // ② 打开安装目录 & 刷新状态
            int subW = (bW - S(12)) / 2;
            RECT rDir = { cx, cy, cx + subW, cy + bH };
            DrawFluentButton(g, memDC, rDir, false, ACT_SETUP_OPEN_TARGET_DIR, L"📁 打开本地安装目录", p);
            RegisterItem(cx, cy, subW, bH, ACT_SETUP_OPEN_TARGET_DIR);

            RECT rRef = { cx + subW + S(12), cy, cx + bW, cy + bH };
            DrawFluentButton(g, memDC, rRef, false, ACT_SETUP_REFRESH, L"🔄 重新检测安装状态", p);
            RegisterItem(cx + subW + S(12), cy, subW, bH, ACT_SETUP_REFRESH);
            cy += bH + S(12);

            // ③ 一键安全卸载
            RECT rUninst = { cx, cy, cx + bW, cy + bH };
            DrawFluentButton(g, memDC, rUninst, false, ACT_SETUP_UNINSTALL, L"🗑 一键安全卸载 MMfree 输入法", p);
            RegisterItem(cx, cy, bW, bH, ACT_SETUP_UNINSTALL);
        }

        // 卡片三：快捷指引
        int yCard3 = yCard2 + hCard2 + S(14);
        int hCard3 = S(240);
        DrawCard(g, kPadX, yCard3, kCardW, hCard3, p);
        {
            int cx = kPadX + S(20);
            int cy = yCard3 + S(18);

            SelectObject(memDC, g_fCardTitle);
            SetTextColor(memDC, p.textPrimary);
            const wchar_t* kC3 = L"💡  日常使用与高阶模式速查";
            TextOutW(memDC, cx, cy, kC3, (int)wcslen(kC3));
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

        // 底部固定操作栏
        {
            int by = winH - S(76);
            Gdiplus::Pen pDiv(ToGdiplusColor(p.divider), 1.0f);
            g.DrawLine(&pDiv, 0.0f, (float)by, (float)winW, (float)by);

            int btnY = by + S(18);
            int cancelW = S(120), cancelH = S(40);
            int cancelX = winW - kPadX - cancelW;
            RECT rCancel = { cancelX, btnY, cancelX + cancelW, btnY + cancelH };
            DrawFluentButton(g, memDC, rCancel, false, ACT_BTN_CANCEL, L"关闭向导", p);
            RegisterItem(cancelX, btnY, cancelW, cancelH, ACT_BTN_CANCEL);
        }
    }

    // 双缓冲极速呈现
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
        g_pressedAct = HitTest(x, y);
        InvalidateRect(hWnd, nullptr, FALSE);
        return 0;
    }

    case WM_LBUTTONUP: {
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
                ApplyDwmWindowAttributes(hWnd, IsCurrentDark());
                break;
            case ACT_TAB_SETUP:
                g_curTab = TAB_SETUP;
                ApplyDwmWindowAttributes(hWnd, IsCurrentDark());
                break;

            // 风格与外观
            case ACT_STYLE_0: g_cfg.style = 0; break;
            case ACT_STYLE_1: g_cfg.style = 1; break;
            case ACT_STYLE_2: g_cfg.style = 2; break;
            case ACT_STYLE_3: g_cfg.style = 3; break;
            case ACT_STYLE_4: g_cfg.style = 4; break;
            case ACT_STYLE_5: g_cfg.style = 5; break;
            case ACT_STYLE_6: g_cfg.style = 6; break;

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
    }

    typedef BOOL (WINAPI *SetProcessDpiAwarenessContextFunc)(DPI_AWARENESS_CONTEXT);
    HMODULE hUser = GetModuleHandleW(L"user32.dll");
    if (hUser) {
        auto pSetDpi = (SetProcessDpiAwarenessContextFunc)GetProcAddress(hUser, "SetProcessDpiAwarenessContext");
        if (pSetDpi) pSetDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    }

    LoadConfig();

    // 如果检测到未安装，启动时智能切换到安装页面
    if (!CheckIsInstalled() && !pCmdLine) {
        g_curTab = TAB_SETUP;
    }

    ULONG_PTR token;
    Gdiplus::GdiplusStartupInput gsi;
    Gdiplus::GdiplusStartup(&token, &gsi, nullptr);

    const wchar_t* kClass = L"MMfreeCenterWindow";
    WNDCLASSEXW wc = { sizeof(WNDCLASSEXW) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);

    int baseW = 730;
    int baseH = 1018;
    int scrW = GetSystemMetrics(SM_CXSCREEN);
    int scrH = GetSystemMetrics(SM_CYSCREEN);
    int x = (scrW - baseW) / 2;
    int y = (scrH - baseH) / 2;

    HWND hWnd = CreateWindowExW(
        WS_EX_APPWINDOW,
        kClass,
        L"MMfree 拼音输入法管理中心",
        WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU,
        x, y, baseW, baseH,
        NULL, NULL, hInstance, NULL
    );

    if (!hWnd) return 1;

    typedef UINT (WINAPI *GetDpiForWindowFunc)(HWND);
    auto pGetDpi = (GetDpiForWindowFunc)GetProcAddress(hUser, "GetDpiForWindow");
    if (pGetDpi) {
        UINT dpi = pGetDpi(hWnd);
        g_scale = (float)dpi / 96.0f;
        if (g_scale < 1.0f) g_scale = 1.0f;
        int realW = S(baseW);
        int realH = S(baseH);
        int rx = (scrW - realW) / 2;
        int ry = (scrH - realH) / 2;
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

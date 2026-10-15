// TextService.cpp - TIP 主体实现（全拼 -> 引擎 -> 候选窗 -> 上屏）
#include "TextService.h"
#include "CscLog.h"
#include "PunctMap.h"
#include "LicenseCheck.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <strsafe.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>
#include <psapi.h>

// ---------------- TIP 身份定义（唯一出处） ----------------
extern const CLSID CLSID_TextService =
{ 0x3C914C65, 0xC118, 0x4EF8, { 0xB2, 0xD6, 0x1A, 0x1C, 0x62, 0x31, 0x24, 0x06 } };

extern const GUID GUID_TEXTSERVICE_PROFILE =
{ 0x9F28DB9E, 0x83AB, 0x4B36, { 0x86, 0xC5, 0x89, 0xCC, 0x5C, 0x01, 0xF5, 0x8E } };

extern const WCHAR TIP_DESCRIPTION[] = L"MMfree TSF TIP (pinyin)";
extern const WCHAR TIP_PROFILE_DESC[] = L"MMfree \u62fc\u97f3\u8f93\u5165\u6cd5";

// 每页候选数见 py::kCandPerPage（候选窗与 TIP 共用同一常量，避免两处漂移）
// 对齐微软拼音：总候选容量扩充至 15 页（最多 105+ 项），源源不断支持翻多页挑字
static const int kMaxPages = 15;   // 最多 15 页（数字键 1-7/1-9 自由翻页）

// ---------------- 调试埋点（TIP_DEBUG=1 才写日志，默认关闭） ----------------
static bool TipDebugOn()
{
    static int on = -1;
    if (on < 0) {
        char v[8] = { 0 };
        DWORD n = GetEnvironmentVariableA("TIP_DEBUG", v, sizeof(v));
        on = (n > 0 && v[0] == '1') ? 1 : 0;
    }
    return on == 1;
}

static std::string Utf8Of(const std::wstring& w)
{
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

// 日志落在 DLL 同目录 tip_debug.log（含 DLL 实际路径，便于识别宿主加载的是哪份映像）。
// force=true 时不受 TIP_DEBUG 开关限制（加载结果/错误一律落盘）。
// P0：全部走 Win32（CreateFileW/WriteFile），不使用任何 CRT stdio / 参数校验路径；异常一律吞掉。
static void TipLog(bool force, const char* fmt, ...)
{
    if (!force && !TipDebugOn()) return;
    try {
        char line[2048];
        va_list ap;
        va_start(ap, fmt);
        HRESULT hr = StringCchVPrintfA(line, sizeof(line), fmt, ap);
        va_end(ap);
        if (FAILED(hr)) line[0] = 0;

        wchar_t dllPath[MAX_PATH] = { 0 };
        GetModuleFileNameW(g_hInst, dllPath, MAX_PATH);
        std::wstring p(dllPath);
        size_t pos = p.find_last_of(L"\\/");
        p = (pos == std::wstring::npos) ? L"tip_debug.log" : (p.substr(0, pos + 1) + L"tip_debug.log");

        HANDLE h = CreateFileW(p.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return;
        char head[64];
        SYSTEMTIME st;
        GetLocalTime(&st);
        int n = 0;
        // 行首带宿主 PID：自检脚本据此判断"是哪一份映像、哪个宿主在写日志"
        StringCchPrintfA(head, sizeof(head), "[%02d:%02d:%02d.%03d pid=%lu] ",
                         st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                         (unsigned long)GetCurrentProcessId());
        StringCchLengthA(head, sizeof(head), (size_t*)&n);
        DWORD written = 0;
        WriteFile(h, head, (DWORD)n, &written, nullptr);
        StringCchLengthA(line, sizeof(line), (size_t*)&n);
        WriteFile(h, line, (DWORD)n, &written, nullptr);
        WriteFile(h, "\r\n", 2, &written, nullptr);
        CloseHandle(h);
    } catch (...) {
        // 日志失败绝不影响宿主
    }
}

static double QpcMs(LARGE_INTEGER t0, LARGE_INTEGER t1)
{
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)f.QuadPart;
}

static size_t RssMB10()
{
    PROCESS_MEMORY_COUNTERS pmc;
    ZeroMemory(&pmc, sizeof(pmc));
    pmc.cb = sizeof(pmc);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
        return (size_t)(pmc.WorkingSetSize / 100000);
    return 0;
}

// 编译期戳：随每次编译变化，用于"宿主里跑的映像 vs 安装目录文件"版本自检（见 _DllFileNewerThanImage）。
// 固定长度：10 + "Sep 26 2026" 11 + 1空格 + "16:26:13" 8 = 30 字符（__DATE__ 对个位日期补空格，长度仍固定）。
static const char kBuildStamp[] = "MMFLBUILD:" __DATE__ " " __TIME__;

// ---------------- 键盘工具 ----------------
static BOOL _IsAlphaVk(WPARAM vk)      { return (vk >= 'A' && vk <= 'Z'); }
static BOOL _IsDigitVk(WPARAM vk)      { return (vk >= '0' && vk <= '9'); }
// 大写锁定状态（最低位为 1 表示处于开启状态）
static BOOL _IsCapsLockOn()            { return (GetKeyState(VK_CAPITAL) & 1) != 0; }
// 修饰键状态：严格使用线程消息队列状态(GetKeyState)，绝不使用全局硬件轮询(GetAsyncKeyState)
// 避免后台软件、跨窗口操作或按键毛刺导致打字时随机误判放行、输入法打不出字
static BOOL _KeyDownQueue(int vk)
{
    return (GetKeyState(vk) & 0x8000) != 0;
}
static BOOL _HasCtrlOrAltDown()
{
    return _KeyDownQueue(VK_CONTROL) || _KeyDownQueue(VK_LCONTROL) || _KeyDownQueue(VK_RCONTROL) ||
           _KeyDownQueue(VK_MENU) || _KeyDownQueue(VK_LMENU) || _KeyDownQueue(VK_RMENU);
}
static BOOL _HasShiftDown()
{
    return _KeyDownQueue(VK_SHIFT) || _KeyDownQueue(VK_LSHIFT) || _KeyDownQueue(VK_RSHIFT);
}

static char _Lower(WPARAM vk)          { return (char)('a' + (vk - 'A')); }

static BOOL _IsShiftVk(WPARAM vk)
{
    // 宿主可能只送 VK_SHIFT，也可能送左右分键（VK_LSHIFT/VK_RSHIFT）：三种都当 Shift 处理
    return (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT);
}

// 设置开关（DLL 同目录 tip_config.ini，ASCII）：
//   assoc=0|1   联想开关，默认 0=关（2026-09-26 拍板：对齐微软拼音，上屏后不弹任何东西）
//   keylog=0|1  按键事件全量日志（默认 0=关；用于宿主分类排查"这个宿主到底送不送某个键"）
// 文件不存在时落一份默认配置，方便直接改一行再重启宿主。
struct TipCfg {
    bool assoc = false;
    bool keylog = false;
    int candPerPage = 7;
    int theme = 0;
    int style = 0; // 0=Fluent, 1=Linear, 2=LiquidGlass, 3=NeoBrutalism, 4=Neumorphism, 5=RetroCRT, 6=Muji
    int anim = 1;  // 0=off, 1=on (默认开)
    int animPreset = 0; // 0=灵动水润(默认), 1=机械触感, 2=未来赛博, 3=禅意气泡
    int fontSize = 25; // 22=标准, 25=大字, 29=超大
    int layoutDir = 0; // 0=横排, 1=竖排
    bool smartPunct = true; // 智能成对标点与光标置中
    py::FuzzyConfig fuzzy;
};
static std::wstring GetTipConfigPath(const std::wstring& dllDir)
{
    wchar_t localApp[MAX_PATH] = { 0 };
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
        std::wstring p = std::wstring(localApp) + L"\\MMfreeIME\\tip_config.ini";
        DWORD attr = GetFileAttributesW(p.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES) return p;
    }
    if (!dllDir.empty()) {
        std::wstring p = dllDir + L"tip_config.ini";
        DWORD attr = GetFileAttributesW(p.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES) return p;
    }
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
        std::wstring dir = std::wstring(localApp) + L"\\MMfreeIME";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"\\tip_config.ini";
    }
    return dllDir.empty() ? L"tip_config.ini" : (dllDir + L"tip_config.ini");
}

static TipCfg IniLoad(const std::wstring& dllDir)
{
    TipCfg cfg;
    std::wstring p = GetTipConfigPath(dllDir);
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        static const char kDefaultCfg[] =
            "# MMfree TIP settings (ASCII / UTF-8)\r\n"
            "# assoc:  0 = off (default; same as Microsoft Pinyin), 1 = on\r\n"
            "# keylog: 0 = off (default), 1 = log every key event to tip_debug.log\r\n"
            "# cand_per_page: 5, 7, 9 (default: 7)\r\n"
            "# theme: 0 = auto (follow Windows theme), 1 = light, 2 = dark\r\n"
            "# style: 0..10 官方全景展厅 11 大风格预设合一\r\n"
            "# anim:  0 = off, 1 = on (sliding capsule, fade, width morph, page slide)\r\n"
            "# font_size: 20(标准), 22(大字), 25(超大)\r\n"
            "# layout_dir: 0 = 横排(默认), 1 = 竖排\r\n"
            "# smart_punct: 0 = 关, 1 = 智能成对标点与光标置中(默认开)\r\n"
            "assoc=0\r\n"
            "keylog=0\r\n"
            "cand_per_page=7\r\n"
            "theme=0\r\n"
            "style=0\r\n"
            "anim=1\r\n"
            "font_size=20\r\n"
            "layout_dir=0\r\n"
            "smart_punct=1\r\n"
            "\r\n"
            "# ---- 模糊音细项配置 ----\r\n"
            "fuzzy_enabled=0\r\n"
            "fuzzy_nl=0\r\n"
            "fuzzy_zh_z=0\r\n"
            "fuzzy_ch_c=0\r\n"
            "fuzzy_sh_s=0\r\n"
            "fuzzy_f_h=0\r\n"
            "fuzzy_r_l=0\r\n"
            "fuzzy_an_ang=0\r\n"
            "fuzzy_en_eng=0\r\n"
            "fuzzy_in_ing=0\r\n"
            "fuzzy_ian_iang=0\r\n"
            "fuzzy_uan_uang=0\r\n";
        HANDLE w = CreateFileW(p.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (w != INVALID_HANDLE_VALUE) {
            DWORD n = 0;
            WriteFile(w, kDefaultCfg, (DWORD)(sizeof(kDefaultCfg) - 1), &n, nullptr);
            CloseHandle(w);
        }
        return cfg;
    }
    char buf[2048] = { 0 };
    DWORD got = 0;
    ReadFile(h, buf, sizeof(buf) - 1, &got, nullptr);
    CloseHandle(h);
    buf[(size_t)got < sizeof(buf) ? (size_t)got : sizeof(buf) - 1] = 0;

    std::string s(buf);
    size_t pos = 0;
    while (pos < s.size()) {
        size_t nl = s.find('\n', pos);
        std::string line = s.substr(pos, (nl == std::string::npos) ? std::string::npos : nl - pos);
        pos = (nl == std::string::npos) ? s.size() : nl + 1;
        size_t b = line.find_first_not_of(" \t\r");
        if (b == std::string::npos || line[b] == '#' || line[b] == ';') continue;   // 空行/注释
        size_t eq = line.find('=');
        if (eq == std::string::npos || eq <= b) continue;
        std::string key = line.substr(b, eq - b);
        size_t ke = key.find_last_not_of(" \t\r");
        if (ke != std::string::npos) key = key.substr(0, ke + 1);
        std::string val = line.substr(eq + 1);
        size_t vb = val.find_first_not_of(" \t\r");
        val = (vb == std::string::npos) ? std::string() : val.substr(vb);
        size_t ve = val.find_last_not_of(" \t\r");
        if (ve != std::string::npos) val = val.substr(0, ve + 1);
        bool flagOn = (val == "1" || val == "on" || val == "true");
        if (key == "assoc") cfg.assoc = flagOn;
        else if (key == "keylog") cfg.keylog = flagOn;
        else if (key == "cand_per_page") {
            int v = std::atoi(val.c_str());
            if (v >= 3 && v <= 9) cfg.candPerPage = v;
        }
        else if (key == "theme") {
            int v = std::atoi(val.c_str());
            if (v >= 0 && v <= 2) cfg.theme = v;
        }
        else if (key == "style") {
            int v = std::atoi(val.c_str());
            if (v == 12) v = 11;   // 旧 13 项表残留值自愈：12=生成式经典 -> 新编号 11
            if (v >= 0 && v <= 13) cfg.style = v;
        }
        else if (key == "anim") {
            cfg.anim = (std::atoi(val.c_str()) != 0) ? 1 : 0;
        }
        else if (key == "anim_preset") {
            int v = std::atoi(val.c_str());
            if (v >= 0 && v <= 3) cfg.animPreset = v;
        }
        else if (key == "font_size") {
            int v = std::atoi(val.c_str());
            if (v >= 16 && v <= 36) cfg.fontSize = v;
        }
        else if (key == "layout_dir") {
            int v = std::atoi(val.c_str());
            if (v >= 0 && v <= 1) cfg.layoutDir = v;
        }
        else if (key == "smart_punct") {
            cfg.smartPunct = flagOn;
        }
        else if (key == "fuzzy_enabled") cfg.fuzzy.enabled = flagOn;
        else if (key == "fuzzy_nl") cfg.fuzzy.nl = flagOn;
        else if (key == "fuzzy_zh_z") cfg.fuzzy.zh_z = flagOn;
        else if (key == "fuzzy_ch_c") cfg.fuzzy.ch_c = flagOn;
        else if (key == "fuzzy_sh_s") cfg.fuzzy.sh_s = flagOn;
        else if (key == "fuzzy_f_h") cfg.fuzzy.f_h = flagOn;
        else if (key == "fuzzy_r_l") cfg.fuzzy.r_l = flagOn;
        else if (key == "fuzzy_an_ang") cfg.fuzzy.an_ang = flagOn;
        else if (key == "fuzzy_en_eng") cfg.fuzzy.en_eng = flagOn;
        else if (key == "fuzzy_in_ing") cfg.fuzzy.in_ing = flagOn;
        else if (key == "fuzzy_ian_iang") cfg.fuzzy.ian_iang = flagOn;
        else if (key == "fuzzy_uan_uang") cfg.fuzzy.uan_uang = flagOn;
    }
    return cfg;
}

// ================= CTextService =================
CTextService::CTextService()
    : _cRef(1), _pTIM(nullptr), _tid(0), _lexFailed(false), _page(0), _sel(0)
{
    InterlockedIncrement(&g_cRefDll);
    _candWin.onPick = [this](int i) { _OnCandidatePicked(i); };   // 鼠标点选候选（对齐微软拼音）
    _candWin.onBeforeMenu = [this]() {
        if (_pSavedDocMgr != nullptr) {
            _pSavedDocMgr->Release();
            _pSavedDocMgr = nullptr;
        }
        if (_pTIM != nullptr) {
            _pTIM->GetFocus(&_pSavedDocMgr);
        }
        TipLog(false, "[menu] onBeforeMenu: savedDocMgr=%p", _pSavedDocMgr);
    };
    _candWin.onMenuClosed = [this]() {
        // 关键核心：强制将 TSF 键盘与输入焦点归还宿主文档管理器，彻底消除失焦！
        if (_pTIM != nullptr && _pSavedDocMgr != nullptr) {
            _pTIM->SetFocus(_pSavedDocMgr);
            _pSavedDocMgr->Release();
            _pSavedDocMgr = nullptr;
            TipLog(false, "[menu] onMenuClosed: SetFocus to _pSavedDocMgr succeeded");
        } else if (_pTIM != nullptr) {
            ITfDocumentMgr* pDocMgr = nullptr;
            if (SUCCEEDED(_pTIM->GetFocus(&pDocMgr)) && pDocMgr != nullptr) {
                _pTIM->SetFocus(pDocMgr);
                pDocMgr->Release();
            }
        }
        OnSetFocus(TRUE);
        TipLog(true, "[menu] 预设菜单操作完成 -> 彻底刷新并恢复 TSF 焦点，无需切换窗口即可继续打字");
    };
}

CTextService::~CTextService()
{
    InterlockedDecrement(&g_cRefDll);
}

STDMETHODIMP CTextService::QueryInterface(REFIID riid, void** ppvObj)
{
    if (ppvObj == nullptr) return E_INVALIDARG;
    *ppvObj = nullptr;
    if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfTextInputProcessor) ||
        IsEqualIID(riid, IID_ITfTextInputProcessorEx))
        *ppvObj = static_cast<ITfTextInputProcessorEx*>(this);
    else if (IsEqualIID(riid, IID_ITfKeyEventSink))
        *ppvObj = static_cast<ITfKeyEventSink*>(this);
    else if (IsEqualIID(riid, IID_ITfCompositionSink))
        *ppvObj = static_cast<ITfCompositionSink*>(this);
    else
        return E_NOINTERFACE;
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG) CTextService::AddRef()  { return (ULONG)InterlockedIncrement(&_cRef); }

STDMETHODIMP_(ULONG) CTextService::Release()
{
    LONG c = InterlockedDecrement(&_cRef);
    if (c == 0) delete this;
    return (ULONG)c;
}

STDMETHODIMP CTextService::Activate(ITfThreadMgr* ptim, TfClientId tid)
{
    return ActivateEx(ptim, tid, 0);
}

STDMETHODIMP CTextService::ActivateEx(ITfThreadMgr* ptim, TfClientId tid, DWORD /*dwFlags*/)
{
    if (ptim == nullptr) return E_INVALIDARG;
    _pTIM = ptim;
    _pTIM->AddRef();
    _tid = tid;

    // 载入用户词学习表 + 词库数据文件（文件持久化；失败不影响宿主，绝不抛出）
    wchar_t path[MAX_PATH] = { 0 };
    if (GetModuleFileNameW(g_hInst, path, MAX_PATH)) {
        std::wstring p(path);
        size_t pos = p.find_last_of(L"\\/");
        if (pos != std::wstring::npos) p = p.substr(0, pos + 1);
        std::wstring lp = p + L"tip_learn.tsv";
        std::wstring uwp = p + L"tip_user_words.tsv";
        _dllDir = p;
        WIN32_FILE_ATTRIBUTE_DATA cfgFad;
        if (GetFileAttributesExW((p + L"tip_config.ini").c_str(), GetFileExInfoStandard, &cfgFad)) {
            _lastCfgTime = cfgFad.ftLastWriteTime;
        }
        TipCfg cfg = IniLoad(p);
        _assocEnabled = cfg.assoc;                   // 联想开关（默认关）
        _keyLog = cfg.keylog;                        // 按键全量日志（默认关）
        py::SetCandPerPage(cfg.candPerPage);         // 每页候选数（5/7/9）
        py::SetThemeMode((py::ThemeMode)cfg.theme);  // 候选窗主题（0=跟随系统, 1=浅色, 2=深色）
        py::SetUIStyle((py::UIStyle)cfg.style);      // 候选窗风格（默认 Fluent，支持 Linear/macOS/Neo-Brutalism 等）
        py::SetAnimEnabled(cfg.anim != 0);           // 动效开关（默认全开）
        py::SetAnimPreset((py::AnimPreset)cfg.animPreset); // 动效预设方案（水波纹/机械/赛博/禅意）
        py::SetFontSize(cfg.fontSize);               // 候选词字号（22/25/29）
        py::SetCandLayoutDir((py::CandLayoutDir)cfg.layoutDir); // 排版方向（横排/竖排）
        _smartPunct = cfg.smartPunct;                // 成对标点与光标置中

        // 预先确保展厅 WebUI 候选窗热备就绪，实现首字 0ms 闪电弹出
        HWND hWeb = FindWindowW(L"MMfreeWebUICandClass", nullptr);
        if (!hWeb) {
            wchar_t localApp[MAX_PATH] = { 0 };
            std::wstring webExe = L"MMfreeWebUI.exe";
            if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
                webExe = std::wstring(localApp) + L"\\MMfreeIME\\MMfreeWebUI.exe";
            }
            if (GetFileAttributesW(webExe.c_str()) != INVALID_FILE_ATTRIBUTES) {
                ShellExecuteW(nullptr, L"open", webExe.c_str(), nullptr, nullptr, SW_SHOWNOACTIVATE);
            }
        }

        _engine.SetFuzzyConfig(cfg.fuzzy);
        _lexicon.SetFuzzyConfig(cfg.fuzzy);
        std::string a;
        for (size_t i = 0; i < lp.size(); ++i) a += (char)lp[i];   // 仅 ASCII 路径
        _learnPath = a;
        std::string uwa;
        for (size_t i = 0; i < uwp.size(); ++i) uwa += (char)uwp[i];
        _userWordsPath = uwa;
        try {
            _engine.Load(_learnPath);
        } catch (...) {
            TipLog(true, "[warn] 学习表加载异常（已忽略）");
        }
        try {
            _lexicon.LoadUserWords(_userWordsPath);
        } catch (...) {
            TipLog(true, "[warn] 用户词库加载异常（已忽略）");
        }
        std::wstring ubp = p + L"tip_user_bigrams.tsv";
        std::string uba;
        for (size_t i = 0; i < ubp.size(); ++i) uba += (char)ubp[i];
        _userBigramsPath = uba;
        try {
            _lexicon.LoadUserBigrams(_userBigramsPath);
        } catch (...) {
            TipLog(true, "[warn] 用户二元库加载异常（已忽略）");
        }

        // 词库数据文件（与 DLL 同目录；mmap 惰性加载，热区常驻）
        std::wstring dp = p + L"tip_lex.dat";
        std::string da;
        for (size_t i = 0; i < dp.size(); ++i) da += (char)dp[i];
        bool lok = false;
        try {
            lok = _lexicon.Load(da);
        } catch (...) {
            lok = false;
        }
        _lexFailed = !lok;
        // 加载结果一律落盘（可证数字：条目数/CRC/结构校验条数/抽样回查通过率）
        TipLog(true, "[init] dll=%s", Utf8Of(path).c_str());
        TipLog(true, "[init] data=%s loaded=%d version=%u crc=%08X/%08X crcOk=%d structOk=%d structChecked=%d ref=%d/%d rss=%.1fMB",
               da.c_str(), lok ? 1 : 0, _lexicon.BinVersion(), _lexicon.CrcCalc(), _lexicon.CrcStored(),
               _lexicon.CrcOk() ? 1 : 0, _lexicon.StructOk() ? 1 : 0, (int)_lexicon.StructChecked(),
               _lexicon.RefPass(), _lexicon.RefChecked(), (double)RssMB10() / 10.0);
        TipLog(true, "[init] words=%d chars=%d file=%.1fMB loadMs=%.2f hot=%d maxCand=%d assoc=%d keylog=%d",
               (int)_lexicon.WordCount(), (int)_lexicon.CharCount(), _lexicon.FileBytes() / 1e6,
               _lexicon.LoadMs(), (int)_lexicon.HotGroups(), py::kCandPerPage * kMaxPages,
               _assocEnabled ? 1 : 0, _keyLog ? 1 : 0);
        if (!lok) {
            TipLog(true, "[ERROR] 词库未加载（直通模式）：%s", _lexicon.FailReason().c_str());
        }
        // 授权 L2：TIP 侧读 license.dat → CNG 验签 + 机器码（四源取三）+ 试用计时；
        // 结果落 license_state.txt（助手侧据此降级；**永不阻断打字**，只写状态与日志）。
        {
            lic::Result lr;
            lic::FeaturesAllowed(p, &lr);            // 内含 5 分钟缓存 + 写 license_state.txt
            TipLog(true, "[lic] state=%s ok=%d days=%d machine=%s reason=%s",
                   lr.state, lr.ok ? 1 : 0, lr.daysLeft, lr.machine, lr.reason);
        }
        // 版本自检：文件比映像新 → 记一行日志 + 首次候选窗给一次性提示（不阻断打字）
        _staleImage = _DllFileNewerThanImage();
        if (_staleImage) {
            TipLog(true, "[stale] image=%s file-newer=1 -> 首次候选窗提示“输入法已更新，请重启本程序”", kBuildStamp + 10);
        }
    } else {
        _lexFailed = true;
        TipLog(true, "[ERROR] 无法取得 DLL 路径，词库未加载（直通模式）");
    }

    ITfKeystrokeMgr* pKeyMgr = nullptr;
    if (SUCCEEDED(_pTIM->QueryInterface(IID_ITfKeystrokeMgr, (void**)&pKeyMgr)) && pKeyMgr) {
        pKeyMgr->AdviseKeyEventSink(_tid, static_cast<ITfKeyEventSink*>(this), TRUE);
        pKeyMgr->Release();
    }

    // 自动后台静默预热超清透明展厅 WebUI 候选窗 (100% 毫无偏差对标 master_presets_showcase.html)
    {
        HWND hWeb = FindWindowW(L"MMfreeWebUICandClass", nullptr);
        if (!hWeb && !_dllDir.empty()) {
            std::wstring exe = _dllDir + L"MMfreeWebUI.exe";
            ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, nullptr, SW_SHOWNOACTIVATE);
        }
    }
    return S_OK;
}

STDMETHODIMP CTextService::Deactivate()
{
    _HideCandidatesWindow();
    if (_pTIM != nullptr) {
        ITfKeystrokeMgr* pKeyMgr = nullptr;
        if (SUCCEEDED(_pTIM->QueryInterface(IID_ITfKeystrokeMgr, (void**)&pKeyMgr)) && pKeyMgr) {
            pKeyMgr->UnadviseKeyEventSink(_tid);
            pKeyMgr->Release();
        }
        _pTIM->Release();
        _pTIM = nullptr;
    }
    if (_pSavedDocMgr != nullptr) {
        _pSavedDocMgr->Release();
        _pSavedDocMgr = nullptr;
    }
    if (_pComposition != nullptr) {
        _pComposition->Release();
        _pComposition = nullptr;
    }
    if (!_learnPath.empty() && _engine.PendingLearn() > 0) {
        _engine.Save(_learnPath);
    }
    if (!_userWordsPath.empty() && _lexicon.PendingUserWords() > 0) {
        _lexicon.SaveUserWords(_userWordsPath);
    }
    if (!_userBigramsPath.empty() && _lexicon.PendingUserBigrams() > 0) {
        _lexicon.SaveUserBigrams(_userBigramsPath);
    }
    _lastCommittedPy.clear();
    _tid = 0;
    return S_OK;
}

STDMETHODIMP CTextService::OnSetFocus(BOOL fForeground)
{
    __try {
        if (fForeground) {
            // 获得焦点时强行复位所有修饰键与 Shift 记账，防止跨程序切换遗留的脏状态导致打不出字
            _shiftHold = false;
            _shiftDirty = false;
            _shiftComboPending = false;
            _shiftDownTick = 0;
        } else {
            _lastCommittedPy.clear();
            _HideCandidatesWindow();
        }
        return S_OK;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TipLog(true, "[guard] OnSetFocus 捕获异常，已忽略");
        return S_OK;
    }
}

STDMETHODIMP CTextService::OnCompositionTerminated(TfEditCookie /*ecWrite*/, ITfComposition* pComposition)
{
    // 只释放属于自己的引用；调用方（编辑会话）可能已先脱钩，此时 _pComposition 为空，直接跳过
    if (_pComposition != nullptr && _pComposition == pComposition) {
        ITfComposition* pOld = _pComposition;
        _pComposition = nullptr;
        pOld->Release();
    }
    _ResetComposition();
    _lastCommittedPy.clear();
    _HideCandidatesWindow();
    return S_OK;
}

// ---------------- 组合与候选 ----------------
void CTextService::_RetryLexiconLoad()
{
    // 词库未加载自愈重试（每 1.5 秒一次，防启动时文件锁竞争）；单独成函数以满足 __try 无析构对象约束
    static ULONGLONG s_lastLexRetry = 0;
    ULONGLONG now = GetTickCount64();
    if (now - s_lastLexRetry <= 1500 || _dllDir.empty()) return;
    s_lastLexRetry = now;
    std::wstring dp = _dllDir + L"tip_lex.dat";
    std::string da;
    for (size_t i = 0; i < dp.size(); ++i) da += (char)dp[i];
    try {
        if (_lexicon.Load(da)) {
            _lexFailed = false;
            TipLog(true, "[self-heal] 词库自愈重连成功！条目数=%d", (int)_lexicon.WordCount());
        }
    } catch (...) {}
}

void CTextService::_ResetComposition()
{
    _compose.clear();
    _candsAll.clear();
    _candPy.clear();
    _candRemain.clear();
    _page = 0;
    _sel = 0;
    _stepCommittedText.clear();
    _stepCommittedPy.clear();
}

// ================= TSF 内联组合串会话（对齐微软拼音） =================
enum CompSessionAction {
    CSA_UPDATE,  // 光标处内联显示/更新拼音组合串
    CSA_COMMIT,  // 用汉字替换组合串并结束上屏
    CSA_CANCEL   // 清空并取消组合串
};

class CCompositionSession : public ITfEditSession
{
public:
    CCompositionSession(CTextService* pService, ITfContext* pContext, CompSessionAction action, const std::wstring& text, int cursorOffset = 0)
        : _cRef(1), _pService(pService), _pContext(pContext), _action(action), _text(text), _cursorOffset(cursorOffset)
    {
        if (_pContext) _pContext->AddRef();
        InterlockedIncrement(&g_cRefDll);
    }
    ~CCompositionSession()
    {
        if (_pContext) _pContext->Release();
        InterlockedDecrement(&g_cRefDll);
    }

    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj)
    {
        if (ppvObj == nullptr) return E_INVALIDARG;
        *ppvObj = nullptr;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfEditSession)) {
            *ppvObj = static_cast<ITfEditSession*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() { return (ULONG)InterlockedIncrement(&_cRef); }
    STDMETHODIMP_(ULONG) Release()
    {
        LONG c = InterlockedDecrement(&_cRef);
        if (c == 0) delete this;
        return (ULONG)c;
    }

    STDMETHODIMP DoEditSession(TfEditCookie ec)
    {
        __try {
            return _DoEditSessionImpl(ec);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            TipLog(true, "[guard] EditSession 捕获异常，已忽略本次编辑");
            return S_OK;
        }
    }

    HRESULT _DoEditSessionImpl(TfEditCookie ec)
    {
        if (_pService == nullptr || _pContext == nullptr) return S_OK;

        if (_action == CSA_UPDATE) {
            if (_text.empty()) {
                // 【崩溃根因修复】先脱钩再 EndComposition：EndComposition 可能同步回调
                // OnCompositionTerminated（其内部也会 Release），原顺序会双重释放同一 COM 对象，
                // 堆损坏后随机崩在 combase.dll。先置空保证任何路径下恰好释放一次。
                ITfComposition* pComp = _pService->_pComposition;
                _pService->_pComposition = nullptr;
                if (pComp != nullptr) {
                    ITfRange* pRange = nullptr;
                    if (SUCCEEDED(pComp->GetRange(&pRange)) && pRange) {
                        pRange->SetText(ec, 0, L"", 0);
                        pRange->Release();
                    }
                    pComp->EndComposition(ec);
                    pComp->Release();
                }
                return S_OK;
            }

            if (_pService->_pComposition == nullptr) {
                ITfContextComposition* pContextComp = nullptr;
                if (SUCCEEDED(_pContext->QueryInterface(IID_ITfContextComposition, (void**)&pContextComp)) && pContextComp) {
                    ITfInsertAtSelection* pias = nullptr;
                    ITfRange* pRange = nullptr;
                    if (SUCCEEDED(_pContext->QueryInterface(IID_ITfInsertAtSelection, (void**)&pias)) && pias) {
                        pias->InsertTextAtSelection(ec, TF_IAS_QUERYONLY, nullptr, 0, &pRange);
                        pias->Release();
                    }
                    if (pRange != nullptr) {
                        pContextComp->StartComposition(ec, pRange, static_cast<ITfCompositionSink*>(_pService), &_pService->_pComposition);
                        pRange->Release();
                    }
                    pContextComp->Release();
                }
            }

            if (_pService->_pComposition != nullptr) {
                ITfRange* pRange = nullptr;
                if (SUCCEEDED(_pService->_pComposition->GetRange(&pRange)) && pRange) {
                    pRange->SetText(ec, 0, _text.c_str(), (LONG)_text.size());

                    ITfRange* pSelection = nullptr;
                    if (SUCCEEDED(pRange->Clone(&pSelection)) && pSelection) {
                        pSelection->Collapse(ec, TF_ANCHOR_END);
                        TF_SELECTION sel;
                        sel.range = pSelection;
                        sel.style.ase = TF_AE_NONE;
                        sel.style.fInterimChar = FALSE;
                        _pContext->SetSelection(ec, 1, &sel);
                        pSelection->Release();
                    }
                    pRange->Release();
                }
            }
        }
        else if (_action == CSA_COMMIT) {
            if (_pService->_pComposition != nullptr) {
                ITfRange* pRange = nullptr;
                if (SUCCEEDED(_pService->_pComposition->GetRange(&pRange)) && pRange) {
                    pRange->SetText(ec, 0, _text.c_str(), (LONG)_text.size());

                    ITfRange* pSelection = nullptr;
                    if (SUCCEEDED(pRange->Clone(&pSelection)) && pSelection) {
                        pSelection->Collapse(ec, TF_ANCHOR_END);
                        if (_cursorOffset != 0) {
                            LONG shifted = 0;
                            pSelection->ShiftStart(ec, _cursorOffset, &shifted, nullptr);
                            pSelection->Collapse(ec, TF_ANCHOR_START);
                        }
                        TF_SELECTION sel;
                        sel.range = pSelection;
                        sel.style.ase = TF_AE_NONE;
                        sel.style.fInterimChar = FALSE;
                        _pContext->SetSelection(ec, 1, &sel);
                        pSelection->Release();
                    }
                    pRange->Release();
                }
                // 先脱钩再结束：防止 EndComposition 同步回调 OnCompositionTerminated 造成双重释放
                ITfComposition* pEnd = _pService->_pComposition;
                _pService->_pComposition = nullptr;
                if (pEnd != nullptr) {
                    pEnd->EndComposition(ec);
                    pEnd->Release();
                }
            } else {
                bool inserted = false;
                // 1. 优先使用 TSF 核心必需标准接口 GetSelection：所有合规文本输入宿主均强制支持
                TF_SELECTION sel;
                ULONG cFetched = 0;
                if (SUCCEEDED(_pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &cFetched)) && cFetched > 0 && sel.range) {
                    if (SUCCEEDED(sel.range->SetText(ec, 0, _text.c_str(), (LONG)_text.size()))) {
                        sel.range->Collapse(ec, TF_ANCHOR_END);
                        if (_cursorOffset != 0) {
                            LONG shifted = 0;
                            sel.range->ShiftStart(ec, _cursorOffset, &shifted, nullptr);
                            sel.range->Collapse(ec, TF_ANCHOR_START);
                        }
                        _pContext->SetSelection(ec, 1, &sel);
                        inserted = true;
                    }
                    sel.range->Release();
                }
                // 2. 兜底使用可选扩展接口 ITfInsertAtSelection
                if (!inserted) {
                    ITfInsertAtSelection* pias = nullptr;
                    if (SUCCEEDED(_pContext->QueryInterface(IID_ITfInsertAtSelection, (void**)&pias)) && pias) {
                        ITfRange* pRange = nullptr;
                        pias->InsertTextAtSelection(ec, 0, _text.c_str(), (ULONG)_text.size(), &pRange);
                        if (pRange) {
                            pRange->Collapse(ec, TF_ANCHOR_END);
                            if (_cursorOffset != 0) {
                                LONG shifted = 0;
                                pRange->ShiftStart(ec, _cursorOffset, &shifted, nullptr);
                                pRange->Collapse(ec, TF_ANCHOR_START);
                            }
                            TF_SELECTION s;
                            s.range = pRange;
                            s.style.ase = TF_AE_NONE;
                            s.style.fInterimChar = FALSE;
                            _pContext->SetSelection(ec, 1, &s);
                            pRange->Release();
                        }
                        pias->Release();
                    }
                }
            }
        }
        else if (_action == CSA_CANCEL) {
            // 先脱钩再结束：防止 EndComposition 同步回调 OnCompositionTerminated 造成双重释放
            ITfComposition* pCancel = _pService->_pComposition;
            _pService->_pComposition = nullptr;
            if (pCancel != nullptr) {
                ITfRange* pRange = nullptr;
                if (SUCCEEDED(pCancel->GetRange(&pRange)) && pRange) {
                    pRange->SetText(ec, 0, L"", 0);
                    pRange->Release();
                }
                pCancel->EndComposition(ec);
                pCancel->Release();
            }
        }
        return S_OK;
    }

private:
    LONG _cRef;
    CTextService* _pService;
    ITfContext* _pContext;
    CompSessionAction _action;
    std::wstring _text;
    int _cursorOffset;
};

// 微软拼音标准：格式化正文光标处的预编辑串
// 100% 保证用户输入的每一个字母完整保留，绝不吞字、绝不丢字；
// 并按照当前最佳拼音切分在音节之间自然插入隔音符 '（如 gan'jue'hai'x）
static std::wstring FormatCompositionDisplay(const std::string& compose, const std::string& parsedPinyin)
{
    if (compose.empty()) return L"";
    if (compose.find('\'') != std::string::npos || parsedPinyin.empty()) {
        std::wstring w;
        for (char c : compose) w += (wchar_t)c;
        return w;
    }
    std::vector<std::string> syls;
    std::string cur;
    for (size_t i = 0; i <= parsedPinyin.size(); ++i) {
        if (i == parsedPinyin.size() || parsedPinyin[i] == ' ') {
            if (!cur.empty()) { syls.push_back(cur); cur.clear(); }
        } else {
            cur += parsedPinyin[i];
        }
    }
    std::wstring result;
    size_t compIdx = 0;
    for (size_t s = 0; s < syls.size() && compIdx < compose.size(); ++s) {
        const std::string& syl = syls[s];
        size_t matchLen = 0;
        while (matchLen < syl.size() && (compIdx + matchLen) < compose.size()) {
            char cc = compose[compIdx + matchLen];
            char sc = syl[matchLen];
            if (cc == sc || (sc == 'v' && cc == 'u') || (sc == 'u' && cc == 'v')) {
                matchLen++;
            } else {
                break;
            }
        }
        if (matchLen > 0) {
            if (!result.empty()) result += L'\'';
            for (size_t k = 0; k < matchLen; ++k) result += (wchar_t)compose[compIdx + k];
            compIdx += matchLen;
        } else {
            break;
        }
    }
    // 关键底线：无论如何，未匹配的剩余字符 100% 全部追加，绝对不吞字！
    if (compIdx < compose.size()) {
        if (!result.empty()) result += L'\'';
        while (compIdx < compose.size()) result += (wchar_t)compose[compIdx++];
    }
    return result;
}

void CTextService::_UpdateComposition(ITfContext* pic)
{
    if (pic == nullptr) return;
    std::string fullPy;
    if (!_candPy.empty()) {
        fullPy = _candPy[0];
        if (!_candRemain.empty() && !_candRemain[0].empty()) {
            fullPy += " " + _candRemain[0];
        }
    }
    std::wstring w = FormatCompositionDisplay(_compose, fullPy);
    CCompositionSession* pSession = new (std::nothrow) CCompositionSession(this, pic, CSA_UPDATE, w);
    if (pSession) {
        HRESULT hr = E_FAIL;
        pic->RequestEditSession(_tid, pSession, TF_ES_SYNC | TF_ES_READWRITE, &hr);
        pSession->Release();
    }
}

void CTextService::_EndComposition(ITfContext* pic, const std::wstring& text, int cursorOffset)
{
    if (pic == nullptr) return;
    CCompositionSession* pSession = new (std::nothrow) CCompositionSession(this, pic, CSA_COMMIT, text, cursorOffset);
    if (pSession) {
        HRESULT hr = E_FAIL;
        pic->RequestEditSession(_tid, pSession, TF_ES_SYNC | TF_ES_READWRITE, &hr);
        pSession->Release();
    }
}

void CTextService::_CancelComposition(ITfContext* pic)
{
    if (pic == nullptr) return;
    CCompositionSession* pSession = new (std::nothrow) CCompositionSession(this, pic, CSA_CANCEL, L"");
    if (pSession) {
        HRESULT hr = E_FAIL;
        pic->RequestEditSession(_tid, pSession, TF_ES_SYNC | TF_ES_READWRITE, &hr);
        pSession->Release();
    }
}

void CTextService::_UpdateCandidates()
{
    _candsAll.clear();
    _candPy.clear();
    _candRemain.clear();
    _page = 0;
    _sel = 0;
    if (_compose.empty()) return;
    try {
        std::string ctx = _stepCommittedPy.empty() ? _lastCommittedPy : _stepCommittedPy;
        TipCrumb("collect compose='%s' max=%d",
             _compose.size() > 60 ? _compose.substr(0, 60).c_str() : _compose.c_str(),
             py::kCandPerPage * kMaxPages);
    _candsAll = py::CollectCandidatesEx(_engine, _lexicon, _compose, py::kCandPerPage * kMaxPages,
                                            &_candPy, &_candRemain, ctx);
    } catch (...) {
        _candsAll.clear();
        _candPy.clear();
        _candRemain.clear();
        TipLog(true, "[WARN] 单次候选生成异常，已安全容错降级");
    }
}

// 直通模式提示：候选窗首行显示「词库未加载」（≥2 秒节流）
void CTextService::_ShowLexFailedNotice(ITfContext* pic)
{
    static DWORD last = 0;
    DWORD now = GetTickCount();
    if (now - last < 2000) return;
    last = now;
    if (pic == nullptr) return;
    _candsAll.clear();
    _candPy.clear();
    _candsAll.push_back(L"\u3010\u8bcd\u5e93\u672a\u52a0\u8f7d\u3011");   // 【词库未加载】
    _page = 0;
    _sel = 0;
    _ShowCandidatesWindow(pic);
}

int CTextService::_PageCount() const
{
    return py::CandPageCount((int)_candsAll.size());
}

std::vector<std::wstring> CTextService::_PageItems() const
{
    std::vector<std::wstring> out;
    int total = (int)_candsAll.size();
    int start = _page * py::kCandPerPage;
    int n = py::CandPageItemCount(total, _page);
    for (int i = start; i < start + n; ++i)
        out.push_back(_candsAll[i]);
    return out;
}

void CTextService::_FlipPage(int delta)
{
    int pc = _PageCount();
    if (pc <= 1) return;
    int p = _page + delta;
    if (p < 0) p = 0;               // 边界夹取，不循环（实测微软拼音：首页再按上翻仍停首页）
    if (p >= pc) p = pc - 1;
    _page = p;
    _sel = 0;
}

void CTextService::_CaretRectFallback(RECT* prc)
{
    // 兜底：Win32 经典插入符（UWP/自绘控件里不可靠，仅在主路径失败时用）
    GUITHREADINFO gti;
    ZeroMemory(&gti, sizeof(gti));
    gti.cbSize = sizeof(gti);
    if (GetGUIThreadInfo(0, &gti) && gti.hwndCaret != nullptr) {
        POINT pt;
        pt.x = gti.rcCaret.left;
        pt.y = gti.rcCaret.bottom;
        if (ClientToScreen(gti.hwndCaret, &pt)) {
            prc->left = pt.x;
            prc->top = pt.y;
            prc->right = pt.x;
            prc->bottom = pt.y + 16;
            return;
        }
    }
    prc->left = 100; prc->top = 100; prc->right = 100; prc->bottom = 116;
}

BOOL CTextService::_QueryCaretRect(ITfContext* pic, RECT* prc)
{
    if (pic == nullptr || prc == nullptr) return FALSE;
    RECT rc = { 0, 0, 0, 0 };
    BOOL ok = FALSE;
    CTextExtSession* pES = new (std::nothrow) CTextExtSession(this, pic, &rc, &ok);
    if (pES == nullptr) return FALSE;
    HRESULT hrSession = E_FAIL;
    pic->RequestEditSession(_tid, pES, TF_ES_SYNC | TF_ES_READ, &hrSession);
    pES->Release();
    if (SUCCEEDED(hrSession) && ok) {
        *prc = rc;
        return TRUE;
    }
    return FALSE;
}

void CTextService::_ShowCandidatesWindow(ITfContext* pic)
{
    py::CandSpec spec;
    spec.items = _PageItems();
    // 顶部拼音回显：智能音节切分展示（对齐微软拼音 "hai'shi"）
    if (!_candPy.empty() && !_candPy[0].empty()) {
        std::string seg;
        for (char c : _candPy[0]) {
            if (c == ' ') seg += '\'';
            else seg += c;
        }
        spec.compose = seg;
    } else {
        spec.compose = _compose;
    }
    spec.cur = _sel;
    spec.page = _page + 1;
    spec.pages = _PageCount();
    spec.mode = _enMode ? L"\u82f1" : L"\u4e2d";     // 页脚模式指示（Shift+空格 切换）
    int start = _page * py::kCandPerPage;
    for (size_t i = 0; i < spec.items.size(); ++i) {
        size_t g = (size_t)start + i;
        spec.partial.push_back(g < _candRemain.size() && !_candRemain[g].empty());
    }
    if (spec.items.empty()) { _HideCandidatesWindow(); return; }
    // 运行期复检（≤1 次/5s）：宿主在"已经激活并使用中"被换文件的场景，激活时那次检查抓不到，
    // 于是每次弹候选窗前再比一次（只读 1MB 文件头，节流后成本可忽略）。
    if (!_staleImage && !_staleNoticeShown) {
        ULONGLONG now = GetTickCount64();
        if (now - _lastStaleCheck > 5000) {
            _lastStaleCheck = now;
            _staleImage = _DllFileNewerThanImage();
            if (_staleImage) TipLog(true, "[stale] 运行期复检：文件比映像新（宿主在用期间被换）");
        }
    }
    spec.staleNotice = (_staleImage && !_staleNoticeShown);   // 版本自检：每进程只提示一次

    RECT caret = { 100, 100, 100, 116 };
    if (_QueryCaretRect(pic, &caret)) {
        // 主路径：TSF 给的组合串/选区屏幕矩形
    } else {
        _CaretRectFallback(&caret);
    }

    // 位置/尺寸由候选窗按插入符所在显示器工作区夹取（多屏/负坐标/贴边一律不出屏）
    _candWin.Show(nullptr, caret, spec);
    if (spec.staleNotice) {
        _staleNoticeShown = true;
        TipLog(true, "[stale] notice shown（本进程后续不再重复提示）");
    }

    // UI 层记录：当前页/页数/窗口矩形/屏宽（用于核对"绝不出屏"与翻页生效）
    RECT work = { 0, 0, 0, 0 };
    py::CandWorkAreaForPoint(caret.left, caret.bottom, &work);
    const py::CandLayout& L = _candWin.LastLayout();
    TipLog(false, "[ui] page=%d/%d items=%d total=%d sel=%d rect=(%d,%d,%d,%d) "
                  "work=(%d,%d,%d,%d) screen=%dx%d caret=(%d,%d)",
           spec.page, spec.pages, (int)spec.items.size(), (int)_candsAll.size(), _sel,
           L.x, L.y, L.w, L.h,
           (int)work.left, (int)work.top, (int)work.right, (int)work.bottom,
           GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
           (int)caret.left, (int)caret.bottom);
}

void CTextService::_HideCandidatesWindow()
{
    _candWin.Hide();
}

void CTextService::_ClearAssoc()
{
    _assoc.clear();
}

// 联想窗：上屏后立刻给"下一词候选"（无数字前缀；Tab 上屏、Esc 关闭、任意键继续正常输入）
void CTextService::_ShowAssocWindow(ITfContext* pic)
{
    if (_assoc.empty()) return;
    py::CandSpec spec;
    spec.items = _assoc;
    spec.cur = 0;
    spec.page = 1;
    spec.pages = 1;
    spec.mode = _enMode ? L"\u82f1" : L"\u4e2d";
    spec.noIndex = true;

    RECT caret = { 100, 100, 100, 116 };
    if (!_QueryCaretRect(pic, &caret)) _CaretRectFallback(&caret);
    _candWin.Show(nullptr, caret, spec);
    TipLog(false, "[assoc] n=%d top=%s", (int)_assoc.size(), Utf8Of(_assoc[0]).c_str());
}

// 鼠标点选候选（对齐微软拼音：点哪上屏哪、且算"显式选择"会进学习表）。
// 点击发生在候选窗自己的消息循环里（仍是 TIP 线程），焦点上下文要现取。
void CTextService::_OnCandidatePicked(int pageIdx)
{
    if (pageIdx < 0 || pageIdx >= (int)_PageItems().size()) return;
    ITfDocumentMgr* pdm = nullptr;
    ITfContext* pic = nullptr;
    if (_pTIM != nullptr && SUCCEEDED(_pTIM->GetFocus(&pdm)) && pdm != nullptr) {
        pdm->GetTop(&pic);
        pdm->Release();
    }
    if (pic == nullptr) return;
    TipLog(false, "[mouse] pick pageIdx=%d -> global=%d", pageIdx, _page * py::kCandPerPage + pageIdx);
    _CommitGlobal(pic, _page * py::kCandPerPage + pageIdx, true);   // 与数字键同一路径（含学习闸门）
    pic->Release();
}

void CTextService::_CommitText(ITfContext* pic, const std::wstring& text, int cursorOffset)
{
    if (pic == nullptr || text.empty()) return;
    _EndComposition(pic, text, cursorOffset);
}

void CTextService::_CommitGlobal(ITfContext* pic, int globalIdx, bool explicitSel)
{
    if (globalIdx < 0 || globalIdx >= (int)_candsAll.size()) return;
    std::wstring out = _candsAll[globalIdx];
    std::string py = (globalIdx < (int)_candPy.size()) ? _candPy[globalIdx] : _compose;   // 所选候选的拼音串

    // 前缀候选（2026-09-25 P0）：只上屏这一段，剩余拼音留在组合串继续打（分步选择）
    std::string remain = (globalIdx < (int)_candRemain.size()) ? _candRemain[globalIdx] : std::string();
    if (!remain.empty()) {
        if (!_dllDir.empty()) csc::CommitSeq(_dllDir, out, nullptr, nullptr);   // 上屏照常落 CSC 日志
        _CommitText(pic, out);
        _stepCommittedText += out;
        if (!_stepCommittedPy.empty()) _stepCommittedPy += " ";
        _stepCommittedPy += py;
        std::string next;
        for (size_t i = 0; i < remain.size(); ++i)
            if (remain[i] != ' ') next += remain[i];                            // 音节串 -> 字母串
        _compose = next;
        _UpdateComposition(pic);                                               // 光标处更新剩余拼音
        _UpdateCandidates();
        _ShowCandidatesWindow(pic);                                            // 继续显示剩余拼音的候选
        TipLog(false, "[step] \u4e0a\u5c4f %s \u5269\u4f59=%s cands=%d",
               Utf8Of(out).c_str(), _compose.c_str(), (int)_candsAll.size());
        return;                                       // 按键已被上层吃掉（OnKeyDown 里设的）
    }

    _stepCommittedText += out;
    if (!_stepCommittedPy.empty()) _stepCommittedPy += " ";
    _stepCommittedPy += py;

    // CSC 日志：无论学不学都要落（助手据此纠错与判定），一次追加
    std::string cscSeq, cscTicks;
    if (!_dllDir.empty()) csc::CommitSeq(_dllDir, out, &cscSeq, &cscTicks);

    // 记忆与学习决策：
    // 用户自造词/记忆词（>=2字多字词或分步连打整词）：空格确认与显式选择均学入，实现记忆验证加速！
    // 只有在被 CSC 黑名单拦截时才不入库。
    bool isBlocked = (!_dllDir.empty() && csc::IsBlockedText(_dllDir, out));
    if (!isBlocked) {
        if (_stepCommittedText.size() >= 2 && !_stepCommittedPy.empty()) {
            _lexicon.LearnWord(_stepCommittedPy, _stepCommittedText);
            TipLog(true, "[user_word] learn py=%s text=%s count=%zu (by=%s)",
                   _stepCommittedPy.c_str(), Utf8Of(_stepCommittedText).c_str(),
                   _lexicon.UserWordCount(), explicitSel ? "explicit" : "space");
        } else if (_stepCommittedText.size() == 1 && !_stepCommittedPy.empty()) {
            // 单字学习防污染：只有显式选择（按数字键翻页）或输入完整拼音（如打 "lai" 选 "来"）时，
            // 才更新该声母的个性化偏好；单字母盲打按空格被动上屏绝不覆盖声母偏好！
            if (explicitSel || _compose.size() >= 2) {
                char init = _stepCommittedPy[0];
                if (init >= 'A' && init <= 'Z') init = (char)(init - 'A' + 'a');
                if (init >= 'a' && init <= 'z') {
                    _lexicon.LearnInitialChar(init, _stepCommittedText);
                    TipLog(true, "[initial_char] learn '%c' -> %s", init, Utf8Of(_stepCommittedText).c_str());
                }
            }
        }
        if (explicitSel || _stepCommittedText.size() >= 2) {
            _engine.Learn(_compose, py);
        }
        // 动态二元搭配自学习（第三阶段）：
        // 若刚刚上屏了前词且当前又上屏了后词，且非同一词（避免重复），记入用户个性化二元搭配表
        // 【重要约束】：单字母声母盲打（_compose.size() == 1 && !explicitSel）不记录二元搭配，防止死循环污染
        if (!_lastCommittedPy.empty() && !py.empty() && _lastCommittedPy != py &&
            (_compose.size() >= 2 || explicitSel)) {
            TipCrumb("learn-bigram '%s' -> '%s'", _lastCommittedPy.c_str(), py.c_str());
            _lexicon.LearnBigram(_lastCommittedPy, py, out);
            TipLog(true, "[user_bigram] learn '%s' -> '%s' (%s) count=%zu",
                   _lastCommittedPy.c_str(), py.c_str(), Utf8Of(out).c_str(),
                   _lexicon.UserBigramCount());
        }
    } else {
        TipLog(true, "[learn] 黑名单拦截 text=%s", Utf8Of(out).c_str());
    }

    if (!isBlocked && !_userBigramsPath.empty()) {
        ULONGLONG now = GetTickCount64();
        bool need = (_lexicon.PendingUserBigrams() >= 5) || (_lastUserBigramsSave == 0) || (now - _lastUserBigramsSave >= 10000);
        if (need) {
            ULONGLONG t0 = GetTickCount64();
            bool ok = _lexicon.SaveUserBigrams(_userBigramsPath);
            _lastUserBigramsSave = now;
            TipLog(true, "[user_bigrams] save=%d entries=%zu pending=%d costMs=%.2f",
                   ok ? 1 : 0, _lexicon.UserBigramCount(), _lexicon.PendingUserBigrams(),
                   (double)(GetTickCount64() - t0));
        }
    }

    if (!isBlocked && !_userWordsPath.empty()) {
        ULONGLONG now = GetTickCount64();
        bool need = (_lexicon.PendingUserWords() >= 5) || (_lastUserWordsSave == 0) || (now - _lastUserWordsSave >= 10000);
        if (need) {
            ULONGLONG t0 = GetTickCount64();
            bool ok = _lexicon.SaveUserWords(_userWordsPath);
            _lastUserWordsSave = now;
            TipLog(true, "[user_words] save=%d entries=%zu pending=%d costMs=%.2f",
                   ok ? 1 : 0, _lexicon.UserWordCount(), _lexicon.PendingUserWords(),
                   (double)(GetTickCount64() - t0));
        }
    }
    if (!isBlocked && !_learnPath.empty()) {
        ULONGLONG now = GetTickCount64();
        bool need = (_engine.PendingLearn() >= 10) || (_lastLearnSave == 0) || (now - _lastLearnSave >= 15000);
        if (need) {
            ULONGLONG t0 = GetTickCount64();
            bool ok = _engine.Save(_learnPath);
            _lastLearnSave = now;
            TipLog(true, "[learn] save=%d entries=%d pending=%d costMs=%.2f",
                   ok ? 1 : 0, (int)_engine.EntryCount(), _engine.PendingLearn(),
                   (double)(GetTickCount64() - t0));
        }
    }
    _CommitText(pic, out);
    // CSC 日志已在本函数开头 CommitSeq 落盘（一次追加，含回执认领用的 seq）
    _lastCommittedPy = _stepCommittedPy;
    _ResetComposition();

    // 联想（③）：按二元表算"下一词候选"。默认关闭（tip_config.ini: assoc=1 才开）——
    // 关闭时不查表、不弹窗、不留任何提示，与微软拼音"上屏后什么都不弹"一致。
    _ClearAssoc();
    if (_assocEnabled && !py.empty() && _lexicon.Loaded()) {
        std::vector<std::string> syls;
        std::string one;
        for (size_t i = 0; i <= py.size(); ++i) {
            if (i == py.size() || py[i] == ' ') {
                if (!one.empty()) { syls.push_back(one); one.clear(); }
            } else {
                one += py[i];
            }
        }
        if (!syls.empty()) _assoc = _lexicon.NextWords(syls, 3);
    }
    if (!_assoc.empty()) _ShowAssocWindow(pic);
    else _HideCandidatesWindow();
}

void CTextService::_CheckConfigReload()
{
    ULONGLONG now = GetTickCount64();
    if (now - _lastCfgCheck < 250) return; // 250ms 节流检测，开销微秒级
    _lastCfgCheck = now;
    std::wstring iniPath = GetTipConfigPath(_dllDir);
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (GetFileAttributesExW(iniPath.c_str(), GetFileExInfoStandard, &fad)) {
        if (CompareFileTime(&fad.ftLastWriteTime, &_lastCfgTime) != 0) {
            _lastCfgTime = fad.ftLastWriteTime;
            TipCfg cfg = IniLoad(_dllDir);
            _assocEnabled = cfg.assoc;
            _keyLog = cfg.keylog;
            py::SetCandPerPage(cfg.candPerPage);
            py::SetThemeMode((py::ThemeMode)cfg.theme);
            py::SetUIStyle((py::UIStyle)cfg.style);
            py::SetAnimEnabled(cfg.anim != 0);
            py::SetAnimPreset((py::AnimPreset)cfg.animPreset);
            py::SetFontSize(cfg.fontSize);
            py::SetCandLayoutDir((py::CandLayoutDir)cfg.layoutDir);
            _smartPunct = cfg.smartPunct;
            _engine.SetFuzzyConfig(cfg.fuzzy);
            _lexicon.SetFuzzyConfig(cfg.fuzzy);
            _candWin.ApplyCornerPreference();
        }
    }
}

// ---------------- 按键 ----------------
STDMETHODIMP CTextService::OnTestKeyDown(ITfContext* /*pic*/, WPARAM wParam,
                                         LPARAM /*lParam*/, BOOL* pfEaten)
{
    if (pfEaten == nullptr) return E_INVALIDARG;
    __try {
        return _OnTestKeyDownBody(wParam, pfEaten);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *pfEaten = FALSE;
        TipLog(true, "[guard] OnTestKeyDown 捕获异常，放行按键 wParam=0x%X", (unsigned)wParam);
        return S_OK;
    }
}

HRESULT CTextService::_OnTestKeyDownBody(WPARAM wParam, BOOL* pfEaten)
{
    _CheckConfigReload();
    _KeyLog("testdown", wParam);

    // Shift 短按判定（对齐微软拼音：Shift 单键按下-抬起＝中英切换）。
    // 键按下测试阶段对每个键都会调用；Shift 按住期间出现过任何其它键就不算"短按"，
    // 于是 Shift+字母 / Shift+点击 等组合键的语义完全不受影响。
    // 2026-09-26 加固：三种 Shift 虚拟键都收（VK_SHIFT/VK_LSHIFT/VK_RSHIFT），并逐次落日志——
    // 真机排查时"日志里有没有 [shift] 行"直接区分"宿主没送事件"与"送了我没判定通过"。
    _NoteTestPath();
    _ShiftNote(wParam);

    if (_lexFailed) {
        // 词库未加载自愈重试（每 1.5 秒尝试重试一次，防止启动时沙箱占用或文件锁竞争）
        _RetryLexiconLoad();
        if (_lexFailed) {
            *pfEaten = FALSE;
            return S_OK;
        }
    }
    if (_HasCtrlOrAltDown()) { *pfEaten = FALSE; return S_OK; }

    // CapsLock 开启状态（大写锁定）处理：
    // 若当前无组合串且大写锁定开启：全面对齐 Windows 默认微软拼音，所有键直接放行给系统输出原生大写/英文
    if (_compose.empty() && _IsCapsLockOn()) {
        *pfEaten = FALSE;
        return S_OK;
    }
    // CapsLock 键本身：若无组合串，直接放行，让系统正常切换大小写状态
    if (wParam == VK_CAPITAL && _compose.empty()) {
        *pfEaten = FALSE;
        return S_OK;
    }

    bool eat = false;
    BOOL shift = _HasShiftDown();
    if (_enMode) { *pfEaten = FALSE; return S_OK; }                 // 英文模式：全键放行
    else if (!_compose.empty()) {
        bool inVMode = (_compose[0] == 'v' || _compose[0] == 'V');
        if (inVMode) {
            // 微软拼音 v 模式按键拦截
            if (_IsAlphaVk(wParam)) eat = true;
            else if (_IsDigitVk(wParam) || (wParam >= VK_NUMPAD0 && wParam <= VK_NUMPAD9)) eat = true;
            else if (wParam == VK_OEM_PERIOD || wParam == VK_DECIMAL) eat = true;
            else if (wParam == VK_OEM_PLUS || wParam == VK_ADD || wParam == VK_OEM_MINUS || wParam == VK_SUBTRACT ||
                     wParam == VK_MULTIPLY || wParam == VK_DIVIDE || wParam == VK_OEM_2) eat = true;
            else if (shift == TRUE && (wParam == '8' || wParam == VK_OEM_PLUS || wParam == '9' || wParam == '0' || wParam == '6' || wParam == '5')) eat = true;
            else if (wParam == VK_BACK || wParam == VK_ESCAPE || wParam == VK_SPACE || wParam == VK_RETURN) eat = true;
            else if (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP || wParam == VK_DOWN) eat = true;
            else if (wParam == VK_PRIOR || wParam == VK_NEXT) eat = true;
        } else {
            // 常规输入中途：
            if (_IsAlphaVk(wParam)) eat = true;
            else if (wParam == VK_BACK || wParam == VK_ESCAPE || wParam == VK_SPACE || wParam == VK_RETURN) eat = true;
            else if (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP || wParam == VK_DOWN) eat = true; // 方向键导航高亮与翻页
            else if (shift == FALSE && (wParam == VK_OEM_COMMA || wParam == VK_OEM_PERIOD)) eat = true; // 逗号/句号翻页
            else if (shift == FALSE && wParam == VK_OEM_7) eat = true; // 分词隔音符 '
            else if (shift == FALSE && wParam == VK_OEM_1 && py::CandPageItemCount((int)_candsAll.size(), _page) >= 2) eat = true; // 分号次选键
            else if (_IsDigitVk(wParam) && wParam != '0') {
                int idx = (int)(wParam - '1');
                eat = (idx >= 0 && idx < py::CandPageItemCount((int)_candsAll.size(), _page));
            }
            else if (wParam == VK_PRIOR || wParam == VK_NEXT ||
                     wParam == VK_OEM_MINUS || wParam == VK_OEM_PLUS ||
                     wParam == VK_OEM_4 || wParam == VK_OEM_6) eat = true;
            else if (py::IsCnPunctVk(wParam, shift == TRUE)) eat = true;   // 组合中：上屏首选+标点
        }
    }
    else {
        // 无组合串状态：
        if (!_assoc.empty() && (wParam == VK_TAB || wParam == VK_ESCAPE)) eat = true;  // 联想
        else if (_IsAlphaVk(wParam)) eat = true;
        else if (py::IsCnPunctVk(wParam, shift == TRUE)) eat = true;    // 空串：直接上屏标点
    }
    *pfEaten = eat ? TRUE : FALSE;
    return S_OK;
}

STDMETHODIMP CTextService::OnKeyDown(ITfContext* pic, WPARAM wParam,
                                     LPARAM lParam, BOOL* pfEaten)
{
    if (pfEaten == nullptr) return E_INVALIDARG;
    *pfEaten = FALSE;
    __try {
        return _OnKeyDownImpl(pic, wParam, lParam, pfEaten);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *pfEaten = FALSE;
        TipLog(true, "[guard] OnKeyDown 捕获异常，放行按键 wParam=0x%X", (unsigned)wParam);
        return S_OK;
    }
}

HRESULT CTextService::_OnKeyDownImpl(ITfContext* pic, WPARAM wParam,
                                     LPARAM /*lParam*/, BOOL* pfEaten)
{
    TipCrumb("key vk=0x%04X compose='%s' en=%d", (unsigned)wParam,
             _compose.size() > 60 ? _compose.substr(0, 60).c_str() : _compose.c_str(),
             _enMode ? 1 : 0);
    _CheckConfigReload();
    _KeyLog("keydown", wParam);
    _ShiftNote(wParam);        // 新版记事本只走 OnKeyDown：记账必须在这里也做一份
    if (pic == nullptr || _HasCtrlOrAltDown()) return S_OK;

    // CapsLock 键处理（全面对齐微软拼音）：
    if (wParam == VK_CAPITAL) {
        // 如果当前有正在键入的拼音，按 CapsLock 则将当前拼音以大写英文字符直接上屏
        if (!_compose.empty()) {
            std::wstring upper;
            for (char c : _compose) {
                upper += (wchar_t)toupper((unsigned char)c);
            }
            _CommitText(pic, upper);
            _ResetComposition();
            _lastCommittedPy.clear();
            _HideCandidatesWindow();
        }
        // 放行 CapsLock 键本身，让操作系统正常切换 CapsLock 锁状态与键盘指示灯
        *pfEaten = FALSE;
        return S_OK;
    }

    // 若大写锁定处于开启状态且当前无组合串：直接放行所有按键（输出大写字母、原生标点等）
    if (_compose.empty() && _IsCapsLockOn()) {
        *pfEaten = FALSE;
        return S_OK;
    }

    BOOL shift = _HasShiftDown();

    // 联想（③）：Tab 上屏首个 / Esc 关闭 / 其它键收起后照常处理（数字键不接管，避免误吞）
    if (!_assoc.empty() && _compose.empty()) {
        if (wParam == VK_TAB) {
            std::wstring w = _assoc[0];
            _ClearAssoc();
            _HideCandidatesWindow();
            TipLog(false, "[assoc] Tab \u4e0a\u5c4f %s", Utf8Of(w).c_str());
            _CommitText(pic, w);
            *pfEaten = TRUE;
            return S_OK;
        }
        _ClearAssoc();
        _HideCandidatesWindow();
        if (wParam == VK_ESCAPE) {
            *pfEaten = TRUE;
            return S_OK;
        }
    }

    // Shift 本身在按下阶段不做任何事：短按的判定与切换都在抬起阶段（OnTestKeyUp/OnKeyUp）
    if (_IsShiftVk(wParam)) return S_OK;    // 不吞：Shift+字母/Shift+点击语义保持系统行为
    if (_enMode) return S_OK;               // 英文模式：全键放行（不出候选）

    if (_lexFailed) {                       // 直通模式：只放行按键、不出候选（候选窗给出提示）
        if (_IsAlphaVk(wParam)) _ShowLexFailedNotice(pic);
        return S_OK;
    }

    if (_IsAlphaVk(wParam)) {
        _compose += _Lower(wParam);
        LARGE_INTEGER t0, t1;
        QueryPerformanceCounter(&t0);
        _UpdateCandidates();
        QueryPerformanceCounter(&t1);
        _UpdateComposition(pic);                         // 光标处内联显示当前带隔音符拼音！
        if (TipDebugOn()) {
            std::wstring top;
            for (size_t i = 0; i < _candsAll.size() && i < 5; ++i) {
                if (i) top += L" ";
                top += _candsAll[i];
            }
            std::string pys;
            for (size_t i = 0; i < _candPy.size() && i < 5; ++i) {
                if (i) pys += " | ";
                pys += _candPy[i];
            }
            TipLog(false, "[key] '%c' compose=%s cands=%d pys=[%s] top5=[%s] ms=%.2f",
                   _Lower(wParam), _compose.c_str(), (int)_candsAll.size(), pys.c_str(),
                   Utf8Of(top).c_str(), QpcMs(t0, t1));
        }
        _ShowCandidatesWindow(pic);
        *pfEaten = TRUE;
        return S_OK;
    }

    // v 模式数字与算术运算符输入处理（第三阶段：对齐微软拼音 v 模式）
    if (!_compose.empty() && (_compose[0] == 'v' || _compose[0] == 'V')) {
        char appendChar = 0;
        if (_IsDigitVk(wParam)) {
            appendChar = (char)wParam; // '0' ~ '9'
        } else if (wParam >= VK_NUMPAD0 && wParam <= VK_NUMPAD9) {
            appendChar = (char)('0' + (wParam - VK_NUMPAD0));
        } else if (wParam == VK_OEM_PERIOD || wParam == VK_DECIMAL) {
            appendChar = '.';
        } else if (wParam == VK_OEM_PLUS || wParam == VK_ADD || (shift && wParam == VK_OEM_PLUS)) {
            appendChar = '+';
        } else if (wParam == VK_OEM_MINUS || wParam == VK_SUBTRACT) {
            appendChar = '-';
        } else if (wParam == VK_MULTIPLY || (shift && wParam == '8')) {
            appendChar = '*';
        } else if (wParam == VK_DIVIDE || (!shift && wParam == VK_OEM_2)) {
            appendChar = '/';
        } else if (shift && wParam == '9') {
            appendChar = '(';
        } else if (shift && wParam == '0') {
            appendChar = ')';
        } else if (shift && wParam == '6') {
            appendChar = '^';
        } else if (shift && wParam == '5') {
            appendChar = '%';
        }

        if (appendChar != 0) {
            _compose += appendChar;
            _UpdateCandidates();
            _UpdateComposition(pic);
            _ShowCandidatesWindow(pic);
            *pfEaten = TRUE;
            return S_OK;
        }
    }

    // 拼音组合状态下的专用按键：单引号隔音符、逗号/句号翻页、减号/等号翻页、分号次选
    if (!_compose.empty() && shift == FALSE) {
        // 单引号隔音符（未按 Shift）：例如 xi'an
        if (wParam == VK_OEM_7) {
            _compose += '\'';
            _UpdateCandidates();
            _UpdateComposition(pic);
            _ShowCandidatesWindow(pic);
            *pfEaten = TRUE;
            return S_OK;
        }

        // 逗号/句号翻页（多页时翻页；单页则落入下方标点上屏）
        if (wParam == VK_OEM_COMMA) {
            if (_PageCount() > 1) {
                _FlipPage(-1);
                _sel = 0;
                _ShowCandidatesWindow(pic);
                *pfEaten = TRUE;
                return S_OK;
            }
        }
        if (wParam == VK_OEM_PERIOD) {
            if (_PageCount() > 1) {
                _FlipPage(1);
                _sel = 0;
                _ShowCandidatesWindow(pic);
                *pfEaten = TRUE;
                return S_OK;
            }
        }

        // 分号次选键：直接上屏当前页第 2 候选！
        if (wParam == VK_OEM_1 && _PageItems().size() >= 2) {
            _CommitGlobal(pic, _page * py::kCandPerPage + 1, true);
            *pfEaten = TRUE;
            return S_OK;
        }

        // 翻页键：减号 - / 等号 = / PageUp / PageDown / [ / ]
        if (wParam == VK_OEM_MINUS || wParam == VK_PRIOR || wParam == VK_OEM_4) {
            if (_PageCount() > 1) {
                _FlipPage(-1);
                _sel = 0;
                _ShowCandidatesWindow(pic);
                *pfEaten = TRUE;
                return S_OK;
            }
        }
        if (wParam == VK_OEM_PLUS || wParam == VK_NEXT || wParam == VK_OEM_6) {
            if (_PageCount() > 1) {
                _FlipPage(1);
                _sel = 0;
                _ShowCandidatesWindow(pic);
                *pfEaten = TRUE;
                return S_OK;
            }
        }
    }

    // 中文标点与智能成对匹配（对齐微软拼音标准与现代输入法智能匹配）
    py::SmartPunctResult punctRes = py::GetSmartPunct(wParam, shift == TRUE, _smartPunct, &_quote2Open, &_quote1Open);
    if (punctRes.text != nullptr) {
        if (!_compose.empty()) _CommitGlobal(pic, _page * py::kCandPerPage + _sel, false);
        _CommitText(pic, punctRes.text, punctRes.cursorOffset);
        _lastCommittedPy.clear();
        *pfEaten = TRUE;
        return S_OK;
    }
    if (_compose.empty()) return S_OK;

    // 方向键导航候选词高亮与翻页（支持横排与竖排自适应习惯）
    bool isVertical = (py::GetCandLayoutDir() == py::CandLayoutDir::Vertical);
    bool nextItemKey = isVertical ? (wParam == VK_DOWN) : (wParam == VK_RIGHT);
    bool prevItemKey = isVertical ? (wParam == VK_UP) : (wParam == VK_LEFT);
    bool nextPageKey = isVertical ? (wParam == VK_RIGHT) : (wParam == VK_DOWN);
    bool prevPageKey = isVertical ? (wParam == VK_LEFT) : (wParam == VK_UP);

    if (nextItemKey) {
        int curPageCount = (int)_PageItems().size();
        if (curPageCount > 0) {
            if (_sel + 1 < curPageCount) {
                _sel++;
            } else if (_page + 1 < _PageCount()) {
                _FlipPage(1);
                _sel = 0;
            }
            _ShowCandidatesWindow(pic);
            *pfEaten = TRUE;
            return S_OK;
        }
    }
    if (prevItemKey) {
        if (_sel > 0) {
            _sel--;
        } else if (_page > 0) {
            _FlipPage(-1);
            _sel = (int)_PageItems().size() - 1;
            if (_sel < 0) _sel = 0;
        }
        _ShowCandidatesWindow(pic);
        *pfEaten = TRUE;
        return S_OK;
    }
    if (nextPageKey) {
        if (_PageCount() > 1) {
            _FlipPage(1);
            _sel = 0;
            _ShowCandidatesWindow(pic);
            *pfEaten = TRUE;
            return S_OK;
        }
    }
    if (prevPageKey) {
        if (_PageCount() > 1) {
            _FlipPage(-1);
            _sel = 0;
            _ShowCandidatesWindow(pic);
            *pfEaten = TRUE;
            return S_OK;
        }
    }

    if (wParam == VK_BACK) {
        _compose.erase(_compose.size() - 1);
        if (_compose.empty()) {
            _CancelComposition(pic);                     // 删空则取消光标处内联组合
            _ResetComposition();
            _lastCommittedPy.clear();
            _HideCandidatesWindow();
        } else {
            _UpdateCandidates();
            _UpdateComposition(pic);                     // 光标处实时减少拼音并更新隔音符
            _ShowCandidatesWindow(pic);
        }
        {
            std::wstring top;
            for (size_t i = 0; i < _candsAll.size() && i < 5; ++i) {
                if (i) top += L" ";
                top += _candsAll[i];
            }
            TipLog(false, "[key] <BS> compose=%s cands=%d top5=[%s]",
                   _compose.c_str(), (int)_candsAll.size(), Utf8Of(top).c_str());
        }
        *pfEaten = TRUE;
        return S_OK;
    }
    if (wParam == VK_ESCAPE) {
        _CancelComposition(pic);                         // Esc 取消内联组合
        _ResetComposition();
        _lastCommittedPy.clear();
        _HideCandidatesWindow();
        *pfEaten = TRUE;
        return S_OK;
    }
    if (wParam == VK_SPACE) {
        _CommitGlobal(pic, _page * py::kCandPerPage + _sel, false);   // 空格确认首选
        *pfEaten = TRUE;
        return S_OK;
    }
    if (wParam == VK_RETURN) {
        // 回车：直接上屏原始字母并结束内联组合
        std::wstring w;
        for (size_t i = 0; i < _compose.size(); ++i) w += (wchar_t)_compose[i];
        _EndComposition(pic, w);
        _ResetComposition();
        _lastCommittedPy.clear();
        _HideCandidatesWindow();
        *pfEaten = TRUE;
        return S_OK;
    }
    if (_IsDigitVk(wParam) && wParam != '0') {
        int idx = (int)(wParam - '1');                 // 1-9 -> 0-8（映射当前页）
        int g = _page * py::kCandPerPage + idx;
        if (idx >= 0 && idx < (int)_PageItems().size()) {
            _CommitGlobal(pic, g, true);            // 数字键＝显式选择，才学习
            *pfEaten = TRUE;
        }
        return S_OK;
    }
    // 翻页：PageUp/PageDown、- / = 、[ / ] 全部接入（上翻/下翻各两套键位）
    if (wParam == VK_PRIOR || wParam == VK_OEM_MINUS || wParam == VK_OEM_4) {
        _FlipPage(-1);
        _sel = 0;
        _ShowCandidatesWindow(pic);
        *pfEaten = TRUE;
        return S_OK;
    }
    if (wParam == VK_NEXT || wParam == VK_OEM_PLUS || wParam == VK_OEM_6) {
        _FlipPage(1);
        _sel = 0;
        _ShowCandidatesWindow(pic);
        *pfEaten = TRUE;
        return S_OK;
    }
    return S_OK;
}

// ---------------- 版本自检（2026-09-26）：跑的是旧映像就给一条一次性提示 ----------------
// 原理：编译期戳随每次 build 变化；把**本进程映像里的戳**与**安装目录当前 DLL 文件里的戳**比对。
// 两者不一致 = 文件已被新构建替换，而 Windows 不会热替换已加载的 DLL（本进程仍是旧映像）。
// 只提示、不阻断：打字/候选逻辑一律照常，提示只在候选窗页脚出现一次（每进程）。
bool CTextService::_DllFileNewerThanImage()
{
    if (_dllDir.empty()) return false;
    std::wstring p = _dllDir + L"tip_x64.dll";
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::string buf;
    char tmp[65536];
    DWORD got = 0;
    const size_t kMax = 1024 * 1024;          // 戳在 .rdata 前部，1MB 足够
    while (buf.size() < kMax && ReadFile(h, tmp, sizeof(tmp), &got, nullptr) && got > 0)
        buf.append(tmp, (size_t)got);
    CloseHandle(h);
    size_t pos = buf.find("MMFLBUILD:");
    if (pos == std::string::npos) return false;      // 文件里没有戳：不判定（宁可不提示，不误报）
    std::string inFile = buf.substr(pos, sizeof(kBuildStamp) - 1);
    return inFile != std::string(kBuildStamp);
}

// 按键事件全量日志（tip_config.ini: keylog=1；默认关，成本=一次 bool 判断）。
// 用途：宿主分类/事件投递排查——"这个宿主到底把哪些键送进 TSF、修饰键状态是啥"一行看清。
void CTextService::_KeyLog(const char* phase, WPARAM vk)
{
    if (!_keyLog) return;
    TipLog(false, "[klog] %s vk=0x%02X ctrl=%d shift=%d alt=%d hold=%d dirty=%d compose=%d",
           phase, (unsigned)vk,
           (GetKeyState(VK_CONTROL) & 0x8000) ? 1 : 0,
           (GetKeyState(VK_SHIFT) & 0x8000) ? 1 : 0,
           (GetKeyState(VK_MENU) & 0x8000) ? 1 : 0,
           _shiftHold ? 1 : 0, (_shiftDirty || _shiftComboPending) ? 1 : 0, (int)_compose.size());
}

// 宿主画像：这个宿主走不走 ITfKeyEventSink 的 OnTest* 回调（每进程只记一次）。
// 实测（2026-09-26）：新版记事本**只调 OnKeyDown/OnKeyUp，从不调 OnTestKeyDown/OnTestKeyUp**——
// 这正是"Shift 短按切不动"的根因：老代码把记账全放在 OnTestKeyDown 里，那个入口压根没被调用。
void CTextService::_NoteTestPath()
{
    if (_testKeySeen) return;
    _testKeySeen = true;
    TipLog(true, "[host] ontestkey=yes");
}

// Shift/组合键记账：**两个按下入口都要记**（宿主二选一，见 _NoteTestPath 的实测）。
//   ① saw shift down -> _shiftHold=true（短按判定"先见过按下"）
//   ② 非 Shift 键按下：记 _lastOtherKey；若物理 Shift 正按住 -> 该键是 Shift 组合（Shift+字母/Shift+点击），
//      本次 Shift 抬起**绝不算短按**；hold 中按别的键再标 _shiftDirty。
void CTextService::_ShiftNote(WPARAM vk)
{
    if (_IsShiftVk(vk)) {
        if (!_shiftDownSeen) {
            _shiftDownSeen = true;
            TipLog(true, "[host] shift-keydown=yes");
        }
        if (!_shiftHold) {
            TipLog(false, "[shift] down vk=0x%02X", (unsigned)vk);
            _shiftDownTick = GetTickCount64();
        }
        _shiftHold = true;
        _shiftDirty = false;
    } else {
        _lastOtherKey = GetTickCount64();
        if (_HasShiftDown()) _shiftComboPending = true;
        if (_shiftHold && !_shiftDirty) {
            TipLog(false, "[shift] dirty by vk=0x%02X", (unsigned)vk);
            _shiftDirty = true;
        }
    }
}

// 中英切换（严格对齐微软拼音标准物理按键法则）：
// Shift 单键"短按"＝真正检测到物理按下 + 抬起，期间没碰过别的键、没按鼠标键，且按住时间在合理范围内（≤500ms）。
// 彻底杜绝无按下的孤立 KeyUp 导致中英文模式意外切换、从而打不出字！
void CTextService::_TryShiftToggle(ITfContext* pic, const char* phase, WPARAM vk)
{
    const ULONGLONG kTapDebounceMs = 280;   // 去抖：距上次切换 <280ms 不切（双击 Shift 只切一次）
    const ULONGLONG kMaxHoldMs = 500;       // 长按超过 500ms 视为修饰键等待或思考，不切中英

    ULONGLONG now = GetTickCount64();
    bool hadHold = _shiftHold;
    bool dirty = _shiftDirty || _shiftComboPending;
    ULONGLONG holdDuration = (now >= _shiftDownTick) ? (now - _shiftDownTick) : 0;
    bool clean = hadHold && !dirty && (holdDuration <= kMaxHoldMs);

    _shiftHold = false;
    _shiftDirty = false;
    _shiftComboPending = false;
    _shiftDownTick = 0;

    // 严密物理法则：必须真正检测到物理按下（hadHold）且未被污染（clean），绝不接受任何幽灵 keyup
    if (!clean) {
        TipLog(false, "[shift] %s vk=0x%02X no-hold-or-dirty (hold=%d dirty=%d dur=%llums) -> passthrough",
               phase, (unsigned)vk, hadHold ? 1 : 0, dirty ? 1 : 0, (unsigned long long)holdDuration);
        return;
    }
    if (_HasCtrlOrAltDown()) {
        TipLog(false, "[shift] %s vk=0x%02X with ctrl/alt -> passthrough", phase, (unsigned)vk);
        return;
    }
    if ((GetKeyState(VK_LBUTTON) & 0x8000) || (GetKeyState(VK_RBUTTON) & 0x8000)) {
        TipLog(false, "[shift] %s vk=0x%02X with mouse button -> passthrough", phase, (unsigned)vk);
        return;
    }
    if (_lastShiftToggle != 0 && now - _lastShiftToggle < kTapDebounceMs) {
        TipLog(false, "[shift] %s vk=0x%02X debounce (%llu ms since last toggle) -> passthrough",
               phase, (unsigned)vk, (unsigned long long)(now - _lastShiftToggle));
        return;
    }
    _lastShiftToggle = now;

    if (!_compose.empty()) {
        // 实测微软拼音：组合串中 Shift 短按＝「组合串按原始字母上屏 + 切到英文」
        std::wstring raw;
        for (size_t i = 0; i < _compose.size(); ++i) raw += (wchar_t)_compose[i];
        _ClearAssoc();
        if (pic != nullptr) _EndComposition(pic, raw);
        _ResetComposition();
        _lastCommittedPy.clear();
        _HideCandidatesWindow();
        _enMode = true;
        TipLog(true, "[mode] EN (shift tap %s with composition -> raw 上屏 %s)",
               phase, Utf8Of(raw).c_str());
        return;
    }
    _enMode = !_enMode;
    if (_enMode) _lastCommittedPy.clear();
    TipLog(true, "[mode] %s (shift tap %s)", _enMode ? "EN" : "CN", phase);
    _HideCandidatesWindow();
}

STDMETHODIMP CTextService::OnTestKeyUp(ITfContext* pic, WPARAM wParam, LPARAM, BOOL* pfEaten)
{
    if (pfEaten == nullptr) return E_INVALIDARG;
    *pfEaten = FALSE;
    __try {
        _KeyLog("testup", wParam);
        _NoteTestPath();
        if (!_IsShiftVk(wParam)) return S_OK;
        _TryShiftToggle(pic, "testup", wParam);
        return S_OK;                  // 不吞 Shift 抬起：宿主 app 照常收到修饰键事件（零副作用）
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TipLog(true, "[guard] OnTestKeyUp 捕获异常，已忽略 wParam=0x%X", (unsigned)wParam);
        return S_OK;
    }
}

STDMETHODIMP CTextService::OnKeyUp(ITfContext* pic, WPARAM wParam, LPARAM, BOOL* pfEaten)
{
    if (pfEaten == nullptr) return E_INVALIDARG;
    *pfEaten = FALSE;
    __try {
        _KeyLog("keyup", wParam);
        // 兜底：宿主只调 OnKeyUp 不调 OnTestKeyUp 时，切换在这里完成（已经处理过则自动跳过）
        if (_IsShiftVk(wParam)) _TryShiftToggle(pic, "keyup", wParam);
        return S_OK;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TipLog(true, "[guard] OnKeyUp 捕获异常，已忽略 wParam=0x%X", (unsigned)wParam);
        return S_OK;
    }
}

STDMETHODIMP CTextService::OnPreservedKey(ITfContext*, REFGUID, BOOL* pfEaten)
{
    if (pfEaten == nullptr) return E_INVALIDARG;
    *pfEaten = FALSE;
    return S_OK;
}

// ================= CEditSession =================
CEditSession::CEditSession(ITfContext* pContext, const std::wstring& text)
    : _cRef(1), _pContext(pContext), _text(text)
{
    if (_pContext) _pContext->AddRef();
    InterlockedIncrement(&g_cRefDll);
}

CEditSession::~CEditSession()
{
    if (_pContext) _pContext->Release();
    InterlockedDecrement(&g_cRefDll);
}

STDMETHODIMP CEditSession::QueryInterface(REFIID riid, void** ppvObj)
{
    if (ppvObj == nullptr) return E_INVALIDARG;
    *ppvObj = nullptr;
    if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfEditSession)) {
        *ppvObj = static_cast<ITfEditSession*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) CEditSession::AddRef() { return (ULONG)InterlockedIncrement(&_cRef); }

STDMETHODIMP_(ULONG) CEditSession::Release()
{
    LONG c = InterlockedDecrement(&_cRef);
    if (c == 0) delete this;
    return (ULONG)c;
}

STDMETHODIMP CEditSession::DoEditSession(TfEditCookie ec)
{
    if (_pContext == nullptr || _text.empty()) return S_OK;
    __try {
        return _DoEditSessionBody(ec);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TipLog(true, "[guard] CEditSession::DoEditSession 捕获异常，已忽略");
        return S_OK;
    }
}

HRESULT CEditSession::_DoEditSessionBody(TfEditCookie ec)
{
    ITfInsertAtSelection* pias = nullptr;
    if (SUCCEEDED(_pContext->QueryInterface(IID_ITfInsertAtSelection, (void**)&pias)) && pias) {
        HRESULT hr = pias->InsertTextAtSelection(ec, TF_IAS_NOQUERY,
                                                 _text.c_str(), (ULONG)_text.size(), nullptr);
        if (FAILED(hr)) {
            ITfRange* pRange = nullptr;
            if (SUCCEEDED(pias->InsertTextAtSelection(ec, TF_IAS_QUERYONLY, nullptr, 0, &pRange)) &&
                pRange != nullptr) {
                pRange->SetText(ec, 0, _text.c_str(), (LONG)_text.size());
                pRange->Release();
            }
        }
        pias->Release();
    }
    return S_OK;
}

// ================= CTextExtSession =================
CTextExtSession::CTextExtSession(CTextService* pService, ITfContext* pContext, RECT* pOut, BOOL* pOk)
    : _cRef(1), _pService(pService), _pContext(pContext), _pOut(pOut), _pOk(pOk)
{
    if (_pContext) _pContext->AddRef();
    InterlockedIncrement(&g_cRefDll);
    if (_pOk) *_pOk = FALSE;
}

CTextExtSession::~CTextExtSession()
{
    if (_pContext) _pContext->Release();
    InterlockedDecrement(&g_cRefDll);
}

STDMETHODIMP CTextExtSession::QueryInterface(REFIID riid, void** ppvObj)
{
    if (ppvObj == nullptr) return E_INVALIDARG;
    *ppvObj = nullptr;
    if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_ITfEditSession)) {
        *ppvObj = static_cast<ITfEditSession*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) CTextExtSession::AddRef() { return (ULONG)InterlockedIncrement(&_cRef); }

STDMETHODIMP_(ULONG) CTextExtSession::Release()
{
    LONG c = InterlockedDecrement(&_cRef);
    if (c == 0) delete this;
    return (ULONG)c;
}

STDMETHODIMP CTextExtSession::DoEditSession(TfEditCookie ec)
{
    if (_pContext == nullptr || _pOut == nullptr || _pOk == nullptr) return S_OK;
    __try {
        return _DoEditSessionBody(ec);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        TipLog(true, "[guard] CTextExtSession::DoEditSession 捕获异常，已忽略");
        return S_OK;
    }
}

HRESULT CTextExtSession::_DoEditSessionBody(TfEditCookie ec)
{
    ITfContextView* pView = nullptr;
    if (SUCCEEDED(_pContext->GetActiveView(&pView)) && pView != nullptr) {
        ITfRange* pRange = nullptr;
        // 优先从活动的 TSF 组合串取屏幕范围（100% 精准对齐微软拼音）
        if (_pService != nullptr && _pService->_pComposition != nullptr) {
            _pService->_pComposition->GetRange(&pRange);
        }
        // 次选从选区取范围
        if (pRange == nullptr) {
            TF_SELECTION sel;
            ZeroMemory(&sel, sizeof(sel));
            ULONG fetched = 0;
            if (SUCCEEDED(_pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) &&
                fetched == 1 && sel.range != nullptr) {
                pRange = sel.range;
            }
        }
        if (pRange != nullptr) {
            RECT rc;
            BOOL clipped = FALSE;
            if (SUCCEEDED(pView->GetTextExt(ec, pRange, &rc, &clipped))) {
                *_pOut = rc;
                *_pOk = TRUE;
            }
            pRange->Release();
        }
        pView->Release();
    }
    return S_OK;
}

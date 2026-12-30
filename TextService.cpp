// TextService.cpp - TIP 主体实现（全拼 -> 引擎 -> 候选窗 -> 上屏）
#include "TextService.h"
#include "ime-punctuation.h"
#include "typing-policy.h"
#include "editable-context.h"
#include "InputModeIndicator.h"
#include "learning-privacy.h"
#include "CscLog.h"
#include "diagnostic-privacy.h"
#include "PunctMap.h"
#include "VMode.h"
#include "LicenseCheck.h"
#include "ClipboardHistory.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <future>
#include <memory>
#include <chrono>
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

extern const WCHAR TIP_DESCRIPTION[] = L"Mnemosyne input method";
extern const WCHAR TIP_PROFILE_DESC[] = L"Mnemosyne \u8f93\u5165\u6cd5";

// 每页候选数见 py::kCandPerPage（候选窗与 TIP 共用同一常量，避免两处漂移）
// 对齐微软拼音：总候选容量扩充至 15 页（最多 105+ 项），源源不断支持翻多页挑字
static const int kMaxPages = 15;   // 最多 15 页（数字键 1-7/1-9 自由翻页）

// Metadata diagnostics only. Legacy TIP_DEBUG/keylog cannot enable raw logging.
static bool TipDebugOn()
{
    return imeprivacy::DiagnosticsEnabled();
}

static std::string Utf8Of(const std::wstring& w)
{
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

static const void* CanonicalContextKey(ITfContext* ctx)
{
    if (!ctx) return nullptr;
    IUnknown* u = nullptr;
    ctx->QueryInterface(IID_IUnknown, (void**)&u);
    const void* key = u;
    if (u) u->Release();
    return key;
}

// 校验 TSF/Win32 返回的插入符屏幕矩形是否可信：
// 拒绝全零 {0,0,0,0}、最小化假坐标（如 -32000）、反向矩形、异常高度或不在任何显示器范围内的脏值。
static bool IsPlausibleScreenCaretRect(const RECT& rc)
{
    if (rc.left == 0 && rc.top == 0 && rc.right == 0 && rc.bottom == 0) return false;
    if (rc.right < rc.left || rc.bottom < rc.top) return false;
    if (rc.left < -16000 || rc.top < -16000 || rc.right > 32000 || rc.bottom > 32000) return false;
    if (rc.bottom - rc.top > 1000 || rc.right - rc.left > 8000) return false;
    RECT probe = {
        rc.left,
        rc.top,
        rc.right > rc.left ? rc.right : rc.left + 1,
        rc.bottom > rc.top ? rc.bottom : rc.top + 1
    };
    return MonitorFromRect(&probe, MONITOR_DEFAULTTONULL) != nullptr;
}

static RECT NormalizeCaretRect(RECT rc)
{
    if (rc.bottom <= rc.top) rc.bottom = rc.top + 18;
    return rc;
}

static bool SameContext(ITfContext* left, ITfContext* right)
{
    if (!left || !right) return false;
    IUnknown* a = nullptr;
    IUnknown* b = nullptr;
    left->QueryInterface(IID_IUnknown, (void**)&a);
    right->QueryInterface(IID_IUnknown, (void**)&b);
    const bool same = a && b && a == b;
    if (a) a->Release();
    if (b) b->Release();
    return same;
}

// Never format arbitrary arguments, including force=true learning messages.
// Explicit diagnostics contain only a fixed event tag, timestamp and process ID.
static void TipLog(bool force, const char* fmt, ...)
{
    imeprivacy::WriteDiagnosticMetadata(g_hInst, force, fmt);
}

static double QpcMs(LARGE_INTEGER t0, LARGE_INTEGER t1)
{
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)f.QuadPart;
}

// Explicitly enabled, time-limited metadata only. No composing string, keys,
// candidate contents or surrounding document text enter this measurement.
class DiagnosticSpan {
public:
    explicit DiagnosticSpan(imeprivacy::DiagnosticEvent event)
        : _event(event), _enabled(imeprivacy::DiagnosticsEnabled()) {
        if (_enabled) QueryPerformanceCounter(&_start);
    }
    ~DiagnosticSpan() {
        if (!_enabled) return;
        LARGE_INTEGER end{}, frequency{}; QueryPerformanceCounter(&end); QueryPerformanceFrequency(&frequency);
        const auto us = frequency.QuadPart ? static_cast<unsigned long long>((end.QuadPart-_start.QuadPart)*1000000/frequency.QuadPart) : 0;
        imeprivacy::WriteDiagnosticEvent(g_hInst, _event, us, result);
    }
    HRESULT result = E_ABORT;
private:
    imeprivacy::DiagnosticEvent _event;
    bool _enabled;
    LARGE_INTEGER _start{};
};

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
           _KeyDownQueue(VK_MENU) || _KeyDownQueue(VK_LMENU) || _KeyDownQueue(VK_RMENU) ||
           _KeyDownQueue(VK_LWIN) || _KeyDownQueue(VK_RWIN);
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
    int style = 35; // 默认：35=赫利孔极光液 (Helios Ether / ds-ether)
    int anim = 1;  // 0=off, 1=on (默认开)
    int animPreset = 0; // 0=灵动水润(默认), 1=机械触感, 2=未来赛博, 3=禅意气泡
    int fontSize = 14; // Compact logical pixels; Windows monitor DPI is applied once.
    int layoutDir = 0; // 0=横排, 1=竖排
    bool smartPunct = true; // 智能成对标点与光标置中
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

static bool PathStartsWithDirNoCase(const std::wstring& path, const std::wstring& prefix)
{
    if (prefix.empty() || path.size() < prefix.size()) return false;
    if (_wcsnicmp(path.c_str(), prefix.c_str(), prefix.size()) != 0) return false;
    if (path.size() == prefix.size()) return true;
    const wchar_t next = path[prefix.size()];
    return next == L'\\' || next == L'/' || prefix.back() == L'\\' || prefix.back() == L'/';
}

static std::wstring NormalizeDirTrail(std::wstring dir)
{
    for (wchar_t& c : dir) if (c == L'/') c = L'\\';
    while (dir.size() > 3 && dir.back() == L'\\') dir.pop_back();
    if (!dir.empty() && dir.back() != L'\\') dir.push_back(L'\\');
    return dir;
}

static bool MatchesRegisteredInstallDir(const std::wstring& dllDir)
{
    const std::wstring target = NormalizeDirTrail(dllDir);
    const wchar_t* kRegPaths[] = {
        L"SOFTWARE\\Classes\\CLSID\\{3C914C65-C118-4EF8-B2D6-1A1C62312406}\\InprocServer32",
        L"SOFTWARE\\WOW6432Node\\Classes\\CLSID\\{3C914C65-C118-4EF8-B2D6-1A1C62312406}\\InprocServer32"
    };
    for (const wchar_t* subKey : kRegPaths) {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            wchar_t val[MAX_PATH] = { 0 };
            DWORD bytes = sizeof(val) - sizeof(wchar_t);
            DWORD type = 0;
            LONG lr = RegQueryValueExW(hKey, nullptr, nullptr, &type, reinterpret_cast<LPBYTE>(val), &bytes);
            RegCloseKey(hKey);
            if (lr == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && val[0]) {
                std::wstring regDir(val);
                size_t slash = regDir.find_last_of(L"\\/");
                if (slash != std::wstring::npos) {
                    regDir = NormalizeDirTrail(regDir.substr(0, slash + 1));
                    if (_wcsicmp(target.c_str(), regDir.c_str()) == 0) return true;
                }
            }
        }
    }
    return false;
}

// 正式安装目录（不论在 Program Files 还是用户自选路径如 D:\Software\Nemesis）一律将个人数据落盘至 %LOCALAPPDATA%\MMfreeIME\；
// 开发或隔离测试夹具目录（无安装标记、不在 Program Files 且非已注册目录）仍原地读写以防触碰真实学习表。
static std::wstring ResolveWritableDataDir(const std::wstring& dllDir)
{
    if (dllDir.empty()) return dllDir;
    bool isInstalledDir = false;
    const wchar_t* kReadOnlyRoots[] = { L"ProgramW6432", L"ProgramFiles", L"ProgramFiles(x86)" };
    for (const wchar_t* envName : kReadOnlyRoots) {
        wchar_t rootBuf[MAX_PATH] = { 0 };
        DWORD n = GetEnvironmentVariableW(envName, rootBuf, MAX_PATH);
        if (n > 0 && n < MAX_PATH && PathStartsWithDirNoCase(dllDir, std::wstring(rootBuf, n))) {
            isInstalledDir = true;
            break;
        }
    }
    if (!isInstalledDir) {
        const std::wstring marker = NormalizeDirTrail(dllDir) + L".nemesis-installed";
        if (GetFileAttributesW(marker.c_str()) != INVALID_FILE_ATTRIBUTES) {
            isInstalledDir = true;
        }
    }
    if (!isInstalledDir && MatchesRegisteredInstallDir(dllDir)) {
        isInstalledDir = true;
    }
    if (!isInstalledDir) return dllDir;
    wchar_t localApp[MAX_PATH] = { 0 };
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
        std::wstring dir = std::wstring(localApp) + L"\\MMfreeIME";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"\\";
    }
    return dllDir;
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
            "# style: 35 默认赫利孔极光液 (Helios Ether)\r\n"
            "# anim:  0 = off, 1 = on (sliding capsule, fade, width morph, page slide)\r\n"
            "# font_size: 14-36 logical px, 14 compact default\r\n"
            "# layout_dir: 0 = 横排(默认), 1 = 竖排\r\n"
            "# smart_punct: 0 = 关, 1 = 智能成对标点与光标置中(默认开)\r\n"
            "assoc=0\r\n"
            "keylog=0\r\n"
            "cand_per_page=7\r\n"
            "theme=0\r\n"
            "style=35\r\n"
            "anim=1\r\n"
            "font_size=14\r\n"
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
            if (v >= 0 && v <= 35) cfg.style = v;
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
            if (v >= 14 && v <= 36) cfg.fontSize = v;
        }
        else if (key == "layout_dir") {
            int v = std::atoi(val.c_str());
            if (v >= 0 && v <= 1) cfg.layoutDir = v;
        }
        else if (key == "smart_punct") {
            cfg.smartPunct = flagOn;
        }
    }
    return cfg;
}

// ================= CTextService =================
CTextService::CTextService()
    : _cRef(1), _pTIM(nullptr), _tid(0), _lexFailed(false), _page(0), _sel(0)
{
    InterlockedIncrement(&g_cRefDll);
    // Retain this installation's volatile gate while the TIP is alive, even if
    // the settings window which started a diagnostic session has been closed.
    (void)imeprivacy::GetDiagnosticsStatus();
    _candWin.onPick = [this](int i) { _OnCandidatePicked(i); };   // 鼠标点选候选（对齐微软拼音）
    _candWin.onIdleFlush = [this]() { _FlushLearning(); };
    _candWin.onMemoryReload = [this]() { _QueueMemoryReload(); };
    _candWin.onUndoLearning = [this](unsigned long token) { _RequestLearningUndo(token); };
    _candWin.onPage = [this](int delta) {
        if(_compose.empty() || (delta!=-1 && delta!=1))return;
        ITfDocumentMgr* doc=nullptr;ITfContext* context=nullptr;
        if(_pTIM && SUCCEEDED(_pTIM->GetFocus(&doc)) && doc){doc->GetTop(&context);doc->Release();}
        if(!context)return;
        if (!_shownContext || !_IsFocusedContext(_shownContext) || !SameContext(context, _shownContext)) { context->Release(); return; }
        _FlipPage(delta);_ShowCandidatesWindow(context);context->Release();
    };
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
    _RemoveInputModeIndicator();
    _candWin.onIdleFlush = nullptr;
    _candWin.onMemoryReload = nullptr;
    _candWin.onUndoLearning = nullptr;
    _JoinLearningIo(); // Finite shutdown drain; no worker can outlive DLL code.
    if (_pSavedDocMgr) { _pSavedDocMgr->Release(); _pSavedDocMgr = nullptr; }
    if (_shownContext) _shownContext->Release();
    if (_shownAnchor) _shownAnchor->Release();
    _ReleaseCompositionReference();
    _ClearCommitReceipt();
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
    if (_pTIM) return E_UNEXPECTED;
    _learningStorageReady = false;
    _pTIM = ptim;
    _pTIM->AddRef();
    _tid = tid;

    // 载入用户词学习表 + 词库数据文件（文件持久化；失败不影响宿主，绝不抛出）
    wchar_t path[MAX_PATH] = { 0 };
    if (GetModuleFileNameW(g_hInst, path, MAX_PATH)) {
        std::wstring p(path);
        size_t pos = p.find_last_of(L"\\/");
        if (pos != std::wstring::npos) p = p.substr(0, pos + 1);
        _dllDir = p;
        _dataDir = ResolveWritableDataDir(p);
        std::wstring lp = _dataDir + L"tip_windows_readings.tsv";
        std::wstring uwp = _dataDir + L"tip_windows_words.tsv";
        bool learningLoaded = _RefreshLearningBlocklist();
        WIN32_FILE_ATTRIBUTE_DATA cfgFad;
        std::wstring cfgPath = GetTipConfigPath(_dllDir);
        if (GetFileAttributesExW(cfgPath.c_str(), GetFileExInfoStandard, &cfgFad)) {
            _lastCfgTime = cfgFad.ftLastWriteTime;
        }
        TipCfg cfg = IniLoad(_dllDir);
        _assocEnabled = false; // Removed input-habits/association UI must not be re-enabled by old config.
        _keyLog = cfg.keylog;                        // 按键全量日志（默认关）
        py::SetCandPerPage(cfg.candPerPage);         // 每页候选数（5/7/9）
        py::SetThemeMode((py::ThemeMode)cfg.theme);  // 候选窗主题（0=跟随系统, 1=浅色, 2=深色）
        py::SetUIStyle((py::UIStyle)cfg.style);      // 候选窗风格（默认 Fluent，支持 Linear/macOS/Neo-Brutalism 等）
        py::SetAnimEnabled(cfg.anim != 0);           // 动效开关（默认全开）
        py::SetAnimPreset((py::AnimPreset)cfg.animPreset); // 动效预设方案（水波纹/机械/赛博/禅意）
        py::SetFontSize(cfg.fontSize);               // 候选词字号（22/25/29）
        py::SetCandLayoutDir((py::CandLayoutDir)cfg.layoutDir); // 排版方向（横排/竖排）
        _smartPunct = cfg.smartPunct;                // 成对标点与光标置中

        // 预先确保展厅 WebUI 候选窗单实例热备就绪（先检窗口与桌面互斥锁，避免并发双开）
        HWND hWeb = FindWindowW(L"MMfreeWebUICandClass", nullptr);
        if (!hWeb) {
            wchar_t deskName[64] = { 0 };
            HDESK hCurDesk = GetThreadDesktop(GetCurrentThreadId());
            if (hCurDesk) GetUserObjectInformationW(hCurDesk, UOI_NAME, deskName, sizeof(deskName), nullptr);
            std::wstring mutexName = L"MMfreeWebUI_Mutex_" + std::wstring(deskName);
            HANDLE existingMutex = OpenMutexW(SYNCHRONIZE, FALSE, mutexName.c_str());
            if (existingMutex) {
                CloseHandle(existingMutex);
            } else {
                // 优先从 DLL 同目录启动宿主（如 C:\Program Files\NemesisIME\MMfreeWebUI.exe），其次回退 %LOCALAPPDATA%\MMfreeIME
                std::wstring webExe = _dllDir + L"MMfreeWebUI.exe";
                if (GetFileAttributesW(webExe.c_str()) == INVALID_FILE_ATTRIBUTES) {
                    wchar_t localApp[MAX_PATH] = { 0 };
                    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
                        webExe = std::wstring(localApp) + L"\\MMfreeIME\\MMfreeWebUI.exe";
                    }
                }
                if (GetFileAttributesW(webExe.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    ShellExecuteW(nullptr, L"open", webExe.c_str(), nullptr, nullptr, SW_SHOWNOACTIVATE);
                }
            }
        }

        _learnPath = Utf8Of(lp);
        _userWordsPath = Utf8Of(uwp);
        try {
            if (!_engine.Load(_learnPath)) learningLoaded = false;
        } catch (...) {
            learningLoaded = false;
            TipLog(true, "[warn] 学习表加载异常（已忽略）");
        }
        try {
            if (!_lexicon.LoadUserWords(_userWordsPath)) learningLoaded = false;
        } catch (...) {
            learningLoaded = false;
            TipLog(true, "[warn] 用户词库加载异常（已忽略）");
        }
        std::wstring ubp = _dataDir + L"tip_windows_context.tsv";
        _userBigramsPath = Utf8Of(ubp);
        try {
            if (!_lexicon.LoadUserBigrams(_userBigramsPath)) learningLoaded = false;
        } catch (...) {
            learningLoaded = false;
            TipLog(true, "[warn] 用户二元库加载异常（已忽略）");
        }
        if (!learningLoaded) {
            _QueueMemoryReload();
            _candWin.ScheduleIdleFlush();
        }
        _learningStorageReady = learningLoaded;

        // The old mmap lexicon and handcrafted decoder are no longer loaded.
        // Windows creates its converter lazily on an owned MTA at first query.
        _lexFailed = false;
        imeprivacy::WriteDiagnosticEvent(g_hInst, imeprivacy::DiagnosticEvent::Initialization);
        // 授权 L2：TIP 侧读 license.dat → CNG 验签 + 机器码（四源取三）+ 试用计时；
        // 结果落 license_state.txt（助手侧据此降级；**永不阻断打字**，只写状态与日志）。
        {
            lic::Result lr;
            lic::FeaturesAllowed(_dataDir, &lr);     // 内含 5 分钟缓存 + 写 license_state.txt（落在可写数据目录）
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

    _InitInputModeIndicator();
    return S_OK;
}

STDMETHODIMP CTextService::Deactivate()
{
    _RemoveInputModeIndicator();
    _windows.ClearCache();
    ++_stateEpoch;
    _pendingCommitId = 0;
    _shortcutKeys.Reset();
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
    _ReleaseCompositionReference();
    if (_shownContext) { _shownContext->Release(); _shownContext = nullptr; }
    _hasLastCaret = false;
    _lastCaretContextKey = nullptr;
    _ClearCommitReceipt();
    _FlushLearning();
    _lastCommittedPy.clear();
    _tid = 0;
    return S_OK;
}

STDMETHODIMP CTextService::OnSetFocus(BOOL fForeground)
{
    // 失焦与重新获焦均强制复位修饰键缓存，杜绝跨窗口/全局热键/截图吞掉 KEYUP 后永久放行打不出中文
    _shortcutKeys.Reset();
    __try {
        if (_inputModeIndicator) _inputModeIndicator->SetForeground(fForeground != FALSE);
        if (fForeground) {
            _QueueMemoryReload();
            _candWin.ScheduleIdleFlush();
            // 获得焦点时强行复位所有修饰键与 Shift 记账，防止跨程序切换遗留的脏状态导致打不出字
            _shiftHold = false;
            _shiftDirty = false;
            _shiftComboPending = false;
            _shiftDownTick = 0;
        } else {
            _windows.ClearCache();
            _ResetComposition();
            _ReleaseCompositionReference();
            _ClearCommitReceipt();
            _lastCommittedPy.clear();
            _clip.clear();
            _clipSel = 0;
            _clipEmpty = false;
            _hasLastCaret = false;
            _lastCaretContextKey = nullptr;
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
    // An explicit successful commit detaches before EndComposition, which may callback here.
    // Only an externally terminated live composition may reset the pending/step state.
    if (!_pComposition || _pComposition != pComposition) return S_OK;
    // 只释放属于自己的引用；调用方（编辑会话）可能已先脱钩，此时 _pComposition 为空，直接跳过
    if (_pComposition != nullptr && _pComposition == pComposition) {
        ITfComposition* pOld = _pComposition;
        _pComposition = nullptr;
        pOld->Release();
        if (_compositionContext) { _compositionContext->Release(); _compositionContext = nullptr; }
    }
    _ResetComposition();
    _lastCommittedPy.clear();
    _HideCandidatesWindow();
    return S_OK;
}

// ---------------- 组合与候选 ----------------
void CTextService::_RetryLexiconLoad()
{
    // Retry the documented Windows provider. Never fall back to the retired engine.
    static ULONGLONG s_lastLexRetry = 0;
    ULONGLONG now = GetTickCount64();
    if (now - s_lastLexRetry <= 1500 || _dllDir.empty()) return;
    s_lastLexRetry = now;
    try {
        if (SUCCEEDED(_windows.Query("ni", 1).status)) {
            _lexFailed = false;
        }
    } catch (...) {}
}

void CTextService::_ResetComposition()
{
    ++_stateEpoch;
    _pendingCommitId = 0;
    _stepLearningAllowed = true;
    _stepExplicitSelection = false;
    _stepSegments = 0;
    _compose.clear();
    _composeCursor = std::string::npos;
    _publishedCompose.clear();
    _publishedComposeDisplay.clear();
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
    CSA_MOVE,    // Caret movement needs no SetText/preedit replacement.
    CSA_READ_CARET, // Adopt an application's collapsed selection inside our published preedit.
    CSA_COMMIT,  // 用汉字替换组合串并结束上屏
    CSA_CANCEL   // 清空并取消组合串
};

class CCompositionSession : public ITfEditSession
{
public:
    CCompositionSession(CTextService* pService, ITfContext* pContext, CompSessionAction action, const std::wstring& text, int cursorOffset = 0)
        : _cRef(1), _pService(pService), _pContext(pContext), _action(action), _text(text),
          _raw(pService ? pService->_compose : std::string()), _cursorOffset(cursorOffset),
          _epoch(pService ? pService->_stateEpoch : 0)
    {
        if (_pService) _pService->AddRef();
        if (_pContext) _pContext->AddRef();
        InterlockedIncrement(&g_cRefDll);
    }
    ~CCompositionSession()
    {
        if (_writtenRange) _writtenRange->Release();
        if (_pContext) _pContext->Release();
        if (_pService) _pService->Release();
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
            return E_FAIL;
        }
    }

    HRESULT _DoEditSessionImpl(TfEditCookie ec)
    {
        if (_pService == nullptr || _pContext == nullptr) return E_INVALIDARG;
        // Inline updates, literal commits (Enter/CapsLock) and cancellation
        // share the candidate transaction's focus/editability boundary. A TSF
        // lock can reenter after the key callback has returned or lost focus.
        if (_pService->_stateEpoch != _epoch || !_pService->_IsFocusedContext(_pContext) ||
            !IMECanEdit(_pContext, _pService->_pTIM)) return E_ABORT;
        if (_pService->_pComposition && _pService->_compositionContext &&
            !SameContext(_pService->_compositionContext, _pContext)) return E_ABORT;

        if (_action == CSA_READ_CARET) {
            if (!_pService->_pComposition || _text.empty() || _text.size() > 4096 ||
                _raw != _pService->_compose || _raw != _pService->_publishedCompose ||
                _text != _pService->_publishedComposeDisplay) return S_FALSE;
            imepunct::Range span, cursor, selected;
            if (FAILED(_pService->_pComposition->GetRange(span.Out())) || !span.value) return S_FALSE;
            TF_SELECTION selection = {};
            ULONG fetched = 0;
            const HRESULT selectionHr = _pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &fetched);
            selected.value = selection.range;
            LONG relation = -1;
            if (FAILED(selectionHr) || fetched != 1 || !selected.value || selection.style.fInterimChar ||
                FAILED(selected->CompareStart(ec, selected.value, TF_ANCHOR_END, &relation)) || relation != 0) return S_FALSE;
            // Ordinary appending needs no per-character range walk. This does
            // not adopt a new position or infer that document text is unchanged.
            if (_pService->_ComposeCaret() == _raw.size() &&
                SUCCEEDED(selected->CompareStart(ec, span.value, TF_ANCHOR_END, &relation)) && relation == 0) return S_OK;
            if (FAILED(span->Clone(cursor.Out())) || !cursor.value ||
                FAILED(cursor->Collapse(ec, TF_ANCHOR_START))) return S_FALSE;
            // Walk only range geometry. No document text or surrounding content
            // is read, even in private scopes. Verify the entire published span
            // before adopting a position, so short/mutated ranges fail closed.
            size_t displayCaret = std::wstring::npos;
            for (size_t offset = 0; offset <= _text.size(); ++offset) {
                if (FAILED(cursor->CompareStart(ec, selected.value, TF_ANCHOR_START, &relation))) return S_FALSE;
                if (relation == 0) displayCaret = offset;
                if (offset == _text.size()) break;
                LONG shifted = 0;
                if (FAILED(cursor->ShiftStart(ec, 1, &shifted, nullptr)) || shifted != 1) return S_FALSE;
            }
            if (displayCaret == std::wstring::npos ||
                FAILED(cursor->CompareStart(ec, span.value, TF_ANCHOR_END, &relation)) || relation != 0) return S_FALSE;
            size_t rawCaret = displayCaret;
            if (_raw.find('\'') == std::string::npos) {
                rawCaret = 0;
                for (size_t offset = 0; offset < displayCaret; ++offset)
                    if (_text[offset] != L'\'') ++rawCaret;
            }
            if (rawCaret > _raw.size()) return S_FALSE;
            if (rawCaret != _pService->_ComposeCaret()) {
                _pService->_composeCursor = rawCaret;
                ++_pService->_stateEpoch;
            }
            return S_OK;
        }

        if (_action == CSA_UPDATE || _action == CSA_MOVE) {
            if (_action == CSA_MOVE && !_pService->_pComposition) return S_FALSE;
            if (_text.empty()) {
                // 【崩溃根因修复】先脱钩再 EndComposition：EndComposition 可能同步回调
                // OnCompositionTerminated（其内部也会 Release），原顺序会双重释放同一 COM 对象，
                // 堆损坏后随机崩在 combase.dll。先置空保证任何路径下恰好释放一次。
                ITfComposition* pComp = _pService->_pComposition;
                _pService->_pComposition = nullptr;
                if (_pService->_compositionContext) {
                    _pService->_compositionContext->Release();
                    _pService->_compositionContext = nullptr;
                }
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
                        if (_pService->_pComposition) {
                            _pService->_compositionContext = _pContext;
                            _pContext->AddRef();
                        }
                        pRange->Release();
                    }
                    pContextComp->Release();
                }
            }

            if (_pService->_pComposition != nullptr) {
                ITfRange* pRange = nullptr;
                if (SUCCEEDED(_pService->_pComposition->GetRange(&pRange)) && pRange) {
                    if (_cursorOffset > 0 || static_cast<size_t>(-static_cast<long long>(_cursorOffset)) > _text.size()) {
                        pRange->Release(); return E_INVALIDARG;
                    }
                    if (_action != CSA_MOVE) {
                        const HRESULT updateHr = pRange->SetText(ec, 0, _text.c_str(), (LONG)_text.size());
                        if (FAILED(updateHr)) { pRange->Release(); return updateHr; }
                        _pService->_publishedCompose = _raw;
                        _pService->_publishedComposeDisplay = _text;
                    }

                    ITfRange* pSelection = nullptr;
                    if (SUCCEEDED(pRange->Clone(&pSelection)) && pSelection) {
                        HRESULT caretHr = pSelection->Collapse(ec, TF_ANCHOR_END);
                        if (SUCCEEDED(caretHr) && _cursorOffset) {
                            LONG shifted = 0;
                            caretHr = pSelection->ShiftStart(ec, _cursorOffset, &shifted, nullptr);
                            if (SUCCEEDED(caretHr) && shifted != _cursorOffset) caretHr = E_FAIL;
                            if (SUCCEEDED(caretHr)) caretHr = pSelection->Collapse(ec, TF_ANCHOR_START);
                        }
                        // Range geometry suffices; moving never reads document text,
                        // including password/private input. Reject short/mutated ranges.
                        LONG beforeStart = -1;
                        if (SUCCEEDED(caretHr)) caretHr = pSelection->CompareStart(ec, pRange, TF_ANCHOR_START, &beforeStart);
                        if (SUCCEEDED(caretHr) && beforeStart < 0) caretHr = E_FAIL;
                        TF_SELECTION sel;
                        sel.range = pSelection;
                        sel.style.ase = TF_AE_NONE;
                        sel.style.fInterimChar = FALSE;
                        if (SUCCEEDED(caretHr)) _pContext->SetSelection(ec, 1, &sel);
                        pSelection->Release();
                    }
                    pRange->Release();
                }
            }
        }
        else if (_action == CSA_COMMIT) {
            ITfRange* range = nullptr;
            HRESULT hr = E_FAIL;
            ITfComposition* composition = _pService->_pComposition;
            if (composition) {
                hr = composition->GetRange(&range);
            } else {
                TF_SELECTION selection = {};
                ULONG fetched = 0;
                hr = _pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &fetched);
                if (SUCCEEDED(hr) && fetched && selection.range) range = selection.range;
                else {
                    ITfInsertAtSelection* insert = nullptr;
                    if (selection.range) selection.range->Release();
                    if (SUCCEEDED(_pContext->QueryInterface(IID_ITfInsertAtSelection, (void**)&insert)) && insert) {
                        hr = insert->InsertTextAtSelection(ec, TF_IAS_QUERYONLY, nullptr, 0, &range);
                        insert->Release();
                    }
                }
            }
            if (FAILED(hr) || !range) return FAILED(hr) ? hr : E_FAIL;
            hr = range->SetText(ec, 0, _text.c_str(), (LONG)_text.size());
            if (FAILED(hr)) { range->Release(); return hr; }
            // SetText is the commit point. A later caret/end failure MUST NOT cause reinsertion.
            _textWritten = true;
            range->Clone(&_writtenRange);
            ITfRange* caret = nullptr;
            if (SUCCEEDED(range->Clone(&caret)) && caret) {
                HRESULT caretHr = caret->Collapse(ec, TF_ANCHOR_END);
                if (SUCCEEDED(caretHr) && _cursorOffset != 0) {
                    LONG shifted = 0;
                    caretHr = caret->ShiftStart(ec, _cursorOffset, &shifted, nullptr);
                    if (SUCCEEDED(caretHr)) caretHr = caret->Collapse(ec, TF_ANCHOR_START);
                }
                if (SUCCEEDED(caretHr)) {
                    TF_SELECTION selection = {caret, {TF_AE_NONE, FALSE}};
                    _pContext->SetSelection(ec, 1, &selection);
                }
                caret->Release();
            }
            range->Release();
            if (composition && _pService->_pComposition == composition) {
                _pService->_pComposition = nullptr;
                if (_pService->_compositionContext) {
                    _pService->_compositionContext->Release();
                    _pService->_compositionContext = nullptr;
                }
                composition->EndComposition(ec);
                composition->Release();
            }
            return S_OK;
        }
        else if (_action == CSA_CANCEL) {
            // 先脱钩再结束：防止 EndComposition 同步回调 OnCompositionTerminated 造成双重释放
            ITfComposition* pCancel = _pService->_pComposition;
            _pService->_pComposition = nullptr;
            if (_pService->_compositionContext) {
                _pService->_compositionContext->Release();
                _pService->_compositionContext = nullptr;
            }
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

    bool TextWritten() const { return _textWritten; }
    ITfRange* WrittenRange() const { return _writtenRange; }

private:
    LONG _cRef;
    CTextService* _pService;
    ITfContext* _pContext;
    CompSessionAction _action;
    std::wstring _text;
    std::string _raw;
    int _cursorOffset;
    ULONGLONG _epoch;
    bool _textWritten = false;
    ITfRange* _writtenRange = nullptr;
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

// The displayed syllable separators are generated; raw offsets must skip them.
// Explicit apostrophes are raw characters because FormatCompositionDisplay
// preserves that entire input verbatim. No corrected/expanded reading is used.
static size_t CompositionDisplayCaret(const std::string& compose, const std::wstring& display, size_t rawCaret)
{
    rawCaret = (std::min)(rawCaret, compose.size());
    if (compose.find('\'') != std::string::npos) return rawCaret;
    size_t raw = 0;
    for (size_t shown = 0; shown < display.size(); ++shown) {
        if (display[shown] == L'\'') continue;
        if (raw == rawCaret) return shown;
        ++raw;
    }
    return display.size();
}

void CTextService::_UpdateComposition(ITfContext* pic, bool caretOnly)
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
    const int offset = static_cast<int>(CompositionDisplayCaret(_compose, w, _ComposeCaret())) - static_cast<int>(w.size());
    CCompositionSession* pSession = new (std::nothrow) CCompositionSession(this, pic, caretOnly ? CSA_MOVE : CSA_UPDATE, w, offset);
    if (pSession) {
        HRESULT hr = E_FAIL;
        pic->RequestEditSession(_tid, pSession, TF_ES_SYNC | TF_ES_READWRITE, &hr);
        pSession->Release();
    }
}

void CTextService::_SyncCompositionCaret(ITfContext* pic)
{
    if (!pic || !_pComposition || _compose.empty() || _publishedCompose != _compose ||
        _publishedComposeDisplay.empty()) return;
    CCompositionSession* session = new (std::nothrow) CCompositionSession(
        this, pic, CSA_READ_CARET, _publishedComposeDisplay);
    if (session) {
        HRESULT result = E_FAIL;
        pic->RequestEditSession(_tid, session, TF_ES_SYNC | TF_ES_READ, &result);
        session->Release();
    }
}

bool CTextService::_EndComposition(ITfContext* pic, const std::wstring& text, int cursorOffset)
{
    if (pic == nullptr) return false;
    CCompositionSession* pSession = new (std::nothrow) CCompositionSession(this, pic, CSA_COMMIT, text, cursorOffset);
    if (pSession) {
        HRESULT hr = E_FAIL;
        HRESULT request = pic->RequestEditSession(_tid, pSession, TF_ES_SYNC | TF_ES_READWRITE, &hr);
        const bool written = SUCCEEDED(request) && pSession->TextWritten();
        pSession->Release();
        return written;
    }
    return false;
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
    DiagnosticSpan measurement(imeprivacy::DiagnosticEvent::Candidate);
    ++_stateEpoch;
    _pendingCommitId = 0;
    _candsAll.clear();
    _candPy.clear();
    _candRemain.clear();
    _page = 0;
    _sel = 0;
    if (_compose.empty()) return;
    if (py::IsVMode(_compose)) {
        auto vCands = py::GetVModeCandidates(_compose);
        for (auto& vc : vCands) {
            if (!vc.empty()) {
                _candsAll.push_back(std::move(vc));
                _candPy.emplace_back();
                _candRemain.emplace_back();
            }
        }
        if (_candsAll.empty()) {
            _candsAll.emplace_back(_compose.begin(), _compose.end());
            _candPy.emplace_back();
            _candRemain.emplace_back();
        }
        measurement.result = S_OK;
        return;
    }
    try {
        auto result = _windows.Query(_compose, py::kCandPerPage * kMaxPages);
        measurement.result = result.status;
        _lexicon.AddExplicitPhrases(_compose, result.candidates, py::kCandPerPage * kMaxPages, _lastCommittedPy);
        for (auto& row : result.candidates) {
            _candsAll.push_back(std::move(row.text));
            _candPy.push_back(std::move(row.pinyin));
            _candRemain.push_back(std::move(row.remaining));
        }
        // Failure/no Chinese match retains every raw byte. No retired dictionary
        // or model participates; Enter/literal selection can always recover input.
        if (_candsAll.empty()) {
            _candsAll.emplace_back(_compose.begin(), _compose.end());
            _candPy.emplace_back(); _candRemain.emplace_back();
        }
    } catch (...) {
        _candsAll.clear();
        _candPy.clear();
        _candRemain.clear();
        TipLog(true, "[WARN] 单次候选生成异常，已安全容错降级");
        measurement.result = E_FAIL;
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
    _candsAll.push_back(L"\u3010Windows\u62fc\u97f3\u8f6c\u6362\u4e0d\u53ef\u7528\u3011");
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
    ++_stateEpoch;
    _pendingCommitId = 0;
    int pc = _PageCount();
    if (pc <= 1) return;
    int p = _page + delta;
    if (p < 0) p = 0;               // 边界夹取，不循环（实测微软拼音：首页再按上翻仍停首页）
    if (p >= pc) p = pc - 1;
    _page = p;
    _sel = 0;
}

void CTextService::_CaretRectFallback(ITfContext* pic, RECT* prc)
{
    // 兜底 1：Win32 经典插入符（拒绝 Chromium/Electron/微信等自绘窗口返回的占位全零 rcCaret={0,0,0,0}，否则会跳到窗口左上角）
    GUITHREADINFO gti;
    ZeroMemory(&gti, sizeof(gti));
    gti.cbSize = sizeof(gti);
    if (GetGUIThreadInfo(0, &gti) && gti.hwndCaret != nullptr) {
        const bool nonZeroLocal = !(gti.rcCaret.left == 0 && gti.rcCaret.top == 0 &&
                                    gti.rcCaret.right == 0 && gti.rcCaret.bottom == 0);
        if (nonZeroLocal) {
            POINT top = { gti.rcCaret.left, gti.rcCaret.top };
            POINT bottom = { gti.rcCaret.right, gti.rcCaret.bottom };
            if (ClientToScreen(gti.hwndCaret, &top) && ClientToScreen(gti.hwndCaret, &bottom)) {
                RECT screenRc = { top.x, top.y, bottom.x >= top.x ? bottom.x : top.x, bottom.y > top.y ? bottom.y : top.y + 18 };
                if (IsPlausibleScreenCaretRect(screenRc)) {
                    *prc = screenRc;
                    return;
                }
            }
        }
    }
    // 兜底 2：当前 TSF 视图的编辑区域外接矩形（避免首次排版失败直接飞到屏幕 (100,100)）
    if (pic != nullptr) {
        ITfContextView* pView = nullptr;
        if (SUCCEEDED(pic->GetActiveView(&pView)) && pView != nullptr) {
            RECT viewRc = { 0, 0, 0, 0 };
            if (SUCCEEDED(pView->GetScreenExt(&viewRc)) &&
                viewRc.right > viewRc.left && viewRc.bottom > viewRc.top) {
                RECT anchor = { viewRc.left + 8, viewRc.top + 8, viewRc.left + 8, (std::min)(viewRc.bottom, viewRc.top + 26) };
                if (IsPlausibleScreenCaretRect(anchor)) {
                    *prc = NormalizeCaretRect(anchor);
                    pView->Release();
                    return;
                }
            }
            pView->Release();
        }
    }
    prc->left = 100; prc->top = 100; prc->right = 100; prc->bottom = 116;
}

void CTextService::_ResolveCaretRect(ITfContext* pic, const TfEditCookie* existingCookie, RECT* prc)
{
    RECT caret = { 100, 100, 100, 116 };
    BOOL haveCaret = FALSE;
    if (existingCookie) {
        auto* measurement = new(std::nothrow) CTextExtSession(this, pic, &caret, &haveCaret);
        if (measurement) {
            measurement->DoEditSession(*existingCookie);
            measurement->Release();
        }
    } else {
        haveCaret = _QueryCaretRect(pic, &caret);
    }
    const void* ctxKey = CanonicalContextKey(pic);
    if (haveCaret && IsPlausibleScreenCaretRect(caret)) {
        caret = NormalizeCaretRect(caret);
        _lastCaretRect = caret;
        _lastCaretContextKey = ctxKey;
        _hasLastCaret = true;
        *prc = caret;
        return;
    }
    // 同焦点上下文内瞬时 GetTextExt 失败（TS_E_NOLAYOUT / {0,0,0,0}）时，复用最近一次有效插入符，绝不乱跳
    if (_hasLastCaret && ctxKey != nullptr && ctxKey == _lastCaretContextKey &&
        IsPlausibleScreenCaretRect(_lastCaretRect)) {
        *prc = _lastCaretRect;
        return;
    }
    _CaretRectFallback(pic, &caret);
    *prc = caret;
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

void CTextService::_ShowCandidatesWindow(ITfContext* pic, const TfEditCookie* existingCookie)
{
    _RememberShownContext(pic);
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
    spec.undoAvailable = _CanUndoLearning();
    spec.undoToken = spec.undoAvailable ? _lastUndoToken : 0;
    spec.undoResult = _undoResult;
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
    _ResolveCaretRect(pic, existingCookie, &caret);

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
    if (_shownContext) { _shownContext->Release(); _shownContext = nullptr; }
    if (_shownAnchor) { _shownAnchor->Release(); _shownAnchor = nullptr; }
}

void CTextService::_ClearAssoc()
{
    _assoc.clear();
}

// 联想窗：上屏后立刻给"下一词候选"（无数字前缀；Tab 上屏、Esc 关闭、任意键继续正常输入）
void CTextService::_ShowAssocWindow(ITfContext* pic)
{
    _RememberShownContext(pic);
    if (_assoc.empty()) return;
    py::CandSpec spec;
    spec.items = _assoc;
    spec.cur = 0;
    spec.page = 1;
    spec.pages = 1;
    spec.mode = _enMode ? L"\u82f1" : L"\u4e2d";
    spec.noIndex = true;

    RECT caret = { 100, 100, 100, 116 };
    _ResolveCaretRect(pic, nullptr, &caret);
    _candWin.Show(nullptr, caret, spec);
    imeprivacy::WriteDiagnosticEvent(g_hInst, imeprivacy::DiagnosticEvent::Association);
}

// ================= 剪贴板历史面板 =================
// Ctrl+Shift+V 呼出，最高优先级：中/英模式、组合中、历史为空时都由输入法接管，不交给应用。
// 历史为空时显示不可上屏的“暂无记录”占位；组合中上屏则以剪贴板文本替换组合串。
// 面板打开时：数字键/空格/回车上屏，方向键选择，[ ] - = PgUp/PgDn 翻页，
// Delete 删除当前条、Shift+Delete 清空全部，Esc 或再按 Ctrl+Shift+V 关闭；其他键关闭面板后照常处理。
// 上屏走联想同款事务（association），不进入任何个人学习表。
bool CTextService::_IsClipboardHotkey(WPARAM vk, bool ctrl, bool shift, bool alt)
{
    return vk == 'V' && ctrl && shift && !alt;
}

std::wstring CTextService::_ClipboardPath() const
{
    return _clipboardPathOverride.empty() ? clipboard::DefaultPath() : _clipboardPathOverride;
}

static bool ClipboardModifierVk(WPARAM vk)
{
    return vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_CONTROL || vk == VK_LCONTROL ||
           vk == VK_RCONTROL || vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU || vk == VK_LWIN || vk == VK_RWIN;
}

bool CTextService::_ClipboardWantsKey(WPARAM vk) const
{
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    if (_clip.empty()) {
        // 最高优先级：Ctrl+Shift+V 始终由输入法接管（无论是否正在组合、是否有历史）
        return _IsClipboardHotkey(vk, ctrl, shift, alt);
    }
    if (ClipboardModifierVk(vk)) return false;
    if (_IsClipboardHotkey(vk, ctrl, shift, alt)) return true;
    if (ctrl || alt) return false;
    const int per = py::kCandPerPage;
    const int pageStart = (_clipSel / per) * per;
    if (vk >= '1' && vk <= '9') return pageStart + (int)(vk - '1') < (int)_clip.size() && (int)(vk - '1') < per;
    switch (vk) {
    case VK_SPACE: case VK_RETURN: case VK_ESCAPE:
    case VK_UP: case VK_DOWN: case VK_LEFT: case VK_RIGHT:
    case VK_PRIOR: case VK_NEXT: case VK_OEM_4: case VK_OEM_6: case VK_OEM_MINUS: case VK_OEM_PLUS:
    case VK_DELETE:
        return true;
    default:
        return false;
    }
}

bool CTextService::_OpenClipboardPanel(ITfContext* pic)
{
    if (!pic) return false;
    std::vector<clipboard::Entry> entries;
    { clipboard::FileLock lock; clipboard::Load(_ClipboardPath(), entries); }
    _ClearAssoc();
    _clip.clear();
    _clipEmpty = entries.empty();
    if (_clipEmpty) _clip.push_back(L"（剪贴板暂无记录）");   // 占位提示，不可上屏
    for (auto& e : entries) _clip.push_back(std::move(e.text));
    _clipSel = 0;
    _ShowClipboardWindow(pic);
    return true;
}

void CTextService::_CloseClipboardPanel(ITfContext* pic)
{
    if (_clip.empty()) return;
    _clip.clear();
    _clipSel = 0;
    _clipEmpty = false;
    // 组合中呼出的面板：关闭后恢复拼音候选；否则隐藏候选窗
    if (pic && !_compose.empty() && !_candsAll.empty()) _ShowCandidatesWindow(pic);
    else _HideCandidatesWindow();
}

void CTextService::_ShowClipboardWindow(ITfContext* pic)
{
    if (_clip.empty()) { _HideCandidatesWindow(); return; }
    _RememberShownContext(pic);
    const int per = py::kCandPerPage;
    if (_clipSel < 0) _clipSel = 0;
    if (_clipSel >= (int)_clip.size()) _clipSel = (int)_clip.size() - 1;
    const int page = _clipSel / per;
    py::CandSpec spec;
    for (int i = page * per; i < (int)_clip.size() && i < (page + 1) * per; ++i)
        spec.items.push_back(clipboard::Preview(_clip[(size_t)i]));
    spec.cur = _clipSel - page * per;
    spec.page = page + 1;
    spec.pages = ((int)_clip.size() + per - 1) / per;
    spec.mode = _enMode ? L"\u82f1" : L"\u4e2d";
    spec.clipboard = true;
    spec.clipboardEmpty = _clipEmpty;
    RECT caret = { 100, 100, 100, 116 };
    _ResolveCaretRect(pic, nullptr, &caret);
    _candWin.Show(nullptr, caret, spec);
}

void CTextService::_CommitClipboard(ITfContext* pic, int index, bool fromMouse)
{
    if (!pic || index < 0 || index >= (int)_clip.size()) return;
    if (_clipEmpty) { _CloseClipboardPanel(pic); return; }   // 占位提示不上屏
    CommitSnapshot snapshot;
    snapshot.text = _clip[(size_t)index];
    snapshot.explicitSelection = true;
    snapshot.association = true;   // 不学习、不记录上文，提交后关闭面板
    _RequestCandidateCommit(pic, snapshot, fromMouse);
}

bool CTextService::_HandleClipboardKey(ITfContext* pic, WPARAM vk)
{
    if (!_ClipboardWantsKey(vk)) {
        if (!_clip.empty() && !ClipboardModifierVk(vk)) _CloseClipboardPanel(pic);
        return false;
    }
    if (_clip.empty()) return _OpenClipboardPanel(pic);
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const int per = py::kCandPerPage;
    const int count = (int)_clip.size();
    const int pages = (count + per - 1) / per;
    const int page = _clipSel / per;
    if (vk == 'V') { _CloseClipboardPanel(pic); return true; } // 再按 Ctrl+Shift+V 关闭
    if (vk >= '1' && vk <= '9') { _CommitClipboard(pic, page * per + (int)(vk - '1'), false); return true; }
    switch (vk) {
    case VK_SPACE: case VK_RETURN: _CommitClipboard(pic, _clipSel, false); return true;
    case VK_ESCAPE: _CloseClipboardPanel(pic); return true;
    case VK_UP: case VK_LEFT: if (_clipSel > 0) --_clipSel; break;
    case VK_DOWN: case VK_RIGHT: if (_clipSel + 1 < count) ++_clipSel; break;
    case VK_PRIOR: case VK_OEM_4: case VK_OEM_MINUS: if (page > 0) _clipSel = (page - 1) * per; break;
    case VK_NEXT: case VK_OEM_6: case VK_OEM_PLUS: if (page + 1 < pages) _clipSel = (page + 1) * per; break;
    case VK_DELETE: {
        if (_clipEmpty) break;
        const std::wstring target = _clip[(size_t)_clipSel];
        {
            clipboard::FileLock lock;
            std::vector<clipboard::Entry> entries;
            clipboard::Load(_ClipboardPath(), entries);
            if (shift) entries.clear();
            else entries.erase(std::remove_if(entries.begin(), entries.end(),
                [&](const clipboard::Entry& e) { return e.text == target; }), entries.end());
            clipboard::Save(_ClipboardPath(), entries);
        }
        if (shift) _clip.clear();
        else _clip.erase(_clip.begin() + _clipSel);
        if (_clip.empty()) { _clipSel = 0; _clip.push_back(L"（剪贴板暂无记录）"); _clipEmpty = true; _ShowClipboardWindow(pic); return true; }
        if (_clipSel >= (int)_clip.size()) _clipSel = (int)_clip.size() - 1;
        break;
    }
    default:
        break;
    }
    _ShowClipboardWindow(pic);
    return true;
}

// 鼠标点选候选（对齐微软拼音：点哪上屏哪、且算"显式选择"会进学习表）。
// 点击发生在候选窗自己的消息循环里（仍是 TIP 线程），焦点上下文要现取。
bool CTextService::_IsFocusedContext(ITfContext* context) const
{
    if (!_pTIM || !context || !_tid) return false;
    ITfDocumentMgr* doc = nullptr;
    ITfContext* focused = nullptr;
    if (SUCCEEDED(_pTIM->GetFocus(&doc)) && doc) { doc->GetTop(&focused); doc->Release(); }
    const bool same = SameContext(focused, context);
    if (focused) focused->Release();
    return same;
}

bool CTextService::_PrepareInputContext(ITfContext* context)
{
    const bool editable = IMECanEdit(context, _pTIM) && (!_pTIM || _IsFocusedContext(context));
    ITfContext* owner = _compositionContext ? _compositionContext :
                       (_shownContext ? _shownContext : _lastCommitContext);
    // A late callback from another context must pass through without cancelling
    // the input that still belongs to the currently focused editor.
    if (!editable && context && owner && !SameContext(owner, context) && _IsFocusedContext(owner))
        return false;
    const bool changed = (_compositionContext && !SameContext(_compositionContext, context)) ||
                         (_shownContext && !SameContext(_shownContext, context)) ||
                         (_lastCommitContext && !SameContext(_lastCommitContext, context));
    if (!editable || changed) {
        if (changed && !_HasCtrlOrAltDown()) _shortcutKeys.Reset();
        // Some editors refuse StartComposition. The shown candidate still owns
        // a context, and its buffered input must never be committed into the
        // next field. Invalidate queued clicks before releasing those owners.
        _ResetComposition();
        _ReleaseCompositionReference();
        _ClearCommitReceipt();
        _lastCommittedPy.clear();
        _ClearAssoc();
        _hasLastCaret = false;
        _lastCaretContextKey = nullptr;
        _HideCandidatesWindow();
    }
    return editable;
}

void CTextService::_RememberShownContext(ITfContext* context)
{
    if (_shownContext && context && !SameContext(_shownContext, context)) {
        _hasLastCaret = false;
        _lastCaretContextKey = nullptr;
    }
    if (context) context->AddRef();
    if (_shownContext) _shownContext->Release();
    _shownContext = context;
    if (_shownAnchor) { _shownAnchor->Release(); _shownAnchor = nullptr; }
}

void CTextService::_ReleaseCompositionReference()
{
    _publishedCompose.clear();
    _publishedComposeDisplay.clear();
    ITfComposition* composition = _pComposition;
    _pComposition = nullptr;
    if (composition) composition->Release();
    if (_compositionContext) { _compositionContext->Release(); _compositionContext = nullptr; }
}

static ULONGLONG RollbackHash(const wchar_t* text, size_t count)
{
    ULONGLONG hash = 1469598103934665603ULL;
    for (size_t i = 0; i < count; ++i) { hash ^= static_cast<unsigned short>(text[i]); hash *= 1099511628211ULL; }
    return hash;
}

// Only the latest owned committed range is read, up to 128 UTF-16 units. The
// fingerprint, not a surrounding document sample, survives this function.
static bool ReadRollbackFingerprint(ITfRange* range, TfEditCookie ec, ULONGLONG& hash, ULONG& count)
{
    imepunct::Range cursor;
    if (!range || FAILED(range->Clone(cursor.Out())) || !cursor.value) return false;
    wchar_t text[129] = {}; count = 0;
    const HRESULT hr = cursor->GetText(ec, TF_TF_MOVESTART, text, _countof(text), &count);
    LONG remaining = 1;
    const bool complete = SUCCEEDED(hr) && count <= 128 &&
        SUCCEEDED(cursor->CompareStart(ec, range, TF_ANCHOR_END, &remaining)) && remaining == 0;
    if (complete) hash = RollbackHash(text, count);
    SecureZeroMemory(text, sizeof(text));
    return complete;
}

class CLearningEditObserver final : public ITfTextEditSink {
public:
    explicit CLearningEditObserver(CTextService* service) : _service(service) { InterlockedIncrement(&g_cRefDll); }
    ~CLearningEditObserver() { InterlockedDecrement(&g_cRefDll); }
    void Detach() { _service = nullptr; }
    STDMETHODIMP QueryInterface(REFIID iid, void** out) {
        if (!out) return E_INVALIDARG; *out = nullptr;
        if (iid != IID_IUnknown && iid != IID_ITfTextEditSink) return E_NOINTERFACE;
        *out = static_cast<ITfTextEditSink*>(this); AddRef(); return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() { return InterlockedIncrement(&_refs); }
    STDMETHODIMP_(ULONG) Release() { LONG refs = InterlockedDecrement(&_refs); if (!refs) delete this; return refs; }
    STDMETHODIMP OnEndEdit(ITfContext* context, TfEditCookie ec, ITfEditRecord* record) {
        AddRef(); CTextService* service = _service;
        if (service) service->AddRef();
        try { if (service) service->_OnObservedTextEdit(context, ec, record); } catch (...) {}
        if (service) service->Release();
        Release(); return S_OK;
    }
private:
    LONG _refs = 1;
    CTextService* _service; // Detached before unadvising; no context/service reference cycle.
};

void CTextService::_StopAutomaticRollback()
{
    if (_learningEditObserver) static_cast<CLearningEditObserver*>(_learningEditObserver)->Detach();
    if (_learningEditSource && _learningEditCookie != TF_INVALID_COOKIE)
        _learningEditSource->UnadviseSink(_learningEditCookie);
    if (_learningEditSource) _learningEditSource->Release();
    if (_learningEditObserver) _learningEditObserver->Release();
    if (_autoRollbackRange) _autoRollbackRange->Release();
    _learningEditSource = nullptr; _learningEditObserver = nullptr;
    _learningEditCookie = TF_INVALID_COOKIE; _autoRollbackRange = nullptr;
    _autoRollbackToken = 0; _autoRollbackIntent = 0; _autoRollbackVerified = false;
    _autoRollbackTick = 0; _autoRollbackArmedTick = 0;
}

void CTextService::_ClearCommitReceipt()
{
    _StopAutomaticRollback();
    if (_lastCommitContext) _lastCommitContext->Release();
    if (_lastCommitRange) _lastCommitRange->Release();
    _lastCommitContext = nullptr;
    _lastCommitRange = nullptr;
    _lastCommitId = 0;
    _lastLearningReceipts.clear();
    _lastUndoToken = 0;
    _pendingUndoToken = 0;
}

void CTextService::_TrackAutomaticRollback(ITfContext* context, TfEditCookie ec,
                                          const CommitSnapshot& snapshot, ITfRange* range)
{
    if (!snapshot.automaticRollback || !_lastUndoToken || _lastLearningReceipts.empty() ||
        !context || !range || snapshot.text.empty() || snapshot.text.size() > 128) return;
    TF_STATUS status = {};
    if (FAILED(context->GetStatus(&status)) || (status.dwStaticFlags & TS_SS_TRANSITORY)) return;
    ULONGLONG hash = 0; ULONG count = 0;
    if (!ReadRollbackFingerprint(range, ec, hash, count) || count != snapshot.text.size() ||
        hash != RollbackHash(snapshot.text.data(), snapshot.text.size())) return;
    if (FAILED(range->Clone(&_autoRollbackRange)) || !_autoRollbackRange ||
        FAILED(_autoRollbackRange->SetGravity(ec, TF_GRAVITY_BACKWARD, TF_GRAVITY_FORWARD)) ||
        FAILED(context->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&_learningEditSource))) ||
        !_learningEditSource) { _StopAutomaticRollback(); return; }
    auto* observer = new(std::nothrow) CLearningEditObserver(this);
    if (!observer) { _StopAutomaticRollback(); return; }
    _learningEditObserver = observer;
    if (FAILED(_learningEditSource->AdviseSink(IID_ITfTextEditSink, observer, &_learningEditCookie)) ||
        _learningEditCookie == TF_INVALID_COOKIE) { _StopAutomaticRollback(); return; }
    _autoRollbackToken = _lastUndoToken; _autoRollbackTick = GetTickCount64();
    _autoRollbackHash = hash; _autoRollbackLength = count;
    size_t prefixLength = snapshot.text.size() - 1;
    if (prefixLength && snapshot.text[prefixLength] >= 0xdc00 && snapshot.text[prefixLength] <= 0xdfff &&
        snapshot.text[prefixLength-1] >= 0xd800 && snapshot.text[prefixLength-1] <= 0xdbff) --prefixLength;
    _autoRollbackPrefixHash = RollbackHash(snapshot.text.data(), prefixLength);
    _autoRollbackRestoreKnown = snapshot.restoreKnown;
    _autoRollbackRestoreHash = snapshot.restoreHash;
    _autoRollbackRestoreLength = snapshot.restoreLength;
}

class CRollbackIntentSession final : public ITfEditSession {
public:
    CRollbackIntentSession(CTextService* service,ITfContext* context,unsigned intent)
        :_service(service),_context(context),_intent(intent),_token(service->_autoRollbackToken) {
        _service->AddRef(); _context->AddRef(); InterlockedIncrement(&g_cRefDll);
    }
    ~CRollbackIntentSession(){_context->Release();_service->Release();InterlockedDecrement(&g_cRefDll);}
    STDMETHODIMP QueryInterface(REFIID iid,void** out){if(!out)return E_INVALIDARG;*out=nullptr;
        if(iid!=IID_IUnknown&&iid!=IID_ITfEditSession)return E_NOINTERFACE;*out=static_cast<ITfEditSession*>(this);AddRef();return S_OK;}
    STDMETHODIMP_(ULONG) AddRef(){return InterlockedIncrement(&_refs);}
    STDMETHODIMP_(ULONG) Release(){LONG refs=InterlockedDecrement(&_refs);if(!refs)delete this;return refs;}
    STDMETHODIMP DoEditSession(TfEditCookie ec){
        if(!_token||_service->_autoRollbackToken!=_token||!_service->_autoRollbackRange||
            !_service->_IsFocusedContext(_context)||!SameContext(_context,_service->_lastCommitContext)||
            !imeprivacy::ReadLearningPolicy(_context,ec,_service->_autoRollbackRange).mayLearn)return E_ABORT;
        TF_SELECTION selection{};ULONG fetched=0;LONG start=1,end=1;
        const bool atEnd=SUCCEEDED(_context->GetSelection(ec,TF_DEFAULT_SELECTION,1,&selection,&fetched))&&
            fetched==1&&selection.range&&
            SUCCEEDED(selection.range->CompareStart(ec,_service->_autoRollbackRange,TF_ANCHOR_END,&start))&&
            SUCCEEDED(selection.range->CompareEnd(ec,_service->_autoRollbackRange,TF_ANCHOR_END,&end))&&start==0&&end==0;
        if(selection.range)selection.range->Release();
        ULONGLONG hash=0;ULONG count=0;
        if(!atEnd||!ReadRollbackFingerprint(_service->_autoRollbackRange,ec,hash,count)||
            count!=_service->_autoRollbackLength||hash!=_service->_autoRollbackHash)return E_ABORT;
        _service->_autoRollbackIntent=_intent;_service->_autoRollbackArmedTick=GetTickCount64();return S_OK;
    }
private:
    LONG _refs=1;CTextService* _service;ITfContext* _context;unsigned _intent;unsigned long _token;
};

void CTextService::_ObserveRollbackKey(ITfContext* context, WPARAM key, LPARAM flags)
{
    if (!_autoRollbackRange) return;
    if (GetTickCount64()-_autoRollbackTick>5000 || !_compose.empty() ||
        !_IsFocusedContext(context) || !SameContext(context,_lastCommitContext)) { _StopAutomaticRollback(); return; }
    const bool ctrl = (_shortcutKeys.held & 7u) != 0 || (GetKeyState(VK_CONTROL)&0x8000) != 0;
    const bool other = (_shortcutKeys.held & ~7u) != 0 || (flags&(LPARAM(1)<<29)) != 0 ||
        (GetKeyState(VK_MENU)&0x8000) || (GetKeyState(VK_LWIN)&0x8000) || (GetKeyState(VK_RWIN)&0x8000);
    const unsigned intent = !other && key==VK_BACK && !ctrl ? 1 : (!other && key=='Z' && ctrl ? 2 : 0);
    if (!intent) { if (!ShortcutKeys::Bit(key)) _StopAutomaticRollback(); return; }
    _autoRollbackIntent=0;_autoRollbackArmedTick=0;
    auto* session=new(std::nothrow) CRollbackIntentSession(this,context,intent);
    if(!session)return;
    HRESULT hr=E_FAIL;context->RequestEditSession(_tid,session,TF_ES_SYNC|TF_ES_READ,&hr);session->Release();
}

void CTextService::_OnObservedTextEdit(ITfContext* context,TfEditCookie ec,ITfEditRecord* record)
{
    if(!_autoRollbackRange||!record||!_autoRollbackIntent||!_autoRollbackToken||
        _autoRollbackToken!=_lastUndoToken||GetTickCount64()-_autoRollbackTick>5000||
        GetTickCount64()-_autoRollbackArmedTick>1000||!_IsFocusedContext(context)||
        !SameContext(context,_lastCommitContext))return;
    BOOL mine=TRUE;
    if(FAILED(context->InWriteSession(_tid,&mine))||mine)return;
    // Scope is checked before any content access. Unknown/private scopes stop observation.
    if(!imeprivacy::ReadLearningPolicy(context,ec,_autoRollbackRange).mayLearn){_StopAutomaticRollback();return;}
    IEnumTfRanges* updates=nullptr;
    if(FAILED(record->GetTextAndPropertyUpdates(TF_GTP_INCL_TEXT,nullptr,0,&updates))||!updates)return;
    bool touched=false;ULONG fetched=0;ITfRange* changed=nullptr;
    for(unsigned n=0;n<32 && SUCCEEDED(updates->Next(1,&changed,&fetched)) && fetched==1;++n){
        LONG first=1,last=-1;
        if(changed&&SUCCEEDED(changed->CompareStart(ec,_autoRollbackRange,TF_ANCHOR_END,&first))&&
            SUCCEEDED(changed->CompareEnd(ec,_autoRollbackRange,TF_ANCHOR_START,&last))&&first<=0&&last>=0)touched=true;
        if(changed)changed->Release();changed=nullptr;
        if(touched)break;
    }
    if(changed)changed->Release();updates->Release();
    if(!touched)return;
    TF_SELECTION selection{};ULONG selected=0;LONG first=1,last=1;
    const bool caret=SUCCEEDED(context->GetSelection(ec,TF_DEFAULT_SELECTION,1,&selection,&selected))&&selected==1&&selection.range&&
        SUCCEEDED(selection.range->CompareStart(ec,_autoRollbackRange,TF_ANCHOR_END,&first))&&
        SUCCEEDED(selection.range->CompareEnd(ec,_autoRollbackRange,TF_ANCHOR_END,&last))&&first==0&&last==0;
    if(selection.range)selection.range->Release();
    ULONGLONG hash=0;ULONG length=0;
    const bool read=caret&&ReadRollbackFingerprint(_autoRollbackRange,ec,hash,length);
    const bool deleted=read&&length<_autoRollbackLength&&hash==_autoRollbackPrefixHash&&
        (_autoRollbackLength-length==1||_autoRollbackLength-length==2);
    const bool restored=read&&_autoRollbackRestoreKnown&&length==_autoRollbackRestoreLength&&hash==_autoRollbackRestoreHash;
    const unsigned intent=_autoRollbackIntent;_autoRollbackIntent=0;
    if((intent==1&&deleted)||(intent==2&&restored)){
        _autoRollbackVerified=true;
        _RequestLearningUndo(_autoRollbackToken,true);
    }else _StopAutomaticRollback();
}

bool CTextService::_CanUndoLearning() const
{
    return _lastCommitId && _lastUndoToken && !_lastLearningReceipts.empty() &&
           !_pendingCommitId && !_pendingUndoToken && !_memoryReloadPending &&
           _learningStorageReady && _learningBlocklistReady &&
           _IsFocusedContext(_lastCommitContext);
}

// A menu action retracts its own learning events. It does not guess whether the
// user pressed the host application's Undo, and never writes committed text.
class CLearningUndoSession final : public ITfEditSession {
public:
    CLearningUndoSession(CTextService* service, ITfContext* context, unsigned long token, bool automatic)
        : _service(service), _context(context), _token(token), _epoch(service->_stateEpoch),
          _commitId(service->_lastCommitId), _anchor(automatic ? nullptr : service->_shownAnchor), _automatic(automatic) {
        _service->AddRef(); _context->AddRef();
        if (_anchor) _anchor->AddRef();
        InterlockedIncrement(&g_cRefDll);
    }
    ~CLearningUndoSession() {
        if (_anchor) _anchor->Release();
        _context->Release(); _service->Release();
        InterlockedDecrement(&g_cRefDll);
    }
    STDMETHODIMP QueryInterface(REFIID iid, void** out) {
        if (!out) return E_INVALIDARG;
        *out = nullptr;
        if (iid != IID_IUnknown && iid != IID_ITfEditSession) return E_NOINTERFACE;
        *out = static_cast<ITfEditSession*>(this); AddRef(); return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() { return InterlockedIncrement(&_refs); }
    STDMETHODIMP_(ULONG) Release() { LONG refs = InterlockedDecrement(&_refs); if (!refs) delete this; return refs; }
    STDMETHODIMP DoEditSession(TfEditCookie ec) {
        try { return Execute(ec); }
        catch (...) {
            if (_service->_pendingUndoToken == _token) _service->_pendingUndoToken = 0;
            return E_FAIL;
        }
    }
private:
    HRESULT Execute(TfEditCookie ec) {
        const bool current = _service->_pendingUndoToken == _token &&
            _service->_lastUndoToken == _token && _service->_lastCommitId == _commitId &&
            _service->_stateEpoch == _epoch && !_service->_pendingCommitId &&
            _service->_IsFocusedContext(_context) && !_service->_memoryReloadPending &&
            SameContext(_service->_lastCommitContext, _context) && IMECanEdit(_context, _service->_pTIM) &&
            (!_automatic || (_service->_autoRollbackVerified && _service->_autoRollbackToken == _token));
        if (!current) {
            if (_service->_pendingUndoToken == _token) _service->_pendingUndoToken = 0;
            return E_ABORT;
        }
        if (_anchor) {
            TF_SELECTION selection = {}; ULONG fetched = 0;
            LONG start = 1, end = 1;
            const bool same = SUCCEEDED(_context->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &fetched)) &&
                fetched == 1 && selection.range &&
                SUCCEEDED(_anchor->CompareStart(ec, selection.range, TF_ANCHOR_START, &start)) &&
                SUCCEEDED(_anchor->CompareEnd(ec, selection.range, TF_ANCHOR_END, &end)) && start == 0 && end == 0;
            if (selection.range) selection.range->Release();
            if (!same) {
                _service->_LearningUndoCompleted(_context, ec, _token, "expired", true);
                return E_ABORT;
            }
        }
        const auto policy = imeprivacy::ReadLearningPolicy(_context, ec, nullptr);
        if (!policy.mayLearn) {
            _service->_LearningUndoCompleted(_context, ec, _token, "private", true);
            return E_ABORT;
        }
        // Explicit, infrequent command: refresh generations/revisions here, never
        // from the typing path. Other processes' clear/forget cannot be undone.
        bool ready = _service->_learningStorageReady && _service->_learningBlocklistReady;
        if (!_automatic) {
            ready = _service->_RefreshLearningBlocklist();
            if (!_service->_learnPath.empty()) ready = _service->_engine.Load(_service->_learnPath) && ready;
            if (!_service->_userWordsPath.empty()) ready = _service->_lexicon.LoadUserWords(_service->_userWordsPath) && ready;
            if (!_service->_userBigramsPath.empty()) ready = _service->_lexicon.LoadUserBigrams(_service->_userBigramsPath) && ready;
        }
        // The verified Backspace/Ctrl+Z observer never does filesystem I/O on
        // the host edit/key path. Generation/rule changes are rechecked by the
        // worker's eventual transaction; obsolete receipts cannot revive them.
        if (!ready) {
            _service->_LearningUndoCompleted(_context, ec, _token, "retry", false);
            return E_FAIL;
        }
        bool valid = !_service->_lastLearningReceipts.empty();
        for (const auto& event : _service->_lastLearningReceipts) {
            switch (event.kind) {
            case CTextService::LearningReceiptKind::Parse: valid = _service->_engine.CanUndoReceipt(event.receipt) && valid; break;
            case CTextService::LearningReceiptKind::Word: valid = _service->_lexicon.CanUndoWordReceipt(event.receipt) && valid; break;
            case CTextService::LearningReceiptKind::Bigram: valid = _service->_lexicon.CanUndoBigramReceipt(event.receipt) && valid; break;
            }
        }
        if (!valid) {
            _service->_LearningUndoCompleted(_context, ec, _token, "expired", true);
            return E_ABORT;
        }
        bool all = true, any = false;
        for (const auto& event : _service->_lastLearningReceipts) {
            bool undone = false;
            switch (event.kind) {
            case CTextService::LearningReceiptKind::Parse: undone = _service->_engine.UndoReceipt(event.receipt); break;
            case CTextService::LearningReceiptKind::Word: undone = _service->_lexicon.UndoWordReceipt(event.receipt); break;
            case CTextService::LearningReceiptKind::Bigram: undone = _service->_lexicon.UndoBigramReceipt(event.receipt); break;
            }
            all = all && undone; any = any || undone;
        }
        if (any) _service->_candWin.ScheduleIdleFlush();
        _service->_LearningUndoCompleted(_context, ec, _token, all ? "undone" : (any ? "partial" : "expired"), true);
        return all ? S_OK : E_FAIL;
    }
    LONG _refs = 1;
    CTextService* _service;
    ITfContext* _context;
    unsigned long _token;
    ULONGLONG _epoch;
    ULONGLONG _commitId;
    ITfRange* _anchor;
    bool _automatic;
};

void CTextService::_RequestLearningUndo(unsigned long token, bool verifiedDocumentRollback)
{
    if (!token || token != _lastUndoToken || !_CanUndoLearning()) return;
    ITfContext* context = _lastCommitContext;
    _pendingUndoToken = token;
    auto* session = new(std::nothrow) CLearningUndoSession(this, context, token, verifiedDocumentRollback);
    if (!session) { _pendingUndoToken = 0; return; }
    HRESULT editHr = E_FAIL;
    const HRESULT hr = context->RequestEditSession(_tid, session, TF_ES_READ | TF_ES_ASYNCDONTCARE, &editHr);
    session->Release();
    if (FAILED(hr) || (FAILED(editHr) && editHr != TF_S_ASYNC)) {
        if (_pendingUndoToken == token) {
            _pendingUndoToken = 0;
            _undoResult = "retry";
            if (!_compose.empty() && _IsFocusedContext(context)) _ShowCandidatesWindow(context);
        }
    }
}

void CTextService::_LearningUndoCompleted(ITfContext* context, TfEditCookie ec,
                                         unsigned long token, const char* result, bool invalidate)
{
    if (_lastUndoToken != token) return;
    _pendingUndoToken = 0;
    _undoResult = result;
    if (invalidate) {
        _ClearCommitReceipt();
        _lastCommittedPy.clear();
        // Do not rejoin a deliberately retracted prefix into a later whole word.
        if (_stepSegments) {
            _stepLearningAllowed = false;
            _stepCommittedText.clear(); _stepCommittedPy.clear();
            _stepSegments = 0; _stepExplicitSelection = false;
        }
    }
    if (!_compose.empty() && _shownContext && SameContext(context, _shownContext) && _IsFocusedContext(context))
        _ShowCandidatesWindow(context, &ec);
}

// An edit request owns its immutable candidate snapshot and COM references until completion.
// Queued != committed: no memory, UI clearing or receipt is emitted before SetText succeeds.
class CCommitSession : public ITfEditSession {
public:
    CCommitSession(CTextService* service, ITfContext* context, const CTextService::CommitSnapshot& snapshot)
        : _service(service), _context(context), _snapshot(snapshot) {
        _service->AddRef();
        _context->AddRef();
        if (_snapshot.selectionAnchor) _snapshot.selectionAnchor->AddRef();
        InterlockedIncrement(&g_cRefDll);
    }
    ~CCommitSession() {
        if (_snapshot.selectionAnchor) _snapshot.selectionAnchor->Release();
        _context->Release();
        _service->Release();
        InterlockedDecrement(&g_cRefDll);
    }
    STDMETHODIMP QueryInterface(REFIID iid, void** out) {
        if (!out) return E_INVALIDARG;
        *out = nullptr;
        if (iid != IID_IUnknown && iid != IID_ITfEditSession) return E_NOINTERFACE;
        *out = static_cast<ITfEditSession*>(this); AddRef(); return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() { return InterlockedIncrement(&_refs); }
    STDMETHODIMP_(ULONG) Release() { LONG refs = InterlockedDecrement(&_refs); if (!refs) delete this; return refs; }
    STDMETHODIMP DoEditSession(TfEditCookie ec) {
        __try { return Execute(ec); }
        __except(EXCEPTION_EXECUTE_HANDLER) {
            if (_service->_pendingCommitId == _snapshot.id) _service->_pendingCommitId = 0;
            return E_FAIL;
        }
    }
    HRESULT Execute(TfEditCookie ec) {
        DiagnosticSpan measurement(imeprivacy::DiagnosticEvent::Commit);
        if (_service->_pendingCommitId != _snapshot.id ||
            _service->_stateEpoch != _snapshot.epoch ||
            !_service->_IsFocusedContext(_context) || !IMECanEdit(_context, _service->_pTIM)) {
            if (_service->_pendingCommitId == _snapshot.id) _service->_pendingCommitId = 0;
            return E_ABORT;
        }
        if (_snapshot.fromMouse) {
            TF_SELECTION selection = {};
            ULONG fetched = 0;
            const HRESULT selectionHr = _context->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &fetched);
            LONG startDelta = 1, endDelta = 1;
            const bool sameAnchor = SUCCEEDED(selectionHr) && fetched == 1 && selection.range &&
                _snapshot.selectionAnchor &&
                SUCCEEDED(_snapshot.selectionAnchor->CompareStart(ec, selection.range, TF_ANCHOR_START, &startDelta)) &&
                SUCCEEDED(_snapshot.selectionAnchor->CompareEnd(ec, selection.range, TF_ANCHOR_END, &endDelta)) &&
                startDelta == 0 && endDelta == 0;
            if (selection.range) selection.range->Release();
            if (!sameAnchor) { _service->_pendingCommitId = 0; return E_ABORT; }
        }
        ITfRange* insertionRange = nullptr;
        if (_service->_pComposition) _service->_pComposition->GetRange(&insertionRange);
        const auto policy = imeprivacy::ReadLearningPolicy(_context, ec, insertionRange);
        if (insertionRange) insertionRange->Release();
        if (!_service->_pComposition && !_snapshot.restoreKnown) {
            TF_SELECTION selection = {}; ULONG fetched = 0; BOOL empty = FALSE;
            if (SUCCEEDED(_context->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &fetched)) &&
                fetched == 1 && selection.range && SUCCEEDED(selection.range->IsEmpty(ec, &empty)) && empty) {
                _snapshot.restoreKnown = true; _snapshot.restoreLength = 0;
                _snapshot.restoreHash = RollbackHash(L"", 0);
            }
            if (selection.range) selection.range->Release();
        }
        CCompositionSession edit(_service, _context, CSA_COMMIT, _snapshot.text);
        HRESULT hr = edit.DoEditSession(ec);
        if (edit.TextWritten()) {
            measurement.result = S_OK;
            _service->_pendingCommitId = 0;
            try {
                _service->_AfterCandidateCommit(_context, ec, _snapshot,
                    policy.mayLearn && _service->_learningStorageReady && _service->_learningBlocklistReady,
                    edit.WrittenRange());
            } catch (...) {
                // Text is already present. Never leave the written candidate retryable
                // after a failed memory allocation or optional learning operation.
                _service->_ResetComposition();
                _service->_lastCommittedPy.clear();
                _service->_ClearCommitReceipt();
                _service->_ClearAssoc();
                _service->_HideCandidatesWindow();
                if (!_snapshot.remaining.empty()) {
                    _service->_compose = py::RemainingInput(_snapshot.remaining);
                    _service->_stepLearningAllowed = false;
                }
            }
            return S_OK;
        }
        _service->_pendingCommitId = 0;
        // Keep composition and candidates for a retry. The host never hides optimistically.
        measurement.result = FAILED(hr) ? hr : E_FAIL;
        return FAILED(hr) ? hr : E_FAIL;
    }
private:
    LONG _refs = 1;
    CTextService* _service;
    ITfContext* _context;
    CTextService::CommitSnapshot _snapshot;
};


// A punctuation edit has the same success boundary as candidate confirmation.
// No quote toggle survives between contexts and no read is performed outside ec.
class CSmartPunctuationSession final : public ITfEditSession {
public:
    CSmartPunctuationSession(CTextService* service,ITfContext* context,WPARAM key,bool shift,
                            const CTextService::CommitSnapshot& snapshot,bool composing)
        :_service(service),_context(context),_key(key),_shift(shift),_snapshot(snapshot),
         _composing(composing),_epoch(service->_stateEpoch) {
        _service->AddRef();_context->AddRef();InterlockedIncrement(&g_cRefDll);
    }
    ~CSmartPunctuationSession(){_context->Release();_service->Release();InterlockedDecrement(&g_cRefDll);}
    STDMETHODIMP QueryInterface(REFIID id,void** out){if(!out)return E_INVALIDARG;*out=nullptr;
        if(id!=IID_IUnknown&&id!=IID_ITfEditSession)return E_NOINTERFACE;*out=static_cast<ITfEditSession*>(this);AddRef();return S_OK;}
    STDMETHODIMP_(ULONG) AddRef(){return InterlockedIncrement(&_refs);}
    STDMETHODIMP_(ULONG) Release(){LONG refs=InterlockedDecrement(&_refs);if(!refs)delete this;return refs;}
    STDMETHODIMP DoEditSession(TfEditCookie ec){
        __try{return ExecuteSafely(ec);}__except(EXCEPTION_EXECUTE_HANDLER){return FailedEdit();}
    }
    bool Changed()const{return _result.written||_result.caretMoved||_result.protectedSelection;}
private:
    HRESULT FailedEdit(){
        if(_result.written){_service->_ReleaseCompositionReference();_service->_ResetComposition();
            _service->_lastCommittedPy.clear();_service->_HideCandidatesWindow();return S_OK;}
        return E_FAIL;
    }
    HRESULT ExecuteSafely(TfEditCookie ec){try{return Execute(ec);}catch(...){return FailedEdit();}}
    HRESULT Execute(TfEditCookie ec){
        DiagnosticSpan measurement(imeprivacy::DiagnosticEvent::Punctuation);
        if(_service->_stateEpoch!=_epoch||!_service->_IsFocusedContext(_context)||!IMECanEdit(_context,_service->_pTIM))return E_ABORT;
        if(_service->_compositionContext&&!SameContext(_service->_compositionContext,_context))return E_ABORT;
        imepunct::Range target;
        if(_composing&&_service->_pComposition){if(FAILED(_service->_pComposition->GetRange(target.Out())))return E_FAIL;}
        else{TF_SELECTION selection{};ULONG fetched=0;
            if(FAILED(_context->GetSelection(ec,TF_DEFAULT_SELECTION,1,&selection,&fetched))||fetched!=1||!selection.range){if(selection.range)selection.range->Release();return E_FAIL;}
            target.value=selection.range;
        }
        if(!target.value)return E_FAIL;
        const auto policy=imeprivacy::ReadLearningPolicy(_context,ec,target.value);
        if(!policy.mayLearn){
            if(!_composing)return E_ABORT; // Native handling without reading sensitive text.
            bool quote1=false,quote2=false;
            const auto literal=py::GetSmartPunct(_key,_shift,false,&quote2,&quote1);
            if(!literal.text)return E_ABORT;
            imepunct::ApplyLiteral(_context,target.value,ec,_snapshot.text+literal.text,_result);
        }else imepunct::Apply(_context,target.value,ec,_key,_shift,_service->_smartPunct,
            _composing?_snapshot.text:std::wstring(),!_composing,&_result);
        measurement.result = _result.hr;
        if(!_result.written&&!_result.caretMoved)return _result.hr;
        if(_composing&&_result.written){
            ITfComposition* composition=_service->_pComposition;_service->_pComposition=nullptr;
            if(_service->_compositionContext){_service->_compositionContext->Release();_service->_compositionContext=nullptr;}
            if(composition){composition->EndComposition(ec);composition->Release();}
            _service->_AfterCandidateCommit(_context,ec,_snapshot,
                policy.mayLearn&&_service->_learningStorageReady&&_service->_learningBlocklistReady,target.value);
        }
        _service->_lastCommittedPy.clear();
        return S_OK;
    }
    LONG _refs=1;CTextService* _service;ITfContext* _context;WPARAM _key;bool _shift;
    CTextService::CommitSnapshot _snapshot;bool _composing=false;ULONGLONG _epoch;
    imepunct::Result _result;
};

bool CTextService::_HandleSmartPunctuation(ITfContext* context,WPARAM key,bool shift){
    if(!context)return false;
    const bool composing=!_compose.empty();CommitSnapshot snapshot;snapshot.automaticRollback=false;
    if(composing){
        int index=_page*py::kCandPerPage+_sel;
        auto complete=[&](int i){return i>=0&&i<(int)_candsAll.size()&&!_candsAll[i].empty()&&
            (i>=(int)_candRemain.size()||_candRemain[i].empty());};
        if(!complete(index)){index=-1;for(size_t i=0;i<_candsAll.size();++i)if(complete((int)i)){index=(int)i;break;}}
        // Uncertain prefix boundaries are retained rather than overwritten by punctuation.
        if(index<0)return true;
        snapshot.text=_candsAll[index];snapshot.pinyin=index<(int)_candPy.size()?_candPy[index]:_compose;
        snapshot.input=_compose;snapshot.epoch=_stateEpoch;snapshot.id=++_nextCommitId;
        if(!snapshot.id)snapshot.id=++_nextCommitId;
    }
    auto* edit=new(std::nothrow) CSmartPunctuationSession(this,context,key,shift,snapshot,composing);
    if(!edit)return composing;HRESULT result=E_FAIL;
    context->RequestEditSession(_tid,edit,TF_ES_SYNC|TF_ES_READWRITE,&result);
    // With no composition and no mutation, preserve the native key on a refused
    // lock/read/write. A written edit must never be replayed after caret failure.
    const bool handled=composing||edit->Changed();edit->Release();return handled;
}

// Probe under a read cookie, then revalidate under the real write cookie. The
// test callback never mutates text. A refused edit falls back to native Backspace.
class CPairedBackspaceSession final : public ITfEditSession {
public:
    CPairedBackspaceSession(CTextService* service,ITfContext* context,bool write)
        :_service(service),_context(context),_write(write),_epoch(service->_stateEpoch){
        _service->AddRef();_context->AddRef();InterlockedIncrement(&g_cRefDll);
    }
    ~CPairedBackspaceSession(){_context->Release();_service->Release();InterlockedDecrement(&g_cRefDll);}
    STDMETHODIMP QueryInterface(REFIID id,void** out){if(!out)return E_INVALIDARG;*out=nullptr;
        if(id!=IID_IUnknown&&id!=IID_ITfEditSession)return E_NOINTERFACE;*out=static_cast<ITfEditSession*>(this);AddRef();return S_OK;}
    STDMETHODIMP_(ULONG) AddRef(){return InterlockedIncrement(&_refs);}
    STDMETHODIMP_(ULONG) Release(){LONG refs=InterlockedDecrement(&_refs);if(!refs)delete this;return refs;}
    STDMETHODIMP DoEditSession(TfEditCookie ec){
        __try{return ExecuteSafely(ec);}__except(EXCEPTION_EXECUTE_HANDLER){return _written?S_OK:E_FAIL;}
    }
    bool Handled()const{return _write?_written:_matched;}
private:
    HRESULT ExecuteSafely(TfEditCookie ec){try{return Execute(ec);}catch(...){return _written?S_OK:E_FAIL;}}
    HRESULT Execute(TfEditCookie ec){
        if(_service->_stateEpoch!=_epoch||!_service->_smartPunct||_service->_enMode||
           !_service->_compose.empty()||_service->_pComposition||
           !_service->_IsFocusedContext(_context)||!IMECanEdit(_context,_service->_pTIM))return E_ABORT;
        TF_SELECTION selected{};ULONG fetched=0;
        HRESULT hr=_context->GetSelection(ec,TF_DEFAULT_SELECTION,1,&selected,&fetched);
        imepunct::Range caret;caret.value=selected.range;
        if(FAILED(hr)||fetched!=1||!caret.value||selected.style.fInterimChar)return E_FAIL;
        if(!imeprivacy::ReadLearningPolicy(_context,ec,caret.value).mayLearn)return E_ABORT;
        imepunct::Range pair;
        hr=imepunct::EmptyPairRange(caret.value,ec,pair);
        if(hr!=S_OK)return hr;
        _matched=true;if(!_write)return S_OK;
        hr=pair->SetText(ec,0,L"",0);
        if(FAILED(hr))return hr;
        _written=true; // Do not replay native deletion if the caret update fails.
        bool moved=false;imepunct::MoveCaret(_context,pair.value,ec,0,moved);
        _service->_lastCommittedPy.clear();return S_OK;
    }
    LONG _refs=1;CTextService* _service;ITfContext* _context;bool _write;
    ULONGLONG _epoch;bool _matched=false,_written=false;
};

bool CTextService::_HandlePairedBackspace(ITfContext* context,bool write){
    if(!context||!_smartPunct||!_compose.empty()||_pComposition)return false;
    auto* edit=new(std::nothrow) CPairedBackspaceSession(this,context,write);
    if(!edit)return false;
    HRESULT result=E_FAIL;
    context->RequestEditSession(_tid,edit,TF_ES_SYNC|(write?TF_ES_READWRITE:TF_ES_READ),&result);
    const bool handled=edit->Handled();edit->Release();return handled;
}

void CTextService::_OnCandidatePicked(int pageIdx)
{
    if (!_shownContext || !_IsFocusedContext(_shownContext)) return;
    ITfContext* context = _shownContext;
    context->AddRef();
    if (!_clip.empty()) {
        const int per = py::kCandPerPage;
        _CommitClipboard(context, (_clipSel / per) * per + pageIdx, true);
    } else if (_compose.empty() && !_assoc.empty()) {
        if (pageIdx >= 0 && pageIdx < (int)_assoc.size()) {
            CommitSnapshot snapshot;
            snapshot.text = _assoc[pageIdx];
            snapshot.explicitSelection = true;
            snapshot.association = true;
            _RequestCandidateCommit(context, snapshot, true);
        }
    } else if (pageIdx >= 0 && pageIdx < (int)_PageItems().size()) {
        _CommitGlobal(context, _page * py::kCandPerPage + pageIdx, true, true);
    }
    context->Release();
}

bool CTextService::_CommitText(ITfContext* pic, const std::wstring& text, int cursorOffset)
{
    if (!pic || text.empty()) return false;
    return _EndComposition(pic, text, cursorOffset);
}

void CTextService::_CommitGlobal(ITfContext* pic, int globalIdx, bool explicitSel, bool fromMouse)
{
    if (!pic || globalIdx < 0 || globalIdx >= (int)_candsAll.size()) return;
    CommitSnapshot snapshot;
    snapshot.text = _candsAll[globalIdx];
    snapshot.pinyin = globalIdx < (int)_candPy.size() ? _candPy[globalIdx] : _compose;
    snapshot.remaining = globalIdx < (int)_candRemain.size() ? _candRemain[globalIdx] : std::string();
    snapshot.input = _compose;
    snapshot.explicitSelection = explicitSel;
    _RequestCandidateCommit(pic, snapshot, fromMouse);
}

void CTextService::_RequestCandidateCommit(ITfContext* context, CommitSnapshot snapshot, bool fromMouse)
{
    if (!context || snapshot.text.empty() || _pendingCommitId || !_IsFocusedContext(context)) return;
    if (fromMouse && !_shownAnchor) return;
    snapshot.fromMouse = fromMouse;
    if (_pComposition && _compositionContext && SameContext(_compositionContext, context)) {
        std::string py = _candPy.empty() ? std::string() : _candPy.front();
        if (!_candRemain.empty() && !_candRemain.front().empty()) py += " " + _candRemain.front();
        const std::wstring before = FormatCompositionDisplay(_compose, py);
        if (before.size() <= 128) {
            snapshot.restoreKnown = true; snapshot.restoreLength = static_cast<ULONG>(before.size());
            snapshot.restoreHash = RollbackHash(before.data(), before.size());
        }
    }
    snapshot.selectionAnchor = fromMouse ? _shownAnchor : nullptr;
    snapshot.epoch = _stateEpoch;
    snapshot.id = ++_nextCommitId;
    if (!snapshot.id) snapshot.id = ++_nextCommitId;
    _pendingCommitId = snapshot.id;
    CCommitSession* session = new(std::nothrow) CCommitSession(this, context, snapshot);
    if (!session) { _pendingCommitId = 0; return; }
    HRESULT editHr = E_FAIL;
    const DWORD flags = TF_ES_READWRITE | (fromMouse ? TF_ES_ASYNCDONTCARE : TF_ES_SYNC);
    HRESULT requestHr = context->RequestEditSession(_tid, session, flags, &editHr);
    session->Release();
    if (FAILED(requestHr) || (FAILED(editHr) && editHr != TF_S_ASYNC)) {
        if (_pendingCommitId == snapshot.id) _pendingCommitId = 0;
    }
}

void CTextService::_AfterCandidateCommit(ITfContext* context, TfEditCookie ec,
                                        const CommitSnapshot& snapshot, bool mayLearn, ITfRange* committedRange)
{
    _ClearCommitReceipt();
    _undoResult.clear();
    // Event receipts contain only the exact increments charged by this commit.
    // They are never inferred later from a word's aggregate frequency.
    if (mayLearn && committedRange) {
        committedRange->Clone(&_lastCommitRange);
        if (_lastCommitRange) {
            _lastCommitContext = context;
            context->AddRef();
            _lastCommitId = snapshot.id;
            if (++_nextUndoToken == 0) ++_nextUndoToken;
            _lastUndoToken = _nextUndoToken;
        }
    }
    const auto remember = [this](LearningReceiptKind kind, const py::memory::Receipt& receipt) {
        if (_lastUndoToken && receipt.Valid()) _lastLearningReceipts.push_back({kind, receipt});
    };
    if (snapshot.association) {
        _ClearAssoc();
        _clip.clear();
        _clipSel = 0;
        _clipEmpty = false;
        // 组合中由剪贴板面板上屏：组合串已被提交文本替换，清理拼音状态
        if (!_compose.empty()) _ResetComposition();
        _lastCommittedPy.clear();
        _HideCandidatesWindow();
        ++_stateEpoch;
        return;
    }
    const bool blocked = _learningBlockedText.count(Utf8Of(snapshot.text)) != 0;
    if (!mayLearn || blocked) {
        _stepLearningAllowed = false;
        _stepExplicitSelection = false;
        _stepSegments = 0;
        _stepCommittedText.clear();
        _stepCommittedPy.clear();
        _lastCommittedPy.clear();
    }
    if (mayLearn && _stepLearningAllowed) {
        ++_stepSegments;
        _stepExplicitSelection = _stepExplicitSelection || snapshot.explicitSelection;
        _stepCommittedText += snapshot.text;
        if (!_stepCommittedPy.empty()) _stepCommittedPy += " ";
        _stepCommittedPy += snapshot.pinyin;
    }
    const bool segmentLearnable = mayLearn && _stepLearningAllowed && !blocked &&
                                  !snapshot.pinyin.empty() && py::IsHanLearningText(snapshot.text);
    if (segmentLearnable) {
        // Every confirmed fragment is useful even when the user cancels the
        // uncommitted suffix. Do not charge the same fragment again at the end.
        if (snapshot.text.size() >= 2 || snapshot.input.size() >= 2 || snapshot.explicitSelection)
            remember(LearningReceiptKind::Word,
                _lexicon.LearnWordWithReceipt(snapshot.pinyin, snapshot.text, snapshot.explicitSelection));
        if (snapshot.text.size() == 1 && snapshot.explicitSelection && snapshot.input.size() == 1) {
            const char initial = snapshot.input[0];
            if (initial >= 'a' && initial <= 'z') remember(LearningReceiptKind::Word,
                _lexicon.LearnInitialCharWithReceipt(initial, snapshot.text, true));
        }
        // A prefix does not expose a trustworthy consumed raw-input span. Its
        // vocabulary is learned, but never map the entire raw string to a prefix.
        if (snapshot.remaining.empty() && (snapshot.explicitSelection || snapshot.text.size() >= 2))
            remember(LearningReceiptKind::Parse,
                _engine.LearnWithReceipt(snapshot.input, snapshot.pinyin, snapshot.explicitSelection));
        if (!_lastCommittedPy.empty() && _lastCommittedPy != snapshot.pinyin &&
            (snapshot.text.size() >= 2 || snapshot.explicitSelection))
            remember(LearningReceiptKind::Bigram,
                _lexicon.LearnBigramWithReceipt(_lastCommittedPy, snapshot.pinyin, snapshot.text, snapshot.explicitSelection));
        _lastCommittedPy = snapshot.pinyin;
        _candWin.ScheduleIdleFlush();
    } else {
        _lastCommittedPy.clear();
    }
    _TrackAutomaticRollback(context, ec, snapshot, committedRange);
    if (!snapshot.remaining.empty()) {
        _compose = py::RemainingInput(snapshot.remaining);
        _composeCursor = std::string::npos;
        _UpdateCandidates();
        std::string fullPy = _candPy.empty() ? std::string() : _candPy[0];
        if (!_candRemain.empty() && !_candRemain[0].empty()) fullPy += " " + _candRemain[0];
        CCompositionSession update(this, context, CSA_UPDATE, FormatCompositionDisplay(_compose, fullPy));
        update.DoEditSession(ec);
        _ShowCandidatesWindow(context, &ec);
        return;
    }
    const bool learnable = mayLearn && _stepLearningAllowed && !blocked &&
                           !_learningBlockedText.count(Utf8Of(_stepCommittedText)) &&
                           py::IsHanLearningText(_stepCommittedText);
    if (learnable) {
        if (_stepSegments > 1 && _stepCommittedText.size() >= 2 && !_stepCommittedPy.empty()) {
            remember(LearningReceiptKind::Word,
                _lexicon.LearnWordWithReceipt(_stepCommittedPy, _stepCommittedText, _stepExplicitSelection));
        }
        _candWin.ScheduleIdleFlush();
    }
    _lastCommittedPy = learnable ? _stepCommittedPy : std::string();
    _ResetComposition();
    _ClearAssoc();
    // The obsolete association/input-habits feature stays disabled. Personal memory is independent.
    _HideCandidatesWindow();
}

// A worker receives only value snapshots. COM objects, the live engine and its
// ranking maps stay on their owner thread. No message pump or candidate callback
// waits for a running save; only object destruction joins the finite batch.
struct CTextService::MemoryIoState {
    struct Batch {
        py::memory::Store parse{2}, words{2}, bigrams{3};
        std::string parsePath, wordsPath, bigramsPath;
        std::wstring directory;
        std::unordered_set<std::string> blocked;
        ULONGLONG epoch = 0;
        bool reload = false, blocklistOk = false;
        bool parseOk = false, wordsOk = false, bigramsOk = false;
        bool parseTouched = false, wordsTouched = false, bigramsTouched = false;
    };
    std::future<std::unique_ptr<Batch>> job;
    unsigned failures = 0;
    ULONGLONG retryAt = 0;
    static bool ReadBlocklist(const std::wstring& directory, std::unordered_set<std::string>& out) {
        if (directory.empty()) return true;
        const auto path = directory + L"tip_csc_block.tsv";
        WIN32_FILE_ATTRIBUTE_DATA attributes{};
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attributes))
            return GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND;
        if (attributes.nFileSizeHigh || attributes.nFileSizeLow > 4 * 1024 * 1024) return false;
        std::ifstream file(path, std::ios::binary);
        if (!file) return false;
        std::string row;
        while (std::getline(file, row)) {
            if (row.size() > 65536) continue;
            const auto delimiter = row.find('\t');
            if (delimiter != std::string::npos) row.resize(delimiter);
            if (!row.empty() && row.back() == '\r') row.pop_back();
            if (!row.empty()) out.insert(std::move(row));
        }
        return !file.bad();
    }
    static std::unique_ptr<Batch> Run(std::unique_ptr<Batch> batch) {
        struct DllLease { ~DllLease() { InterlockedDecrement(&g_cRefDll); } } lease;
        const bool diagnostics = imeprivacy::DiagnosticsEnabled();
        LARGE_INTEGER start{}; if (diagnostics) QueryPerformanceCounter(&start);
        try {
            batch->blocklistOk = ReadBlocklist(batch->directory, batch->blocked);
            const auto one = [&](py::memory::Store& store, const std::string& path, bool& touched) {
                if (path.empty()) return true;
                if (!batch->blocklistOk) return false;
                if (batch->reload) { touched = true; if (!store.Load(path)) return false; }
                if (store.Pending()) { touched = true; return store.Save(path); }
                return true;
            };
            batch->parseOk = one(batch->parse, batch->parsePath, batch->parseTouched);
            batch->wordsOk = one(batch->words, batch->wordsPath, batch->wordsTouched);
            batch->bigramsOk = one(batch->bigrams, batch->bigramsPath, batch->bigramsTouched);
        } catch (...) { /* Report failure; leave the live pending queue untouched. */ }
        if (diagnostics) {
            LARGE_INTEGER end{}, frequency{}; QueryPerformanceCounter(&end); QueryPerformanceFrequency(&frequency);
            const auto duration = frequency.QuadPart ? static_cast<unsigned long long>((end.QuadPart-start.QuadPart)*1000000/frequency.QuadPart) : 0;
            imeprivacy::WriteDiagnosticEvent(g_hInst, imeprivacy::DiagnosticEvent::Memory, duration,
                batch->blocklistOk && batch->parseOk && batch->wordsOk && batch->bigramsOk ? S_OK : E_FAIL);
        }
        return batch;
    }
};

void CTextService::_FlushLearning(bool startNewWork)
{
    try {
        if (_memoryIo && _memoryIo->job.valid()) {
            if (_memoryIo->job.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
                if (startNewWork) _candWin.ScheduleIdleFlush(50);
                return;
            }
            auto result = _memoryIo->job.get();
            bool accepted = false;
            const bool ioSucceeded = result && result->blocklistOk && result->parseOk && result->wordsOk && result->bigramsOk;
            if (result && result->epoch == _memoryReloadEpoch) {
                _learningBlocklistReady = result->blocklistOk;
                if (result->blocklistOk) _learningBlockedText.swap(result->blocked);
                bool parse = result->parseOk && (!result->parseTouched || _engine.AdoptMemorySnapshot(result->parse));
                bool words = result->wordsOk && (!result->wordsTouched || _lexicon.AdoptUserWordsMemorySnapshot(result->words));
                bool bigrams = result->bigramsOk && (!result->bigramsTouched || _lexicon.AdoptUserBigramsMemorySnapshot(result->bigrams));
                accepted = result->blocklistOk && parse && words && bigrams;
                if (accepted && result->reload) {
                    _memoryReloadPending = false;
                    _learningStorageReady = true;
                }
            }
            if (accepted || ioSucceeded) { _memoryIo->failures = 0; _memoryIo->retryAt = 0; }
            else {
                _memoryIo->failures = (std::min)(_memoryIo->failures + 1, 5u);
                _memoryIo->retryAt = GetTickCount64() + (std::min)(30000u, 1000u << _memoryIo->failures);
            }
        }
        if (!startNewWork) return;
        const bool pending = (!_learnPath.empty() && _engine.PendingLearn()) ||
            (!_userWordsPath.empty() && _lexicon.PendingUserWords()) ||
            (!_userBigramsPath.empty() && _lexicon.PendingUserBigrams());
        if (!pending && !_memoryReloadPending) return;
        if (!_memoryIo) _memoryIo = new MemoryIoState;
        const auto now = GetTickCount64();
        if (_memoryIo->retryAt > now) {
            _candWin.ScheduleIdleFlush(static_cast<unsigned>((std::min)(30000ULL, _memoryIo->retryAt - now)));
            return;
        }
        auto batch = std::make_unique<MemoryIoState::Batch>();
        batch->parse = _engine.MemorySnapshot();
        batch->words = _lexicon.UserWordsMemorySnapshot();
        batch->bigrams = _lexicon.UserBigramsMemorySnapshot();
        batch->parsePath = _learnPath; batch->wordsPath = _userWordsPath; batch->bigramsPath = _userBigramsPath;
        batch->directory = _dataDir; batch->epoch = _memoryReloadEpoch; batch->reload = _memoryReloadPending;
        InterlockedIncrement(&g_cRefDll);
        try { _memoryIo->job = std::async(std::launch::async, &MemoryIoState::Run, std::move(batch)); }
        catch (...) { InterlockedDecrement(&g_cRefDll); throw; }
        _candWin.ScheduleIdleFlush(50);
    } catch (...) {
        TipLog(true, "[memory] background flush failed");
        if (startNewWork) _candWin.ScheduleIdleFlush(3000);
    }
}

void CTextService::_JoinLearningIo()
{
    // At most the in-flight batch plus one final batch for records queued while
    // it ran. Failed disk I/O stays pending; do not loop forever during unload.
    try {
        for (unsigned pass = 0; pass != 2; ++pass) {
            _FlushLearning();
            if (!_memoryIo || !_memoryIo->job.valid()) break;
            _memoryIo->job.wait();
        }
        _FlushLearning(false);
    } catch (...) { /* An optional memory failure must never escape destruction. */ }
    delete _memoryIo; _memoryIo = nullptr;
}

void CTextService::_QueueMemoryReload()
{
    ++_memoryReloadEpoch; // Never adopt a batch captured before clear/import/focus.
    _memoryReloadPending = true;
    _ClearCommitReceipt();
    _lastCommittedPy.clear();
    _stepCommittedText.clear();
    _stepCommittedPy.clear();
    _stepExplicitSelection = false;
    _stepSegments = 0;
    // Do not join text from opposite sides of a clear/import/focus boundary.
    _stepLearningAllowed = _compose.empty();
}

bool CTextService::_RefreshLearningBlocklist()
{
    if (_dataDir.empty()) return true;
    const std::wstring path = _dataDir + L"tip_csc_block.tsv";
    WIN32_FILE_ATTRIBUTE_DATA attributes = {};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attributes)) {
        if (GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND) {
            _learningBlockedText.clear();
            _learningBlocklistReady = true;
            return true;
        }
        _learningBlocklistReady = false;
        return false;
    }
    if (attributes.nFileSizeHigh || attributes.nFileSizeLow > 4 * 1024 * 1024) {
        _learningBlocklistReady = false;
        return false;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) { _learningBlocklistReady = false; return false; }
    std::unordered_set<std::string> next;
    std::string row;
    while (std::getline(file, row)) {
        if (row.size() > 65536) continue;
        const size_t delimiter = row.find('\t');
        if (delimiter != std::string::npos) row.resize(delimiter);
        if (!row.empty() && row.back() == '\r') row.pop_back();
        if (!row.empty()) next.insert(std::move(row));
    }
    if (file.bad()) { _learningBlocklistReady = false; return false; }
    _learningBlockedText.swap(next);
    _learningBlocklistReady = true;
    return true;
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
            _assocEnabled = false;
            _keyLog = cfg.keylog;
            py::SetCandPerPage(cfg.candPerPage);
            py::SetThemeMode((py::ThemeMode)cfg.theme);
            py::SetUIStyle((py::UIStyle)cfg.style);
            py::SetAnimEnabled(cfg.anim != 0);
            py::SetAnimPreset((py::AnimPreset)cfg.animPreset);
            py::SetFontSize(cfg.fontSize);
            py::SetCandLayoutDir((py::CandLayoutDir)cfg.layoutDir);
            _smartPunct = cfg.smartPunct;
            _candWin.ApplyCornerPreference();
        }
    }
}

// ---------------- 按键 ----------------
STDMETHODIMP CTextService::OnTestKeyDown(ITfContext* pic, WPARAM wParam,
                                         LPARAM lParam, BOOL* pfEaten)
{
    if (pfEaten == nullptr) return E_INVALIDARG;
    __try {
        return _OnTestKeyDownBody(pic, wParam, lParam, pfEaten);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *pfEaten = FALSE;
        TipLog(true, "[guard] OnTestKeyDown 捕获异常，放行按键 wParam=0x%X", (unsigned)wParam);
        return S_OK;
    }
}

HRESULT CTextService::_OnTestKeyDownBody(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten)
{
    _shortcutKeys.Note(wParam,true);
    _ObserveRollbackKey(pic,wParam,lParam);
    if(_ClipboardWantsKey(wParam)){_ShiftNote(wParam);*pfEaten=TRUE;return S_OK;} // 剪贴板面板/热键
    if(_shortcutKeys.Bypass(wParam,lParam,_HasCtrlOrAltDown())){_ShiftNote(wParam);*pfEaten=FALSE;return S_OK;}
    if(!_PrepareInputContext(pic)){*pfEaten=FALSE;return S_OK;}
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
            else if (wParam == VK_BACK || wParam == VK_DELETE || wParam == VK_HOME || wParam == VK_END || wParam == VK_ESCAPE || wParam == VK_SPACE || wParam == VK_RETURN) eat = true;
            else if (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP || wParam == VK_DOWN) eat = true;
            else if (wParam == VK_PRIOR || wParam == VK_NEXT) eat = true;
        } else {
            // 常规输入中途：
            if (_IsAlphaVk(wParam)) eat = true;
            else if (wParam == VK_BACK || wParam == VK_DELETE || wParam == VK_HOME || wParam == VK_END || wParam == VK_ESCAPE || wParam == VK_SPACE || wParam == VK_RETURN) eat = true;
            else if (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_UP || wParam == VK_DOWN) eat = true;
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
        else if (wParam == VK_BACK && !shift && _smartPunct) eat = _HandlePairedBackspace(pic,false);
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
                                     LPARAM lParam, BOOL* pfEaten)
{
    _shortcutKeys.Note(wParam,true);
    _ObserveRollbackKey(pic,wParam,lParam);
    if(!_clip.empty()||_ClipboardWantsKey(wParam)){
        // 剪贴板面板：命中则吞键；未命中时面板已关闭，按键继续走正常流程
        if(_PrepareInputContext(pic)&&_HandleClipboardKey(pic,wParam)){_ShiftNote(wParam);*pfEaten=TRUE;return S_OK;}
    }
    if(_shortcutKeys.Bypass(wParam,lParam,_HasCtrlOrAltDown())){_ShiftNote(wParam);*pfEaten=FALSE;return S_OK;}
    if(!_PrepareInputContext(pic)){*pfEaten=FALSE;return S_OK;}
    TipCrumb("key vk=0x%04X compose='%s' en=%d", (unsigned)wParam,
             _compose.size() > 60 ? _compose.substr(0, 60).c_str() : _compose.c_str(),
             _enMode ? 1 : 0);
    _CheckConfigReload();
    _KeyLog("keydown", wParam);
    _ShiftNote(wParam);        // 新版记事本只走 OnKeyDown：记账必须在这里也做一份
    if (pic == nullptr || _HasCtrlOrAltDown()) return S_OK;
    // A new key supersedes any queued mouse edit; its immutable snapshot may no longer write.
    if (_pendingCommitId) { ++_stateEpoch; _pendingCommitId = 0; }

    // CapsLock 键处理（全面对齐微软拼音）：
    if (wParam == VK_CAPITAL) {
        // 如果当前有正在键入的拼音，按 CapsLock 则将当前拼音以大写英文字符直接上屏
        if (!_compose.empty()) {
            std::wstring upper;
            for (char c : _compose) {
                upper += (wchar_t)toupper((unsigned char)c);
            }
            if (_CommitText(pic, upper)) {
                _ResetComposition();
                _lastCommittedPy.clear();
                _HideCandidatesWindow();
            }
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
            CommitSnapshot snapshot;
            snapshot.text = _assoc[0];
            snapshot.explicitSelection = true;
            snapshot.association = true;
            _RequestCandidateCommit(pic, snapshot, false);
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

    if(wParam==VK_BACK&&!shift&&_compose.empty()&&_smartPunct){
        *pfEaten=_HandlePairedBackspace(pic,true)?TRUE:FALSE;
        return S_OK;
    }

    if (_lexFailed) {                       // 直通模式：只放行按键、不出候选（候选窗给出提示）
        if (_IsAlphaVk(wParam)) _ShowLexFailedNotice(pic);
        return S_OK;
    }

    _SyncCompositionCaret(pic);

    if (_IsAlphaVk(wParam)) {
        const size_t cursor = _ComposeCaret();
        // 中英混输：组合进行中按 Shift（或开着大写锁定）键入的字母保留大写，
        // 例如 dakai + VSCode -> 候选「打开VSCode」。首字母仍按拼音小写进入组合，
        // 保持原有 Shift 短按切换与空组合行为不变。
        const bool upper = !_compose.empty() && ((shift == TRUE) != (_IsCapsLockOn() == TRUE));
        const char letter = upper ? (char)('A' + (wParam - 'A')) : _Lower(wParam);
        _compose.insert(cursor, 1, letter);
        _composeCursor = cursor + 1;
        LARGE_INTEGER t0, t1;
        QueryPerformanceCounter(&t0);
        _UpdateCandidates();
        QueryPerformanceCounter(&t1);
        _UpdateComposition(pic);                         // 光标处内联显示当前带隔音符拼音！
        if (TipDebugOn()) imeprivacy::WriteDiagnosticEvent(g_hInst,
            imeprivacy::DiagnosticEvent::Candidate, static_cast<std::uint64_t>(QpcMs(t0,t1)*1000.0));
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
            const size_t cursor = _ComposeCaret();
            _compose.insert(cursor, 1, appendChar);
            _composeCursor = cursor + 1;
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
            const size_t cursor = _ComposeCaret();
            _compose.insert(cursor, 1, '\'');
            _composeCursor = cursor + 1;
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

    // Resolve punctuation and an optional complete candidate in one edit lock.
    if (py::IsCnPunctVk(wParam, shift == TRUE)) {
        *pfEaten = _HandleSmartPunctuation(pic, wParam, shift == TRUE) ? TRUE : FALSE;
        return S_OK;
    }
    if (_compose.empty()) return S_OK;

    // User-selected contract: bare arrows select candidates. Shift+Left/Right
    // retains precise preedit editing, while Home/End still move its cursor.
    if (((wParam == VK_LEFT || wParam == VK_RIGHT) && shift) ||
        wParam == VK_HOME || wParam == VK_END) {
        const size_t cursor = _ComposeCaret();
        size_t next = cursor;
        if (wParam == VK_LEFT && next) --next;
        if (wParam == VK_RIGHT && next < _compose.size()) ++next;
        if (wParam == VK_HOME) next = 0;
        if (wParam == VK_END) next = _compose.size();
        if (next != cursor) {
            _composeCursor = next;
            ++_stateEpoch;
            _UpdateComposition(pic, true);
            _ShowCandidatesWindow(pic);
        }
        *pfEaten = TRUE;
        return S_OK;
    }
    const bool nextItemKey = wParam == VK_RIGHT || wParam == VK_DOWN;
    const bool prevItemKey = wParam == VK_LEFT || wParam == VK_UP;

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
        }
        *pfEaten = TRUE;
        return S_OK;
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
    if (wParam == VK_BACK || wParam == VK_DELETE) {
        const size_t cursor = _ComposeCaret();
        const bool back = wParam == VK_BACK;
        if ((back && !cursor) || (!back && cursor == _compose.size())) {
            *pfEaten = TRUE; return S_OK;
        }
        const size_t removed = back ? cursor - 1 : cursor;
        _compose.erase(removed, 1);
        _composeCursor = removed;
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
        imeprivacy::WriteDiagnosticEvent(g_hInst, imeprivacy::DiagnosticEvent::KeyDispatch);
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
        // Choosing another candidate with arrows/pages is an active correction,
        // even when Space confirms it. Only the untouched global first is weak.
        const int focused = _page * py::kCandPerPage + _sel;
        _CommitGlobal(pic, focused, focused != 0);
        *pfEaten = TRUE;
        return S_OK;
    }
    if (wParam == VK_RETURN) {
        // 回车：直接上屏原始字母并结束内联组合
        std::wstring w;
        for (size_t i = 0; i < _compose.size(); ++i) w += (wchar_t)_compose[i];
        if (_EndComposition(pic, w)) {
            _ResetComposition();
            _lastCommittedPy.clear();
            _HideCandidatesWindow();
        }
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
    wchar_t modPath[MAX_PATH] = { 0 };
    if (!GetModuleFileNameW(g_hInst, modPath, MAX_PATH)) return false;
    std::wstring p(modPath);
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
    // Compatibility entry point: no per-key logging, even if an old ini enables it.
    (void)phase;
    (void)vk;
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

    // Shift and the native taskbar button share the same transaction. A failed
    // composition commit must not change the mode or discard the pending input.
    if (_SetInputMode(!_compose.empty() ? true : !_enMode, pic))
        TipLog(true, "[mode] %s (shift tap %s)", _enMode ? "EN" : "CN", phase);
}

void CTextService::_InitInputModeIndicator()
{
    _RemoveInputModeIndicator();
    auto* item = new (std::nothrow) InputModeIndicator(this,
        [](void* owner, bool english, ITfContext* context) -> bool {
            auto* service = static_cast<CTextService*>(owner);
            service->AddRef(); // A shell notification may deactivate the TIP reentrantly.
            bool changed = false;
            try { changed = service->_SetInputMode(english, context); } catch (...) {}
            service->Release();
            return changed;
        }, _enMode);
    if (!item) return;
    _inputModeIndicator = item;
    const HRESULT hr = item->Attach(_pTIM, _tid);
    if (FAILED(hr)) {
        _RemoveInputModeIndicator();
        TipLog(true, "[mode] input indicator unavailable hr=0x%08X", (unsigned)hr);
    }
}

void CTextService::_RemoveInputModeIndicator()
{
    auto* item = _inputModeIndicator;
    _inputModeIndicator = nullptr;
    if (item) { item->Disconnect(); item->Release(); }
}

bool CTextService::_SetInputMode(bool english, ITfContext* context)
{
    if (_enMode == english) return true;
    if (!_compose.empty()) {
        if (!context || !_IsFocusedContext(context) || !IMECanEdit(context, _pTIM)) return false;
        ITfContext* owner = _compositionContext ? _compositionContext : _shownContext;
        if (owner && !SameContext(owner, context)) return false;
        const std::wstring raw(_compose.begin(), _compose.end());
        if (!_EndComposition(context, raw)) return false;
        _ResetComposition();
    } else {
        ++_stateEpoch;
        _pendingCommitId = 0; // A queued mouse commit cannot cross a mode switch.
    }
    _enMode = english;
    _ClearAssoc();
    _lastCommittedPy.clear();
    _HideCandidatesWindow();
    if (_inputModeIndicator) _inputModeIndicator->SetEnglish(_enMode);
    imeprivacy::WriteDiagnosticEvent(g_hInst, imeprivacy::DiagnosticEvent::Mode);
    return true;
}

STDMETHODIMP CTextService::OnTestKeyUp(ITfContext* pic, WPARAM wParam, LPARAM, BOOL* pfEaten)
{
    _shortcutKeys.Note(wParam,false);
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
    _shortcutKeys.Note(wParam,false);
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
    // Freeze the actual caret/selection under this read lock. Delayed mouse
    // commits compare it again so a same-document selection change cannot
    // redirect an old candidate into a new insertion position.
    if (_pService && SameContext(_pService->_shownContext, _pContext)) {
        TF_SELECTION selection = {};
        ULONG fetched = 0;
        if (SUCCEEDED(_pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &fetched)) &&
            fetched == 1 && selection.range) {
            if (_pService->_shownAnchor) _pService->_shownAnchor->Release();
            _pService->_shownAnchor = nullptr;
            selection.range->Clone(&_pService->_shownAnchor);
        }
        if (selection.range) selection.range->Release();
    }
    ITfContextView* pView = nullptr;
    if (SUCCEEDED(_pContext->GetActiveView(&pView)) && pView != nullptr) {
        auto tryRange = [&](ITfRange* pRange) -> bool {
            if (pRange == nullptr) return false;
            RECT rc = { 0, 0, 0, 0 };
            BOOL clipped = FALSE;
            if (SUCCEEDED(pView->GetTextExt(ec, pRange, &rc, &clipped)) &&
                IsPlausibleScreenCaretRect(rc)) {
                *_pOut = NormalizeCaretRect(rc);
                *_pOk = TRUE;
                return true;
            }
            return false;
        };

        bool found = false;
        // 优先从活动的 TSF 组合串取屏幕范围（100% 精准对齐微软拼音）
        if (_pService != nullptr && _pService->_pComposition != nullptr) {
            ITfRange* pCompRange = nullptr;
            if (SUCCEEDED(_pService->_pComposition->GetRange(&pCompRange)) && pCompRange != nullptr) {
                found = tryRange(pCompRange);
                pCompRange->Release();
            }
        }
        // 次选从当前选区取范围（组合串刚 SetText 尚未排版返回 TS_E_NOLAYOUT 或 {0,0,0,0} 时仍能稳住位置）
        if (!found) {
            TF_SELECTION sel;
            ZeroMemory(&sel, sizeof(sel));
            ULONG fetched = 0;
            if (SUCCEEDED(_pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel, &fetched)) &&
                fetched == 1 && sel.range != nullptr) {
                tryRange(sel.range);
                sel.range->Release();
            }
        }
        pView->Release();
    }
    return S_OK;
}

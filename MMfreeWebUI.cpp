// MMfreeWebUI.cpp - 极致轻量超清透明 WebUI 候选窗宿主程序
// 采用原生 Windows SDK + 微软官方 WebView2 架构，全高分屏 PerMonitorV2 刀锋级锐利渲染，背景透明合成，支持右键设置菜单与实时风格秒切
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <UIAutomation.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl/client.h>
#include <wrl/event.h>
#include <string>
#include <fstream>
#include <sstream>
#include <vector>
#include <queue>
#include <cmath>
#include <cwctype>
#include <unordered_map>
#include "candidate-placement.h"
#include "candidate-route.h"
#include "diagnostic-privacy.h"
#include "ClipboardHistory.h"
#include "build-version.h"
#include "settings-updates.h"
#include <dwmapi.h>

#include "webview2_sdk/build/native/include/WebView2.h"
#include "webview2_sdk/build/native/include/WebView2EnvironmentOptions.h"

using namespace Microsoft::WRL;

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "webview2_sdk/build/native/x64/WebView2LoaderStatic.lib")

static const wchar_t* kWndClass = L"MMfreeWebUICandClass";
static const wchar_t* kWndTitle = L"Mnemosyne 候选窗";

static void LogBoot(const char* fmt, ...) {
    static wchar_t logPath[MAX_PATH] = { 0 };
    static bool s_checkedCap = false;
    if (!logPath[0]) {
        wchar_t localApp[MAX_PATH] = { 0 };
        if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
            swprintf_s(logPath, L"%s\\MMfreeIME\\webui_boot.log", localApp);
        } else {
            wcscpy_s(logPath, L"webui_boot.log");
        }
    }
    const wchar_t* mode = L"a";
    if (!s_checkedCap) {
        s_checkedCap = true;
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(logPath, GetFileExInfoStandard, &fad) &&
            (fad.nFileSizeHigh > 0 || fad.nFileSizeLow > 64 * 1024)) {
            mode = L"w";
        }
    }
    FILE* fp = nullptr;
    if (_wfopen_s(&fp, logPath, mode) != 0 || !fp) return;
    va_list args;
    va_start(args, fmt);
    vfprintf(fp, fmt, args);
    va_end(args);
    fprintf(fp, "\n");
    fclose(fp);
}

static HWND g_hwnd = nullptr;
static ComPtr<ICoreWebView2Controller> g_controller = nullptr;
static ComPtr<ICoreWebView2Controller2> g_controller2 = nullptr;
static ComPtr<ICoreWebView2Controller3> g_controller3 = nullptr;
static ComPtr<ICoreWebView2> g_webview = nullptr;
#include "glass-desktop-capture.h"

static int g_caretX = 0;
static int g_caretY = 0;
static int g_caretTop = 0;
static int g_cssW = 420;
static int g_cssH = 52;
// Visible candidate offsets supplied by the HTML, in CSS pixels.
static int g_contentOffsetX = 14;
static int g_contentOffsetY = 0;
static RECT g_visibleBoundsCss = {};
static bool g_hasVisibleBounds = false;
static bool g_webReady = false;
static bool g_wv2Initializing = false;
static bool g_wv2InitFailed = false;
static ULONGLONG g_wv2LastAttempt = 0;
static int g_sentWorkW = 0;
static int g_sentWorkH = 0;
static constexpr UINT kMsgReinitWebView2 = WM_APP + 37;
static constexpr UINT kMsgEnsureTopmost = WM_APP + 38;
static constexpr UINT_PTR kThemeRevealTimer = 54397;
static constexpr UINT_PTR kTopmostGuardTimer = 54398;
static HWINEVENTHOOK g_fgEventHook = nullptr;
static HWINEVENTHOOK g_showEventHook = nullptr;
static bool g_topmostCheckPending = false;
static bool g_hostVisibleNotified = false;
static bool g_narrowVertical = false;
static bool g_narrowVerticalNotified = false;
static OccluderSidePref g_preferredOccSide = OccluderSidePref::None;
static int g_lastHorizCssW = 420;
static int g_lastHorizCssH = 52;
static RECT g_lastHorizVisibleBoundsCss = {};
static bool g_hasLastHorizVisibleBounds = false;
static int g_lastRenderedStyle = -1;
static bool g_pendingThemeReveal = false;
static int g_pendingRevealStyle = -1;
static std::vector<RECT> g_unbeatableOccluders;
static std::wstring g_pendingState = L"";
static std::wstring g_lastJsonState = L"";
static CandidateRouteState g_candidateRoute;
static void InitWebView2();
static void UpdatePosition(bool ensureShow = false);

static void ResetWebView2Objects()
{
    g_webReady = false;
    g_sentWorkW = 0;
    g_sentWorkH = 0;
    g_hostVisibleNotified = false;
    g_narrowVerticalNotified = false;
    g_lastRenderedStyle = -1;
    g_pendingThemeReveal = false;
    g_pendingRevealStyle = -1;
    g_webview.Reset();
    g_controller3.Reset();
    g_controller2.Reset();
    g_controller.Reset();
}

// 单源可见性派发：SetWindowPos(SWP_SHOWWINDOW) 不会触发 WM_SHOWWINDOW，必须由宿主统一去重派发
static void NotifyHostVisibility(bool visible, bool force = false)
{
    if (!g_webReady || !g_webview) {
        if (!visible) g_hostVisibleNotified = false;
        return;
    }
    if (!force && g_hostVisibleNotified == visible) return;
    g_hostVisibleNotified = visible;
    g_webview->ExecuteScript(
        visible
            ? L"window.dispatchEvent(new CustomEvent('ime-host-visibility',{detail:true}));"
            : L"window.dispatchEvent(new CustomEvent('ime-host-visibility',{detail:false}));",
        nullptr);
}

static void SetNarrowVerticalMode(bool enabled, bool pushToWeb = true)
{
    const bool changed = (g_narrowVertical != enabled);
    g_narrowVertical = enabled;
    if (!pushToWeb) return;
    if (g_webReady && g_webview && (changed || g_narrowVerticalNotified != enabled)) {
        g_narrowVerticalNotified = enabled;
        g_webview->ExecuteScript(
            enabled
                ? L"window.setIMENarrowVertical?.(true);"
                : L"window.setIMENarrowVertical?.(false);",
            nullptr);
    } else if (!g_webReady) {
        g_narrowVerticalNotified = false;
    }
}

static UINT s_uMsgPick = RegisterWindowMessageW(L"MMFREE_WEBUI_PICK_EVENT");
static UINT s_uMsgPage = RegisterWindowMessageW(L"MMFREE_WEBUI_PAGE_EVENT");
static UINT s_uMsgUndoLearning = RegisterWindowMessageW(L"MMFREE_MEMORY_UNDO");
static UINT s_uMsgReload = RegisterWindowMessageW(L"MMFREE_CONFIG_RELOAD");
static std::wstring GetExecutableDir();

// 获取当前显示器/窗口真实物理 DPI 缩放比例
static float GetDpiScale(HWND hwnd)
{
    HMODULE hUser = GetModuleHandleW(L"user32.dll");
    if (hUser) {
        if (hwnd && IsWindow(hwnd)) {
            typedef UINT (WINAPI *GetDpiForWindowFunc)(HWND);
            auto pGetDpi = (GetDpiForWindowFunc)GetProcAddress(hUser, "GetDpiForWindow");
            if (pGetDpi) {
                UINT dpi = pGetDpi(hwnd);
                if (dpi > 0) return (float)dpi / 96.0f;
            }
        }
        typedef UINT (WINAPI *GetDpiForSystemFunc)(void);
        auto pGetSysDpi = (GetDpiForSystemFunc)GetProcAddress(hUser, "GetDpiForSystem");
        if (pGetSysDpi) {
            UINT dpi = pGetSysDpi();
            if (dpi > 0) return (float)dpi / 96.0f;
        }
    }
    return 1.0f;
}

// Resolve the destination monitor before moving; the hidden HWND may still belong to the old screen.
static std::unordered_map<HMONITOR, float> g_monitorDpi;
static float GetTargetDpiScale(HMONITOR monitor)
{
    const auto cached = g_monitorDpi.find(monitor);
    if (cached != g_monitorDpi.end()) return cached->second;
    MONITORINFO info = {sizeof(info)};
    if (monitor && GetMonitorInfoW(monitor, &info)) {
        // GetDpiForWindow is defined for PMv2 callers. A hidden one-pixel
        // probe obtains the destination DPI before moving the candidate HWND.
        // Cache it until the display/settings notification; never create a
        // probe on each key or show/activate it.
        HWND probe = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
            L"STATIC", L"", WS_POPUP,
            info.rcMonitor.left + (info.rcMonitor.right-info.rcMonitor.left)/2,
            info.rcMonitor.top + (info.rcMonitor.bottom-info.rcMonitor.top)/2,
            1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (probe) {
            const float scale = GetDpiScale(probe);
            DestroyWindow(probe);
            if (scale >= .5f && scale <= 8.f) {
                g_monitorDpi[monitor] = scale;
                return scale;
            }
        }
    }
    return GetDpiScale(g_hwnd);
}

static bool GetWindowVisualRect(HWND w, RECT& out)
{
    if (SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_EXTENDED_FRAME_BOUNDS, &out, sizeof(out))) &&
        out.right > out.left && out.bottom > out.top) {
        return true;
    }
    return GetWindowRect(w, &out) != FALSE && out.right > out.left && out.bottom > out.top;
}

static bool IsWindowCloakedOrZeroAlpha(HWND w)
{
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0) {
        return true;
    }
    const LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    if (ex & WS_EX_LAYERED) {
        BYTE alpha = 255;
        DWORD flags = 0;
        if (GetLayeredWindowAttributes(w, nullptr, &alpha, &flags) && (flags & LWA_ALPHA) && alpha == 0) {
            return true;
        }
    }
    return false;
}

static bool RectsIntersect(const RECT& a, const RECT& b)
{
    return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
}

static bool SameRectList(const std::vector<RECT>& a, const std::vector<RECT>& b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (!EqualRect(&a[i], &b[i])) return false;
    }
    return true;
}

static bool GetCurrentCandidateBodyScreenRect(RECT& out)
{
    if (!g_hwnd || !IsWindow(g_hwnd)) return false;
    RECT wr = {};
    if (!GetWindowRect(g_hwnd, &wr)) return false;
    const int width = wr.right - wr.left;
    const int height = wr.bottom - wr.top;
    if (width <= 0 || height <= 0) return false;
    float scale = GetDpiScale(g_hwnd);
    if (scale < 0.5f) scale = 1.0f;
    int left = 0, top = 0, right = width, bottom = height;
    if (g_hasVisibleBounds) {
        left = (std::max)(0, (std::min)(width, (int)std::floor(g_visibleBoundsCss.left * scale)));
        top = (std::max)(0, (std::min)(height, (int)std::floor(g_visibleBoundsCss.top * scale)));
        right = (std::max)(left, (std::min)(width, (int)std::ceil(g_visibleBoundsCss.right * scale)));
        bottom = (std::max)(top, (std::min)(height, (int)std::ceil(g_visibleBoundsCss.bottom * scale)));
    } else {
        const int px = (std::min)(width / 2, (int)std::ceil(g_contentOffsetX * scale));
        const int py = (std::min)(height / 2, (int)std::ceil(g_contentOffsetY * scale));
        left = px;
        top = py;
        right = (std::max)(left, width - px);
        bottom = (std::max)(top, height - py);
    }
    out = { wr.left + left, wr.top + top, wr.left + right, wr.top + bottom };
    return out.right > out.left && out.bottom > out.top;
}

static bool QueryWindowBand(HWND w, DWORD& outBand)
{
    typedef BOOL (WINAPI *GetWindowBandFunc)(HWND, DWORD*);
    static GetWindowBandFunc pGetWindowBand = []() -> GetWindowBandFunc {
        HMODULE hUser = GetModuleHandleW(L"user32.dll");
        return hUser ? reinterpret_cast<GetWindowBandFunc>(GetProcAddress(hUser, "GetWindowBand")) : nullptr;
    }();
    if (!pGetWindowBand || !w) return false;
    DWORD band = 0;
    if (!pGetWindowBand(w, &band)) return false;
    outBand = band;
    return true;
}

static bool RectContainsRect(const RECT& outer, const RECT& inner)
{
    return outer.left <= inner.left && outer.top <= inner.top &&
           outer.right >= inner.right && outer.bottom >= inner.bottom;
}

struct UiaCardCacheEntry {
    ULONGLONG tickMs = 0;
    RECT work = {};
    bool hasRect = false;
    RECT cardRect = {};
};
static ComPtr<IUIAutomation> g_uia;
static bool g_uiaInitAttempted = false;
static std::unordered_map<HWND, UiaCardCacheEntry> g_uiaCardCache;

// 开始菜单等全屏透明高 ZBID 壳层（占工作区 >= 90%）通过惰性单例 UIA + 300ms 缓存提取内部真实可见卡片 RECT
static bool QueryFullscreenShellCardRect(HWND w, const RECT& work, RECT& outCard)
{
    if (!w || !IsWindow(w)) return false;
    const int64_t workW = (std::max)(static_cast<int64_t>(0), static_cast<int64_t>(work.right) - work.left);
    const int64_t workH = (std::max)(static_cast<int64_t>(0), static_cast<int64_t>(work.bottom) - work.top);
    const int64_t workArea = workW * workH;
    if (workArea <= 0) return false;

    const ULONGLONG nowMs = GetTickCount64();
    const auto it = g_uiaCardCache.find(w);
    if (it != g_uiaCardCache.end() &&
        nowMs >= it->second.tickMs &&
        (nowMs - it->second.tickMs) < 300 &&
        EqualRect(&it->second.work, &work)) {
        if (it->second.hasRect) {
            outCard = it->second.cardRect;
            return true;
        }
        return false;
    }

    if (g_uiaCardCache.size() > 32) {
        g_uiaCardCache.clear();
    }

    UiaCardCacheEntry entry;
    entry.tickMs = nowMs;
    entry.work = work;
    entry.hasRect = false;

    if (!g_uiaInitAttempted) {
        g_uiaInitAttempted = true;
        static const CLSID kClsidCUIAutomation = { 0xff48dba4, 0x60ef, 0x4201, { 0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e } };
        static const IID kIidIUIAutomation = { 0x30cbe57d, 0xd9d0, 0x452a, { 0xab, 0x13, 0x7a, 0xc5, 0xac, 0x48, 0x25, 0xee } };
        CoCreateInstance(kClsidCUIAutomation, nullptr, CLSCTX_INPROC_SERVER, kIidIUIAutomation,
                         reinterpret_cast<void**>(g_uia.GetAddressOf()));
    }
    if (!g_uia) {
        g_uiaCardCache[w] = entry;
        return false;
    }

    LARGE_INTEGER freq = {}, startQpc = {};
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&startQpc);
    const LONGLONG budgetTicks = freq.QuadPart > 0 ? (freq.QuadPart / 100) : 0; // 10ms 硬预算
    const auto timedOut = [&]() -> bool {
        if (budgetTicks <= 0) return false;
        LARGE_INTEGER cur = {};
        QueryPerformanceCounter(&cur);
        return (cur.QuadPart - startQpc.QuadPart) >= budgetTicks;
    };

    ComPtr<IUIAutomationElement> root;
    ComPtr<IUIAutomationTreeWalker> walker;
    if (SUCCEEDED(g_uia->ElementFromHandle(w, &root)) && root &&
        SUCCEEDED(g_uia->get_ControlViewWalker(&walker)) && walker) {
        struct QueueNode {
            ComPtr<IUIAutomationElement> el;
            int depth;
        };
        std::queue<QueueNode> q;
        q.push({root, 0});
        int visited = 0;
        int64_t bestArea = 0;
        RECT bestRect = {};

        while (!q.empty() && visited < 48 && !timedOut()) {
            QueueNode cur = std::move(q.front());
            q.pop();
            if (cur.depth >= 4) continue;

            ComPtr<IUIAutomationElement> child;
            if (FAILED(walker->GetFirstChildElement(cur.el.Get(), &child))) continue;
            while (child && visited < 48 && !timedOut()) {
                ++visited;
                BOOL offscreen = FALSE;
                child->get_CurrentIsOffscreen(&offscreen);
                RECT rc = {};
                if (!offscreen && SUCCEEDED(child->get_CurrentBoundingRectangle(&rc)) &&
                    rc.right > rc.left && rc.bottom > rc.top) {
                    const int64_t iw = (int64_t)(std::min)(rc.right, work.right) - (int64_t)(std::max)(rc.left, work.left);
                    const int64_t ih = (int64_t)(std::min)(rc.bottom, work.bottom) - (int64_t)(std::max)(rc.top, work.top);
                    const int64_t area = (iw > 0 && ih > 0) ? (iw * ih) : 0;
                    // 仅接受占工作区面积 5%..85% 的真实可见子容器卡片
                    if (area * 20 >= workArea && area * 20 <= workArea * 17) {
                        if (area > bestArea) {
                            bestArea = area;
                            bestRect = rc;
                        }
                    } else if (area * 20 > workArea * 17 && cur.depth + 1 < 4) {
                        // 仍接近全屏的中间容器，继续下钻找内嵌卡片
                        q.push({child, cur.depth + 1});
                    }
                }
                ComPtr<IUIAutomationElement> next;
                if (FAILED(walker->GetNextSiblingElement(child.Get(), &next))) break;
                child = std::move(next);
            }
        }
        if (bestArea > 0) {
            entry.hasRect = true;
            entry.cardRect = bestRect;
        }
    }

    g_uiaCardCache[w] = entry;
    if (entry.hasRect) {
        outCard = entry.cardRect;
        return true;
    }
    return false;
}

static void AppendOccluderRect(std::vector<RECT>& outRects, const RECT& r)
{
    if (r.right - r.left < 16 || r.bottom - r.top < 16) return;
    for (const RECT& existing : outRects) {
        if (RectContainsRect(existing, r)) return;
    }
    outRects.erase(
        std::remove_if(outRects.begin(), outRects.end(),
                       [&](const RECT& existing) { return RectContainsRect(r, existing); }),
        outRects.end());
    if (outRects.size() < 8) {
        outRects.push_back(r);
    }
}

struct AboveWindowScan {
    bool hasSameBandAbove = false;
    bool hasHigherBandAbove = false;
    bool haveOurBand = false;
    std::vector<RECT> unbeatableRects;
};

// 全栈跨 ZBID 扫描：必须用 FindWindowExW 自顶向下遍历，因为 GW_HWNDPREV/EnumWindows 会静默跳过 Immersive ZBID 窗口
static AboveWindowScan ScanWindowsAboveCandidate(const RECT& bodyRegion, const RECT& work,
                                                 bool higherBandOnly, bool collectSameBandUnbeatable)
{
    AboveWindowScan res;
    if (!g_hwnd || !IsWindow(g_hwnd)) return res;

    DWORD ourBand = 1;
    res.haveOurBand = QueryWindowBand(g_hwnd, ourBand);
    const DWORD ownPid = GetCurrentProcessId();
    const int64_t workW = (std::max)(static_cast<int64_t>(0), static_cast<int64_t>(work.right) - work.left);
    const int64_t workH = (std::max)(static_cast<int64_t>(0), static_cast<int64_t>(work.bottom) - work.top);
    const int64_t workArea = workW * workH;

    HWND w = FindWindowExW(nullptr, nullptr, nullptr, nullptr);
    for (int guard = 0; w && guard < 512; ++guard, w = FindWindowExW(nullptr, w, nullptr, nullptr)) {
        if (w == g_hwnd) break;
        if (!IsWindowVisible(w) || IsIconic(w)) continue;
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        if (pid == ownPid) continue;
        if (IsWindowCloakedOrZeroAlpha(w)) continue;

        const LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
        const bool isClickThrough = (ex & WS_EX_TRANSPARENT) != 0;
        const bool isTopmost = (ex & WS_EX_TOPMOST) != 0;

        DWORD wBand = ourBand;
        const bool haveWBand = res.haveOurBand && QueryWindowBand(w, wBand);
        const bool isHigherBand = haveWBand ? (wBand != ourBand) : false;

        if (higherBandOnly && !isHigherBand) continue;

        RECT r = {};
        if (!GetWindowVisualRect(w, r)) continue;
        if (r.right - r.left < 16 || r.bottom - r.top < 16) continue;

        if (isHigherBand) {
            if (isClickThrough) continue;
            if (!RectsIntersect(r, work)) continue;
            RECT effectiveRect = r;
            const int64_t interArea = placement_detail::RectIntersectionArea(r, work);
            if (workArea > 0 && interArea * 10 >= workArea * 9) {
                RECT unwrapped = {};
                if (!QueryFullscreenShellCardRect(w, work, unwrapped)) {
                    // 真正的全屏纯透明/锁屏覆盖层，无法解包出内部卡片时忽略
                    continue;
                }
                effectiveRect = unwrapped;
            }
            if (RectsIntersect(effectiveRect, bodyRegion)) {
                res.hasHigherBandAbove = true;
            }
            AppendOccluderRect(res.unbeatableRects, effectiveRect);
        } else {
            // 同层 ZBID 窗口：若挡住候选主体则标记同层抢占，由 SetWindowPos(HWND_TOPMOST) 抢回置顶
            if (RectsIntersect(r, bodyRegion)) {
                res.hasSameBandAbove = true;
            }
            if (collectSameBandUnbeatable && !isClickThrough && isTopmost && RectsIntersect(r, work)) {
                AppendOccluderRect(res.unbeatableRects, r);
            }
        }
    }
    return res;
}

static bool IsClipboardJsonState(const std::wstring& json)
{
    return json.find(L"\"clipboard\":true") != std::wstring::npos;
}

static bool EvaluateNarrowVerticalNeed(const RECT& anchor, const RECT& work, float dpiScale,
                                       int curPhysW, int curPhysH, const RECT* curVisBounds,
                                       const std::vector<RECT>& occluders, bool isClipboard)
{
    if (isClipboard || occluders.empty()) return false;
    int horizW = curPhysW;
    int horizH = curPhysH;
    RECT horizVis = {};
    const RECT* horizVisPtr = curVisBounds;
    if (g_narrowVertical) {
        horizW = (int)std::ceil(g_lastHorizCssW * dpiScale);
        horizH = (int)std::ceil(g_lastHorizCssH * dpiScale);
        if (g_hasLastHorizVisibleBounds) {
            horizVis = {
                (LONG)std::floor(g_lastHorizVisibleBoundsCss.left * dpiScale),
                (LONG)std::floor(g_lastHorizVisibleBoundsCss.top * dpiScale),
                (LONG)std::ceil(g_lastHorizVisibleBoundsCss.right * dpiScale),
                (LONG)std::ceil(g_lastHorizVisibleBoundsCss.bottom * dpiScale)
            };
            horizVisPtr = &horizVis;
        } else {
            horizVisPtr = nullptr;
        }
    }
    return ShouldUseNarrowVerticalForOccluders(
        anchor, work, horizW, horizH,
        g_contentOffsetX, g_contentOffsetY, dpiScale,
        horizVisPtr, occluders.data(), occluders.size(),
        g_narrowVertical);
}

static void RefreshHighBandStateBeforeShow(const std::wstring& jsonState)
{
    if (!g_hwnd || !IsWindow(g_hwnd)) return;
    const POINT targetPoint = { g_caretX, g_caretY };
    const HMONITOR hm = MonitorFromPoint(targetPoint, MONITOR_DEFAULTTONEAREST);
    float dpiScale = GetTargetDpiScale(hm);
    if (dpiScale < 0.5f) dpiScale = 1.0f;
    MONITORINFO mi = { sizeof(mi) };
    RECT work = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    if (hm && GetMonitorInfoW(hm, &mi)) work = mi.rcWork;

    const AboveWindowScan preScan = ScanWindowsAboveCandidate(work, work, /*higherBandOnly=*/true, /*collectSameBandUnbeatable=*/false);
    g_unbeatableOccluders = preScan.unbeatableRects;
    if (g_unbeatableOccluders.empty()) {
        g_preferredOccSide = OccluderSidePref::None;
        g_narrowVertical = false;
        return;
    }

    const int physW = (int)std::ceil(g_cssW * dpiScale);
    const int physH = (int)std::ceil(g_cssH * dpiScale);
    const RECT anchor = { g_caretX, g_caretTop, g_caretX, g_caretY };
    RECT vis = {};
    if (g_hasVisibleBounds) {
        vis = {
            (LONG)std::floor(g_visibleBoundsCss.left * dpiScale),
            (LONG)std::floor(g_visibleBoundsCss.top * dpiScale),
            (LONG)std::ceil(g_visibleBoundsCss.right * dpiScale),
            (LONG)std::ceil(g_visibleBoundsCss.bottom * dpiScale)
        };
    }
    const bool wantNarrow = EvaluateNarrowVerticalNeed(
        anchor, work, dpiScale, physW, physH,
        g_hasVisibleBounds ? &vis : nullptr,
        g_unbeatableOccluders, IsClipboardJsonState(jsonState));
    g_narrowVertical = wantNarrow;
}

static void ShowCandidateWindow(bool forceVisibilityNotify = false)
{
    if (!g_hwnd) return;
    if (g_pendingThemeReveal) {
        KillTimer(g_hwnd, kThemeRevealTimer);
        g_pendingThemeReveal = false;
    }
    if (g_controller) g_controller->put_IsVisible(TRUE);
    UpdatePosition(true);
    SetTimer(g_hwnd, kTopmostGuardTimer, 80, nullptr);
    NotifyHostVisibility(true, forceVisibilityNotify);
}

static void HideCandidateWindow()
{
    if (!g_hwnd) return;
    KillTimer(g_hwnd, kTopmostGuardTimer);
    KillTimer(g_hwnd, kThemeRevealTimer);
    g_pendingThemeReveal = false;
    g_pendingRevealStyle = -1;
    g_topmostCheckPending = false;
    g_unbeatableOccluders.clear();
    g_preferredOccSide = OccluderSidePref::None;
    g_narrowVertical = false;
    g_narrowVerticalNotified = false;
    NotifyHostVisibility(false);
    ShowWindow(g_hwnd, SW_HIDE);
}

static void EnsureTopmostAndUnoccluded()
{
    g_topmostCheckPending = false;
    if (!g_hwnd || !g_candidateRoute.visible || !IsWindowVisible(g_hwnd)) return;

    RECT bodyRect = {};
    if (!GetCurrentCandidateBodyScreenRect(bodyRect)) return;

    const POINT targetPoint = { g_caretX, g_caretY };
    const HMONITOR hm = MonitorFromPoint(targetPoint, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { sizeof(mi) };
    RECT work = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    if (hm && GetMonitorInfoW(hm, &mi)) work = mi.rcWork;

    // 1. 全栈跨 ZBID 扫描：仅当存在同层（ZBID_DESKTOP）窗口挡住主体时才调用 SetWindowPos 抢顶，
    //    绝不对不可超越的高 ZBID 系统窗口（SearchHost/StartMenu 等）每 80ms 无效空刷 SetWindowPos。
    AboveWindowScan scan = ScanWindowsAboveCandidate(bodyRect, work, /*higherBandOnly=*/false, /*collectSameBandUnbeatable=*/false);
    if (scan.hasSameBandAbove) {
        SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        // 置顶后复查一次，收集仍压在上方的不可超越窗口（含高 Band 或降级无 GetWindowBand 时的顽固顶置窗）
        scan = ScanWindowsAboveCandidate(bodyRect, work, /*higherBandOnly=*/false, /*collectSameBandUnbeatable=*/!scan.haveOurBand);
    }

    // 2. 仅在不可超越高 ZBID 遮挡集合或窄缝竖排状态实际变化时调整，零抖动。
    const bool occChanged = !SameRectList(scan.unbeatableRects, g_unbeatableOccluders);
    if (occChanged) {
        g_unbeatableOccluders = std::move(scan.unbeatableRects);
        if (g_unbeatableOccluders.empty()) {
            g_preferredOccSide = OccluderSidePref::None;
        }
    }

    float dpiScale = GetTargetDpiScale(hm);
    if (dpiScale < 0.5f) dpiScale = 1.0f;
    const int physW = (int)std::ceil(g_cssW * dpiScale);
    const int physH = (int)std::ceil(g_cssH * dpiScale);
    const RECT anchor = { g_caretX, g_caretTop, g_caretX, g_caretY };
    RECT vis = {};
    if (g_hasVisibleBounds) {
        vis = {
            (LONG)std::floor(g_visibleBoundsCss.left * dpiScale),
            (LONG)std::floor(g_visibleBoundsCss.top * dpiScale),
            (LONG)std::ceil(g_visibleBoundsCss.right * dpiScale),
            (LONG)std::ceil(g_visibleBoundsCss.bottom * dpiScale)
        };
    }
    const bool wantNarrow = EvaluateNarrowVerticalNeed(
        anchor, work, dpiScale, physW, physH,
        g_hasVisibleBounds ? &vis : nullptr,
        g_unbeatableOccluders, IsClipboardJsonState(g_lastJsonState));
    const bool narrowChanged = (wantNarrow != g_narrowVertical);
    if (narrowChanged) {
        SetNarrowVerticalMode(wantNarrow, true);
    }

    if (occChanged || narrowChanged) {
        UpdatePosition(false);
    }
}

static void CALLBACK CandidateWinEventProc(HWINEVENTHOOK, DWORD, HWND hwnd, LONG idObject, LONG idChild, DWORD, DWORD)
{
    if (!g_hwnd || !g_candidateRoute.visible || !IsWindowVisible(g_hwnd)) return;
    if (idObject != OBJID_WINDOW || idChild != CHILDID_SELF || !hwnd || hwnd == g_hwnd) return;
    if (!g_topmostCheckPending) {
        g_topmostCheckPending = true;
        PostMessageW(g_hwnd, kMsgEnsureTopmost, 0, 0);
    }
}

static void UpdatePosition(bool ensureShow)
{
    if (g_hwnd == nullptr) return;

    static bool updating = false;
    if (updating) return;
    struct UpdateGuard { bool& flag; UpdateGuard(bool& v):flag(v){flag=true;} ~UpdateGuard(){flag=false;} } guard(updating);
    POINT targetPoint = {g_caretX,g_caretY};
    const HMONITOR targetMonitor = MonitorFromPoint(targetPoint, MONITOR_DEFAULTTONEAREST);
    float dpiScale = GetTargetDpiScale(targetMonitor);
    if (dpiScale < 0.5f) dpiScale = 1.0f;

    // 网页上报的是 CSS 逻辑像素，Win32 窗口位置与尺寸在 PerMonitorV2 下必须按物理像素精确定位
    int physicalW = (int)std::ceil(g_cssW * dpiScale);
    int physicalH = (int)std::ceil(g_cssH * dpiScale);

    // 获取当前光标所在的显示器工作区
    HMONITOR hm = targetMonitor;
    MONITORINFO mi = { sizeof(mi) };
    RECT work = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    if (hm && GetMonitorInfoW(hm, &mi)) {
        work = mi.rcWork;
    }

    // Layout constraints belong to the destination work area, never the current
    // candidate HWND viewport (which shrinks/grows in response to DOM layout).
    if (g_webReady && g_webview) {
        const int logicalW=(int)std::floor((work.right-work.left)/dpiScale);
        const int logicalH=(int)std::floor((work.bottom-work.top)/dpiScale);
        if(logicalW!=g_sentWorkW || logicalH!=g_sentWorkH){
            g_sentWorkW=logicalW;g_sentWorkH=logicalH;
            const std::wstring script=L"window.setIMEWorkArea?.("+std::to_wstring(logicalW)+L","+std::to_wstring(logicalH)+L");";
            g_webview->ExecuteScript(script.c_str(),nullptr);
        }
    }

    RECT anchor = {g_caretX, g_caretTop, g_caretX, g_caretY};
    RECT visibleBounds = {};
    if (g_hasVisibleBounds) {
        visibleBounds = {(LONG)std::floor(g_visibleBoundsCss.left * dpiScale),
                         (LONG)std::floor(g_visibleBoundsCss.top * dpiScale),
                         (LONG)std::ceil(g_visibleBoundsCss.right * dpiScale),
                         (LONG)std::ceil(g_visibleBoundsCss.bottom * dpiScale)};
    }

    // 关键：在首次 SetWindowPos(..., SWP_SHOWWINDOW) 之前先做高 ZBID 预扫描，首次弹出即落避让位、零闪跳
    bool haveOurBand = false;
    if (ensureShow || IsWindowVisible(g_hwnd)) {
        const AboveWindowScan preScan = ScanWindowsAboveCandidate(work, work, /*higherBandOnly=*/true, /*collectSameBandUnbeatable=*/false);
        haveOurBand = preScan.haveOurBand;
        if (!SameRectList(preScan.unbeatableRects, g_unbeatableOccluders)) {
            g_unbeatableOccluders = preScan.unbeatableRects;
            if (g_unbeatableOccluders.empty()) {
                g_preferredOccSide = OccluderSidePref::None;
            }
        }
        const bool wantNarrow = EvaluateNarrowVerticalNeed(
            anchor, work, dpiScale, physicalW, physicalH,
            g_hasVisibleBounds ? &visibleBounds : nullptr,
            g_unbeatableOccluders, IsClipboardJsonState(g_lastJsonState));
        if (wantNarrow != g_narrowVertical) {
            SetNarrowVerticalMode(wantNarrow, true);
        }
    }

    OccluderSidePref chosenSide = OccluderSidePref::None;
    POINT placement = PlaceCandidateWindow(anchor, work, physicalW, physicalH,
                                            g_contentOffsetX, g_contentOffsetY, dpiScale,
                                            g_hasVisibleBounds ? &visibleBounds : nullptr,
                                            g_unbeatableOccluders.empty() ? nullptr : g_unbeatableOccluders.data(),
                                            g_unbeatableOccluders.size(),
                                            g_preferredOccSide, &chosenSide);
    if (!g_unbeatableOccluders.empty() && chosenSide != OccluderSidePref::None) {
        g_preferredOccSide = chosenSide;
    }
    int x = placement.x, y = placement.y;

    const UINT swpFlags = SWP_NOACTIVATE | SWP_NOOWNERZORDER | (ensureShow ? SWP_SHOWWINDOW : 0);
    if (g_controller3) g_controller3->put_RasterizationScale(dpiScale);
    SetWindowPos(g_hwnd, HWND_TOPMOST, x, y, physicalW, physicalH, swpFlags);

    // 仅在缺失 GetWindowBand 的老系统兜底复查一次，正常 Win10/11 首次已一步到位
    if ((ensureShow || IsWindowVisible(g_hwnd)) && !haveOurBand) {
        const AboveWindowScan postScan = ScanWindowsAboveCandidate(work, work, /*higherBandOnly=*/false, /*collectSameBandUnbeatable=*/true);
        if (!SameRectList(postScan.unbeatableRects, g_unbeatableOccluders)) {
            g_unbeatableOccluders = postScan.unbeatableRects;
            if (!g_unbeatableOccluders.empty()) {
                OccluderSidePref adjSide = OccluderSidePref::None;
                POINT adjusted = PlaceCandidateWindow(
                    anchor, work, physicalW, physicalH,
                    g_contentOffsetX, g_contentOffsetY, dpiScale,
                    g_hasVisibleBounds ? &visibleBounds : nullptr,
                    g_unbeatableOccluders.data(), g_unbeatableOccluders.size(),
                    g_preferredOccSide, &adjSide);
                if (adjSide != OccluderSidePref::None) g_preferredOccSide = adjSide;
                if (adjusted.x != x || adjusted.y != y) {
                    x = adjusted.x;
                    y = adjusted.y;
                    SetWindowPos(g_hwnd, HWND_TOPMOST, x, y, physicalW, physicalH, swpFlags);
                }
            }
        }
    }

    if (g_controller) {
        RECT bounds = { 0, 0, physicalW, physicalH };
        g_controller->put_Bounds(bounds);
    }
    if (g_controller3) {
        g_controller3->put_RasterizationScale(dpiScale);
    }
    if (imeprivacy::DiagnosticsEnabled()) {
        LogBoot("UpdatePosition: cssW=%d, cssH=%d, physW=%d, physH=%d, x=%d, y=%d, narrow=%d, occ=%zu",
                g_cssW, g_cssH, physicalW, physicalH, x, y, g_narrowVertical ? 1 : 0, g_unbeatableOccluders.size());
    }
}

static void SaveConfigValue(const std::string& key, const std::string& val)
{
    auto writeIniAtomic = [&](const std::wstring& path) {
        std::ifstream fin(path);
        std::vector<std::string> lines;
        bool found = false;
        if (fin.is_open()) {
            std::string line;
            while (std::getline(fin, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.rfind(key + "=", 0) == 0) {
                    lines.push_back(key + "=" + val);
                    found = true;
                } else {
                    lines.push_back(line);
                }
            }
            fin.close();
        }
        if (!found) lines.push_back(key + "=" + val);
        const std::wstring tmpPath = path + L".tmp";
        std::ofstream fout(tmpPath, std::ios::trunc);
        if (!fout.is_open()) return;
        for (const auto& l : lines) fout << l << "\n";
        fout.flush();
        const bool ok = fout.good();
        fout.close();
        if (ok) {
            if (!MoveFileExW(tmpPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                DeleteFileW(tmpPath.c_str());
            }
        } else {
            DeleteFileW(tmpPath.c_str());
        }
    };

    wchar_t localApp[MAX_PATH] = { 0 };
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
        std::wstring dir = std::wstring(localApp) + L"\\MMfreeIME";
        CreateDirectoryW(dir.c_str(), nullptr);
        writeIniAtomic(dir + L"\\tip_config.ini");
    } else {
        writeIniAtomic(L"tip_config.ini");
    }
}

static int ReadCurrentConfigInt(const std::string& key, int defaultVal)
{
    wchar_t localApp[MAX_PATH] = { 0 };
    std::wstring iniPath = L"tip_config.ini";
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
        iniPath = std::wstring(localApp) + L"\\MMfreeIME\\tip_config.ini";
    }
    std::ifstream fin(iniPath);
    if (!fin.is_open()) fin.open("tip_config.ini");
    if (fin.is_open()) {
        std::string line;
        while (std::getline(fin, line)) {
            if (line.rfind(key + "=", 0) == 0) {
                return std::atoi(line.substr(key.size() + 1).c_str());
            }
        }
    }
    return defaultVal;
}

static std::wstring UIConfigScript(){return L"window.setIMEConfig&&window.setIMEConfig({slide:"+std::to_wstring(ReadCurrentConfigInt("ui_slide",-1))+L",dynamic:"+std::to_wstring(ReadCurrentConfigInt("ui_dynamic",-1))+L",pageFx:"+std::to_wstring(ReadCurrentConfigInt("ui_page",-1))+L"});";}
static bool IsRetainedStyleId(int id) {
    switch (id) {
    case 35: case 8: case 10: case 11: case 17: case 18: case 19:
    case 25: case 26: case 28: case 29: case 30: case 31: case 32: case 33: case 34:
        return true;
    default:
        return false;
    }
}
// The saved choice is authoritative: already-open applications can still host an older TSF DLL.
static std::wstring ApplySavedPresetScript() {
    const int font=ReadCurrentConfigInt("font_size",14);
    const int uiTheme=ReadCurrentConfigInt("ui_theme",0)==1?1:0;
    const std::wstring baseScript=
        L"window.__lastState.fontSize="+std::to_wstring(font>=14&&font<=36?font:14)+L";"+
        L"window.__lastState.uiTheme="+std::to_wstring(uiTheme)+L";";
    const int id=ReadCurrentConfigInt("style",-1);
    if (IsRetainedStyleId(id)) {
        return baseScript+L"window.__lastState.style="+std::to_wstring(id)+L";";
    }
    return baseScript;
}
static std::uint32_t JsonUnsigned(const std::wstring& json, const wchar_t* name) {
    const std::wstring token = L"\"" + std::wstring(name) + L"\"";
    size_t pos = json.find(token);
    if (pos == std::wstring::npos) return 0;
    pos += token.size();
    while (pos < json.size() && iswspace(json[pos])) ++pos;
    if (pos == json.size() || json[pos++] != L':') return 0;
    while (pos < json.size() && iswspace(json[pos])) ++pos;
    std::uint64_t value = 0;
    const size_t first = pos;
    while (pos < json.size() && json[pos] >= L'0' && json[pos] <= L'9') {
        value = value * 10 + (json[pos++] - L'0');
        if (value > UINT32_MAX) return 0;
    }
    if (pos == first) return 0;
    while (pos < json.size() && iswspace(json[pos])) ++pos;
    if (pos < json.size() && json[pos] != L',' && json[pos] != L'}') return 0;
    return static_cast<std::uint32_t>(value);
}
static int JsonInt(const std::wstring& json, const wchar_t* name, int fallback) {
    const std::wstring token = L"\"" + std::wstring(name) + L"\"";
    size_t pos = json.find(token);
    if (pos == std::wstring::npos) return fallback;
    pos += token.size();
    while (pos < json.size() && iswspace(json[pos])) ++pos;
    if (pos == json.size() || json[pos++] != L':') return fallback;
    while (pos < json.size() && iswspace(json[pos])) ++pos;
    bool neg = false;
    if (pos < json.size() && json[pos] == L'-') { neg = true; ++pos; }
    std::int64_t value = 0;
    const size_t first = pos;
    while (pos < json.size() && json[pos] >= L'0' && json[pos] <= L'9') {
        value = value * 10 + (json[pos++] - L'0');
        if (value > INT32_MAX) return fallback;
    }
    if (pos == first) return fallback;
    while (pos < json.size() && iswspace(json[pos])) ++pos;
    if (pos < json.size() && json[pos] != L',' && json[pos] != L'}') return fallback;
    return static_cast<int>(neg ? -value : value);
}

static int ResolveEffectiveStyle(const std::wstring& json) {
    const int saved = ReadCurrentConfigInt("style", -1);
    if (IsRetainedStyleId(saved)) {
        return saved;
    }
    const int fromJson = JsonInt(json, L"style", -1);
    if (fromJson < 0) return -1;
    // 与 approved-bridge.js normalizeStyle() 保持 100% 一致：旧配置/旧 DLL 发来的已下线皮肤 ID 统一归一化为 35
    return IsRetainedStyleId(fromJson) ? fromJson : 35;
}

static std::wstring CandidateStateScript(const std::wstring& json) {
    g_narrowVerticalNotified = g_narrowVertical;
    return UIConfigScript() + L"window.__lastState = " + json + L";" +
           L"window.__lastState.hostRoute=" + std::to_wstring(g_candidateRoute.epoch) + L";" +
           L"window.__lastState.narrowVertical=" + std::wstring(g_narrowVertical ? L"true" : L"false") + L";" +
           ApplySavedPresetScript() + L"window.updateState(window.__lastState);";
}
static void RouteCandidateEvent(const std::wstring& msg, UINT event, WPARAM argument) {
    const auto session = JsonUnsigned(msg, L"session");
    const auto epoch = JsonUnsigned(msg, L"hostRoute");
    const HWND target = reinterpret_cast<HWND>(g_candidateRoute.owner);
    if (!g_candidateRoute.Accept(session, epoch) || !IsWindow(target) || !IsWindowVisible(g_hwnd)) return;
    PostMessageW(target, event, argument, static_cast<LPARAM>(session));
}
static void OnWebMessageReceived(PCWSTR message)
{
    if (message == nullptr) return;
    std::wstring msg = message;

    if (msg.find(L"\"action\":\"glassCapture\"") != std::wstring::npos) {
        SetGlassCapture(msg.find(L"\"enabled\":true") != std::wstring::npos);
    } else if (msg.find(L"\"action\":\"glassFrameReady\"") != std::wstring::npos) {
        g_glassBusy=false;
    } else if (msg.find(L"\"action\":\"saveModule\"") != std::wstring::npos) {
        const char* keys[]={"ui_slide","ui_dynamic","ui_page"};
        for(int i=0;i<3;i++){std::wstring token=L"\""+std::wstring(keys[i],keys[i]+strlen(keys[i]))+L"\":";size_t pos=msg.find(token);if(pos!=std::wstring::npos){int value=_wtoi(msg.c_str()+pos+token.size());if(value>=-1&&value<32)SaveConfigValue(keys[i],std::to_string(value));}}
        PostMessageW(HWND_BROADCAST,s_uMsgReload,0,0);
    } else if (msg.find(L"\"action\":\"pageRequested\"") != std::wstring::npos) {
        const size_t pos=msg.find(L"\"delta\":");
        if(pos!=std::wstring::npos){const int delta=_wtoi(msg.c_str()+pos+8);if(delta==-1||delta==1)RouteCandidateEvent(msg,s_uMsgPage,(WPARAM)(INT_PTR)delta);}
    } else if (msg.find(L"\"action\":\"undoLearning\"") != std::wstring::npos) {
        const auto token = JsonUnsigned(msg, L"undoToken");
        if (token && token == JsonUnsigned(g_lastJsonState, L"undoToken"))
            RouteCandidateEvent(msg, s_uMsgUndoLearning, static_cast<WPARAM>(token));
    } else if (msg.find(L"\"action\":\"pick\"") != std::wstring::npos) {
        size_t idxPos = msg.find(L"\"index\":");
        if (idxPos != std::wstring::npos) {
            int picked = _wtoi(msg.c_str() + idxPos + 8);
            if (picked >= 0 && picked < 9) RouteCandidateEvent(msg, s_uMsgPick, (WPARAM)picked);
            // TSF hides or refreshes the candidates only after a successful edit.
        }
    } else if (msg.find(L"\"action\":\"resize\"") != std::wstring::npos) {
        const auto epoch = JsonUnsigned(msg, L"hostRoute");
        if (g_candidateRoute.visible) {
            if (epoch != g_candidateRoute.epoch) return;
            if (g_candidateRoute.owner && g_candidateRoute.session &&
                !g_candidateRoute.Accept(JsonUnsigned(msg, L"session"), epoch)) return;
        } else if (epoch) {
            return; // A late measurement cannot revive a hidden/previous owner.
        }
        if (msg.find(L"\"visible\":false") != std::wstring::npos) {
            HideCandidateWindow();
            return;
        }
        const size_t ox = msg.find(L"\"contentOffsetX\":");
        const size_t oy = msg.find(L"\"contentOffsetY\":");
        const int offsetX = ox != std::wstring::npos ? _wtoi(msg.c_str() + ox + 17) : 14;
        const int offsetY = oy != std::wstring::npos ? _wtoi(msg.c_str() + oy + 17) : 0;
        if (offsetX >= 0 && offsetX <= 128) g_contentOffsetX = offsetX;
        if (offsetY >= 0 && offsetY <= 128) g_contentOffsetY = offsetY;
        size_t wPos = msg.find(L"\"width\":");
        size_t hPos = msg.find(L"\"height\":");
        if (wPos != std::wstring::npos && hPos != std::wstring::npos) {
            int nw = _wtoi(msg.c_str() + wPos + 8);
            int nh = _wtoi(msg.c_str() + hPos + 9);
            if (imeprivacy::DiagnosticsEnabled()) {
                LogBoot("OnWebMessageReceived resize: nw=%d, nh=%d, oldW=%d, oldH=%d", nw, nh, g_cssW, g_cssH);
            }
            if (nw > 0 && nw <= 1600) g_cssW = nw;
            if (nh > 0 && nh <= 1000) g_cssH = nh;
            g_hasVisibleBounds = false; // Old pages keep the symmetric-padding fallback.
            const wchar_t* names[] = {L"visibleLeft", L"visibleTop", L"visibleRight", L"visibleBottom"};
            bool complete = true;
            LONG edges[4] = {};
            for (int i = 0; i < 4; ++i) {
                if (msg.find(L"\"" + std::wstring(names[i]) + L"\"") == std::wstring::npos) complete = false;
                edges[i] = static_cast<LONG>(JsonUnsigned(msg, names[i]));
            }
            if (complete && nw > 0 && nw <= 1600 && nh > 0 && nh <= 1000 &&
                edges[0] >= 0 && edges[1] >= 0 && edges[2] > edges[0] && edges[3] > edges[1] &&
                edges[2] <= nw && edges[3] <= nh) {
                g_visibleBoundsCss = {edges[0], edges[1], edges[2], edges[3]};
                g_hasVisibleBounds = true;
            }
            if (!g_narrowVertical) {
                g_lastHorizCssW = g_cssW;
                g_lastHorizCssH = g_cssH;
                g_lastHorizVisibleBoundsCss = g_visibleBoundsCss;
                g_hasLastHorizVisibleBounds = g_hasVisibleBounds;
            }
            const int reportedStyle = JsonInt(msg, L"style", -1);
            if (reportedStyle >= 0) {
                g_lastRenderedStyle = reportedStyle;
            }
            if (g_pendingThemeReveal) {
                if (g_candidateRoute.visible &&
                    (reportedStyle < 0 || g_pendingRevealStyle < 0 || reportedStyle == g_pendingRevealStyle)) {
                    KillTimer(g_hwnd, kThemeRevealTimer);
                    g_pendingThemeReveal = false;
                    if (reportedStyle >= 0) g_lastRenderedStyle = reportedStyle;
                    else if (g_pendingRevealStyle >= 0) g_lastRenderedStyle = g_pendingRevealStyle;
                    ShowCandidateWindow();
                }
            } else {
                if (g_candidateRoute.visible) ShowCandidateWindow();
                else UpdatePosition(false);
            }
        }
    } else if (msg.find(L"\"action\":\"saveStyle\"") != std::wstring::npos) {
        size_t sPos = msg.find(L"\"style\":");
        if (sPos != std::wstring::npos) {
            int st = _wtoi(msg.c_str() + sPos + 8);
            SaveConfigValue("style", std::to_string(st));
            PostMessageW(HWND_BROADCAST, s_uMsgReload, 0, 0);
        }
    } else if (msg.find(L"\"action\":\"saveUiTheme\"") != std::wstring::npos) {
        const int ut = JsonInt(msg, L"uiTheme", 0) == 1 ? 1 : 0;
        SaveConfigValue("ui_theme", std::to_string(ut));
        PostMessageW(HWND_BROADCAST, s_uMsgReload, 0, 0);
    } else if (msg.find(L"\"action\":\"saveTheme\"") != std::wstring::npos) {
        size_t tPos = msg.find(L"\"theme\":");
        if (tPos != std::wstring::npos) {
            int th = _wtoi(msg.c_str() + tPos + 8);
            SaveConfigValue("theme", std::to_string(th));
            PostMessageW(HWND_BROADCAST, s_uMsgReload, 0, 0);
        }
    } else if (msg.find(L"\"action\":\"openSettings\"") != std::wstring::npos ||
               msg.find(L"\"action\":\"openMemoryManager\"") != std::wstring::npos) {
        // 优先查找与候选窗宿主同目录（如 C:\Program Files\NemesisIME），其次回退用户数据目录
        std::wstring dir = GetExecutableDir();
        std::wstring exe = dir + L"\\MMfreeSetup.exe";
        if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
            wchar_t localApp[MAX_PATH] = { 0 };
            if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
                dir = std::wstring(localApp) + L"\\MMfreeIME";
            }
            exe = dir + L"\\MMfreeSetup.exe";
            if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
                exe = dir + L"\\tip_settings.exe";
            }
        }
        const wchar_t* arguments = msg.find(L"\"action\":\"openMemoryManager\"") != std::wstring::npos ? L"/memory" : L"/settings";
        ShellExecuteW(nullptr, L"open", exe.c_str(), arguments, nullptr, SW_SHOWNORMAL);
    } else if (msg.find(L"\"action\":\"openDataFolder\"") != std::wstring::npos) {
        wchar_t localApp[MAX_PATH] = { 0 };
        if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
            std::wstring dir = std::wstring(localApp) + L"\\MMfreeIME";
            ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    }
}

static constexpr UINT_PTR kAutoUpdateTimer = 54399;
static std::atomic<bool> g_bgUpdateChecking{ false };

static void TriggerSilentBackgroundUpdateCheck()
{
    wchar_t envDisable[8] = { 0 };
    if (GetEnvironmentVariableW(L"NEMESIS_DISABLE_AUTO_UPDATE", envDisable, 8) > 0 && envDisable[0] == L'1') return;
    bool expected = false;
    if (!g_bgUpdateChecking.compare_exchange_strong(expected, true)) return;

    std::wstring exeDir = GetExecutableDir();
    std::thread([exeDir]() {
        struct Guard { ~Guard() { g_bgUpdateChecking.store(false); } } guard;
        wchar_t localApp[MAX_PATH] = { 0 };
        if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) != S_OK) return;
        std::wstring dataDir = std::wstring(localApp) + L"\\MMfreeIME";
        CreateDirectoryW(dataDir.c_str(), nullptr);
        std::wstring iniPath = dataDir + L"\\tip_config.ini";

        DWORD err = 0;
        auto loaded = imesettings::update_detail::LoadEx(iniPath, err);
        if (!loaded.hasRepoKey) {
            mnemosyne::updates::Repository r;
            if (mnemosyne::updates::ParseRepository(MNEMOSYNE_DEFAULT_UPDATE_REPO, r)) {
                loaded.options.repository = r.Url();
            }
        }
        if (!loaded.hasAutoKey && !loaded.options.repository.empty()) {
            loaded.options.automatic = true;
        }
        if (!loaded.options.automatic || loaded.options.repository.empty()) return;

        const uint64_t now = imesettings::update_detail::Now();
        if (loaded.options.lastAttemptUnix && (now < loaded.options.lastAttemptUnix || now - loaded.options.lastAttemptUnix < 86400)) {
            return;
        }

        auto checkOpts = loaded.options;
        loaded.options.lastAttemptUnix = now;
        DWORD saveErr = 0;
        if (!imesettings::update_detail::Save(iniPath, loaded.options, saveErr)) return;

        auto res = mnemosyne::updates::Check(checkOpts, MNEMOSYNE_FILE_VERSION_STRING, false, now);
        if (res.status == mnemosyne::updates::Status::UpdateAvailable &&
            !res.downloadUrl.empty() &&
            res.version != checkOpts.skippedVersion) {
            std::wstring setupExe = exeDir + L"\\MMfreeSetup.exe";
            if (GetFileAttributesW(setupExe.c_str()) != INVALID_FILE_ATTRIBUTES) {
                std::wstring cmd = L"\"" + setupExe + L"\" /update-prompt";
                std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
                cmdBuf.push_back(L'\0');
                STARTUPINFOW si{ sizeof(si) };
                PROCESS_INFORMATION pi{};
                if (CreateProcessW(setupExe.c_str(), cmdBuf.data(), nullptr, nullptr, FALSE, 0, nullptr, exeDir.c_str(), &si, &pi)) {
                    CloseHandle(pi.hThread);
                    CloseHandle(pi.hProcess);
                    LogBoot("Silent background update check found %s -> launched update prompt.", res.version.c_str());
                }
            }
        }
    }).detach();
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_DESTROY || msg == WM_CLOSE || msg == WM_QUIT || msg == WM_NCDESTROY || msg == WM_ENDSESSION || msg == WM_QUERYENDSESSION) {
        LogBoot("WndProc termination msg: 0x%04X, wp: 0x%IX, lp: 0x%IX", msg, wp, lp);
    }
    switch (msg) {
    case WM_CLIPBOARDUPDATE: {
        // 剪贴板历史：只记录纯文本，遵守“不记录”标记，DPAPI 加密保存；tip_config.ini 中 clipboard_history=0 可关闭
        if (ReadCurrentConfigInt("clipboard_history", 1) != 0) {
            clipboard::CaptureFromClipboard(hwnd, clipboard::DefaultPath());
        }
        return 0;
    }
    case WM_TIMER: {
        if (wp==kGlassTimer) { CaptureGlassBackdrop();return 0; }
        if (wp==kThemeRevealTimer) {
            KillTimer(hwnd, kThemeRevealTimer);
            if (g_pendingThemeReveal) {
                g_pendingThemeReveal = false;
                if (g_pendingRevealStyle >= 0) g_lastRenderedStyle = g_pendingRevealStyle;
                if (g_candidateRoute.visible) ShowCandidateWindow();
            }
            return 0;
        }
        if (wp==kTopmostGuardTimer) { EnsureTopmostAndUnoccluded(); return 0; }
        if (wp==kAutoUpdateTimer) {
            // 首次 20 秒后触发，之后每 6 小时检查一次是否已满 24 小时冷却期
            SetTimer(hwnd, kAutoUpdateTimer, 6 * 60 * 60 * 1000, nullptr);
            TriggerSilentBackgroundUpdateCheck();
            return 0;
        }
        break;
    }
    case WM_SIZE: {
        if (g_controller) {
            RECT bounds;
            GetClientRect(hwnd, &bounds);
            g_controller->put_Bounds(bounds);
        }
        return 0;
    }
    case WM_DPICHANGED:
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE: {
        g_monitorDpi.clear();
        PostMessageW(hwnd, WM_APP + 36, 0, 0);
        return 0;
    }
    case WM_APP + 36: {
        UpdatePosition();
        return 0;
    }
    case kMsgEnsureTopmost: {
        EnsureTopmostAndUnoccluded();
        return 0;
    }
    case kMsgReinitWebView2: {
        if (!g_webReady && !g_wv2Initializing) {
            ResetWebView2Objects();
            InitWebView2();
        }
        return 0;
    }
    case WM_COPYDATA: {
        PCOPYDATASTRUCT pcds = (PCOPYDATASTRUCT)lp;
        if (pcds != nullptr) {
            if (pcds->dwData == 1) { // SHOW <caretX>|<caretY>[|<sugW>|<sugH>]|<json>
                const wchar_t* pData = (const wchar_t*)pcds->lpData;
                if (pData && pcds->cbData >= sizeof(wchar_t) && pcds->cbData <= 1024 * 1024 &&
                    pcds->cbData % sizeof(wchar_t) == 0 && pData[pcds->cbData / sizeof(wchar_t) - 1] == L'\0') {
                    std::wstring fullStr(pData, pcds->cbData / sizeof(wchar_t) - 1);
                    size_t sep1 = fullStr.find(L'|');
                    size_t sep2 = (sep1 != std::wstring::npos) ? fullStr.find(L'|', sep1 + 1) : std::wstring::npos;
                    size_t sep3 = (sep2 != std::wstring::npos) ? fullStr.find(L'|', sep2 + 1) : std::wstring::npos;
                    size_t sep4 = (sep3 != std::wstring::npos) ? fullStr.find(L'|', sep3 + 1) : std::wstring::npos;

                    std::wstring jsonState;
                    const size_t jsonStart = fullStr.find(L'{', sep2);
                    if (sep4 != std::wstring::npos && sep4 < jsonStart) {
                        g_caretX = _wtoi(fullStr.substr(0, sep1).c_str());
                        g_caretY = _wtoi(fullStr.substr(sep1 + 1, sep2 - sep1 - 1).c_str());
                        // 彻底杜绝使用 GDI 估计值覆盖 g_cssW / g_cssH！尺寸完全由 WebView2 DOM 真实尺寸上报！
                        jsonState = fullStr.substr(sep4 + 1);
                    } else if (sep2 != std::wstring::npos) {
                        g_caretX = _wtoi(fullStr.substr(0, sep1).c_str());
                        g_caretY = _wtoi(fullStr.substr(sep1 + 1, sep2 - sep1 - 1).c_str());
                        jsonState = fullStr.substr(sep2 + 1);
                    }

                    // New TSF supplies the actual line top. Old DLLs send only its bottom.
                    const size_t topPos = jsonState.find(L"\"caretTop\":");
                    const POINT caretPoint = {g_caretX, g_caretY};
                    const float caretScale = GetTargetDpiScale(MonitorFromPoint(caretPoint, MONITOR_DEFAULTTONEAREST));
                    g_caretTop = g_caretY - (int)std::ceil(24 * caretScale);
                    if (topPos != std::wstring::npos) {
                        int top = _wtoi(jsonState.c_str() + topPos + 11);
                        if (top <= g_caretY && g_caretY - top <= 1000) g_caretTop = top;
                    } else {
                        GUITHREADINFO info = {sizeof(info)};
                        if (GetGUIThreadInfo(0, &info) && info.hwndCaret) {
                            POINT top = {info.rcCaret.left, info.rcCaret.top};
                            POINT bottom = {info.rcCaret.left, info.rcCaret.bottom};
                            if (ClientToScreen(info.hwndCaret, &top) && ClientToScreen(info.hwndCaret, &bottom) &&
                                std::abs(bottom.y - g_caretY) <= 4 && std::abs(top.x - g_caretX) <= 8 &&
                                top.y < g_caretY) g_caretTop = top.y;
                        }
                    }
                    if (!jsonState.empty()) {
                        const HWND sender = reinterpret_cast<HWND>(wp);
                        g_candidateRoute.Show(IsWindow(sender) ? reinterpret_cast<std::uintptr_t>(sender) : 0,
                                              JsonUnsigned(jsonState, L"session"));
                        g_lastJsonState = jsonState;

                        // DOM resize messages are authoritative. Replacing this with a text estimate
                        // breaks equal-size page turns because the webpage correctly deduplicates resize.
                        if (imeprivacy::DiagnosticsEnabled()) {
                            LogBoot("WM_COPYDATA SHOW: caret=(%d,%d), DOM cssW=%d, cssH=%d", g_caretX, g_caretY, g_cssW, g_cssH);
                        }

                        if (g_webReady && g_webview) {
                            if (g_controller) g_controller->put_IsVisible(TRUE);
                            RefreshHighBandStateBeforeShow(jsonState);
                            const int effectiveStyle = ResolveEffectiveStyle(jsonState);
                            const bool wasHidden = !IsWindowVisible(g_hwnd);
                            std::wstring script = CandidateStateScript(jsonState);
                            HRESULT hrExec = g_webview->ExecuteScript(script.c_str(), nullptr);
                            if (SUCCEEDED(hrExec)) {
                                // 隐藏态跨主题切换（或刚切入窄缝竖排等待新尺寸）时暂缓显示，待首帧 resize 回执（或 32ms 兜底）后再弹出，杜绝 1 帧闪白/闪跳；常规打字 0ms 瞬弹
                                const bool styleChangedWhileHidden = (effectiveStyle >= 0 && effectiveStyle != g_lastRenderedStyle);
                                const bool narrowLayoutPendingWhileHidden = (g_narrowVertical && g_cssW > 320);
                                if (wasHidden && (styleChangedWhileHidden || narrowLayoutPendingWhileHidden)) {
                                    g_pendingRevealStyle = effectiveStyle;
                                    if (!g_pendingThemeReveal) {
                                        g_pendingThemeReveal = true;
                                        SetTimer(g_hwnd, kThemeRevealTimer, 32, nullptr);
                                    }
                                } else {
                                    if (effectiveStyle >= 0) g_lastRenderedStyle = effectiveStyle;
                                    ShowCandidateWindow();
                                }
                            } else {
                                LogBoot("ExecuteScript failed: 0x%08X, rebuilding WebView2", hrExec);
                                g_pendingState = jsonState;
                                ResetWebView2Objects();
                                g_wv2Initializing = false;
                                g_wv2InitFailed = true;
                                if (GetTickCount64() - g_wv2LastAttempt > 2000) {
                                    InitWebView2();
                                }
                            }
                        } else {
                            g_pendingState = jsonState;
                            if (!g_wv2Initializing && g_wv2InitFailed &&
                                (GetTickCount64() - g_wv2LastAttempt > 5000)) {
                                LogBoot("Retrying WebView2 init on SHOW after earlier failure");
                                ResetWebView2Objects();
                                InitWebView2();
                            }
                        }
                    }
                }
                return TRUE;
            } else if (pcds->dwData == 2) { // HIDE
                if (!g_candidateRoute.Hide(static_cast<std::uintptr_t>(wp))) return FALSE;
                g_pendingState.clear();
                HideCandidateWindow();
                return TRUE;
            } else if (pcds->dwData == 3) { // PING
                return TRUE;
            }
        }
        return FALSE;
    }
    case WM_SHOWWINDOW: {
        if (!wp) {
            KillTimer(hwnd, kTopmostGuardTimer);
            KillTimer(hwnd, kThemeRevealTimer);
            g_pendingThemeReveal = false;
            g_topmostCheckPending = false;
            SetGlassCapture(false);
            NotifyHostVisibility(false);
        } else {
            NotifyHostVisibility(true);
        }
        break;
    }
    case WM_DESTROY: {
        KillTimer(hwnd, kTopmostGuardTimer);
        KillTimer(hwnd, kThemeRevealTimer);
        KillTimer(hwnd, kAutoUpdateTimer);
        if (g_fgEventHook) { UnhookWinEvent(g_fgEventHook); g_fgEventHook = nullptr; }
        if (g_showEventHook) { UnhookWinEvent(g_showEventHook); g_showEventHook = nullptr; }
        RemoveClipboardFormatListener(hwnd);
        SetGlassCapture(false);
        g_uiaCardCache.clear();
        g_uia.Reset();
        PostQuitMessage(0);
        return 0;
    }
    default:
        if (s_uMsgReload != 0 && msg == s_uMsgReload) {
            if (g_webReady && g_webview) {
                const int uiTheme = ReadCurrentConfigInt("ui_theme", 0) == 1 ? 1 : 0;
                const std::wstring script = L"window.setUITheme&&window.setUITheme(" + std::to_wstring(uiTheme) + L",false);";
                g_webview->ExecuteScript(script.c_str(), nullptr);
            }
            return 0;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static std::wstring GetExecutableDir()
{
    wchar_t path[MAX_PATH] = { 0 };
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring str = path;
    size_t lastSlash = str.find_last_of(L"\\/");
    if (lastSlash != std::wstring::npos) {
        return str.substr(0, lastSlash);
    }
    return L".";
}

static void InitWebView2()
{
    if (g_wv2Initializing || g_webReady) return;
    g_wv2Initializing = true;
    g_wv2InitFailed = false;
    g_wv2LastAttempt = GetTickCount64();

    wchar_t localApp[MAX_PATH] = { 0 };
    std::wstring dataDir = L"";
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
        dataDir = std::wstring(localApp) + L"\\MMfreeIME\\wv2_data";
        CreateDirectoryW((std::wstring(localApp) + L"\\MMfreeIME").c_str(), nullptr);
        CreateDirectoryW(dataDir.c_str(), nullptr);
    }

    LogBoot("Calling CreateCoreWebView2EnvironmentWithOptions, dataDir: %ls", dataDir.c_str());
    ComPtr<CoreWebView2EnvironmentOptions> envOpts = Make<CoreWebView2EnvironmentOptions>();
    if (envOpts) {
        // 禁用 Chromium 原生窗口遮挡挂起与后台限频，防止候选窗隐藏或被全屏应用遮挡后冻结渲染/rAF 卡死不出框
        envOpts->put_AdditionalBrowserArguments(
            L"--disable-features=CalculateNativeWinOcclusion "
            L"--disable-backgrounding-occluded-windows "
            L"--disable-renderer-backgrounding");
    }
    HRESULT hrEnv = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, dataDir.empty() ? nullptr : dataDir.c_str(), envOpts.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {
                LogBoot("CreateCoreWebView2EnvironmentCompletedHandler result: 0x%08X, env: %p", result, env);
                if (FAILED(result) || env == nullptr) {
                    g_wv2Initializing = false;
                    g_wv2InitFailed = true;
                    return result;
                }

                HRESULT hrCtrl = env->CreateCoreWebView2Controller(g_hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT {
                            LogBoot("CreateCoreWebView2ControllerCompletedHandler result: 0x%08X, controller: %p", result, controller);
                            if (FAILED(result) || controller == nullptr) {
                                g_wv2Initializing = false;
                                g_wv2InitFailed = true;
                                return result;
                            }

                            g_controller = controller;
                            g_controller->put_ZoomFactor(1.0);
                            g_controller->QueryInterface(IID_PPV_ARGS(&g_controller2));
                            g_controller->QueryInterface(IID_PPV_ARGS(&g_controller3));

                            // 1. 设置 WebView2 背景完全透明 (与桌面全景 DirectComposition Alpha Blending 合成)
                            if (g_controller2) {
                                COREWEBVIEW2_COLOR transparentColor = { 0, 0, 0, 0 };
                                g_controller2->put_DefaultBackgroundColor(transparentColor);
                            }

                            // 2. 告诉 WebView2 真实物理 DPI 缩放比例，启用刀锋级亚像素高清光栅化
                            float dpiScale = GetDpiScale(g_hwnd);
                            if (g_controller3) {
                                g_controller3->put_RasterizationScale(dpiScale);
                                g_controller3->put_ShouldDetectMonitorScaleChanges(FALSE);
                                g_controller3->put_BoundsMode(COREWEBVIEW2_BOUNDS_MODE_USE_RAW_PIXELS);
                            }

                            // 3. 初始尺寸铺满
                            int physicalW = (int)std::ceil(g_cssW * dpiScale);
                            int physicalH = (int)std::ceil(g_cssH * dpiScale);
                            RECT bounds = { 0, 0, physicalW, physicalH };
                            g_controller->put_Bounds(bounds);
                            g_controller->put_IsVisible(TRUE);

                            // 4. 获取核心 WebView
                            g_controller->get_CoreWebView2(&g_webview);
                            if (g_webview) {
                                ComPtr<ICoreWebView2Settings> settings;
                                g_webview->get_Settings(&settings);
                                if (settings) {
                                    settings->put_AreDefaultContextMenusEnabled(FALSE); // 屏蔽浏览器默认审查菜单，由宿主弹出输入法专属菜单
                                    settings->put_IsStatusBarEnabled(FALSE);
                                    settings->put_AreDevToolsEnabled(FALSE);
                                    settings->put_IsZoomControlEnabled(FALSE);
                                }

                                // 5. 监听前端消息
                                EventRegistrationToken token;
                                g_webview->add_WebMessageReceived(
                                    Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                                        [](ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
                                            LPWSTR rawMsg = nullptr;
                                            if (SUCCEEDED(args->get_WebMessageAsJson(&rawMsg)) && rawMsg) {
                                                OnWebMessageReceived(rawMsg);
                                                CoTaskMemFree(rawMsg);
                                            }
                                            return S_OK;
                                        }
                                    ).Get(), &token);

                                // 5b. 监听 WebView2 进程崩溃/休眠后退出：自动重建，防止候选窗永久隐身
                                g_webview->add_ProcessFailed(
                                    Callback<ICoreWebView2ProcessFailedEventHandler>(
                                        [](ICoreWebView2* sender, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT {
                                            COREWEBVIEW2_PROCESS_FAILED_KIND kind = COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED;
                                            if (args) args->get_ProcessFailedKind(&kind);
                                            LogBoot("WebView2 ProcessFailed kind=%d", (int)kind);
                                            if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED ||
                                                kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE) {
                                                g_webReady = false;
                                                if (!g_webview || FAILED(g_webview->Reload())) {
                                                    ResetWebView2Objects();
                                                    g_wv2Initializing = false;
                                                    g_wv2InitFailed = true;
                                                    if (g_hwnd) PostMessageW(g_hwnd, kMsgReinitWebView2, 0, 0);
                                                }
                                            } else if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED) {
                                                ResetWebView2Objects();
                                                g_wv2Initializing = false;
                                                g_wv2InitFailed = true;
                                                if (g_hwnd) PostMessageW(g_hwnd, kMsgReinitWebView2, 0, 0);
                                            }
                                            return S_OK;
                                        }
                                    ).Get(), nullptr);

                                // 6. 页面加载完成回调
                                g_webview->add_NavigationCompleted(
                                    Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                        [](ICoreWebView2* sender, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                                            BOOL ok = TRUE;
                                            COREWEBVIEW2_WEB_ERROR_STATUS errStatus = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
                                            if (args) {
                                                args->get_IsSuccess(&ok);
                                                args->get_WebErrorStatus(&errStatus);
                                            }
                                            LogBoot("WebView NavigationCompleted! ok=%d err=%d", ok ? 1 : 0, (int)errStatus);
                                            g_wv2Initializing = false;
                                            if (!ok) {
                                                g_webReady = false;
                                                g_wv2InitFailed = true;
                                                return S_OK;
                                            }
                                            g_webReady = true;
                                            g_wv2InitFailed = false;
                                            g_hostVisibleNotified = false;
                                            g_narrowVerticalNotified = false;
                                            g_lastRenderedStyle = -1;
                                            if (!g_pendingState.empty() && g_candidateRoute.visible) {
                                                if (g_controller) g_controller->put_IsVisible(TRUE);
                                                RefreshHighBandStateBeforeShow(g_pendingState);
                                                const int effectiveStyle = ResolveEffectiveStyle(g_pendingState);
                                                std::wstring script = CandidateStateScript(g_pendingState);
                                                g_webview->ExecuteScript(script.c_str(), nullptr);
                                                g_pendingState.clear();
                                                if (effectiveStyle >= 0) g_lastRenderedStyle = effectiveStyle;
                                                ShowCandidateWindow(/*forceVisibilityNotify=*/true);
                                            } else if (g_candidateRoute.visible) {
                                                NotifyHostVisibility(true, true);
                                            }
                                            return S_OK;
                                        }
                                    ).Get(), nullptr);

                                // 7. 导航到本地 cand_web.html（对路径空格与特殊字符进行百分比编码，兼容 Program Files 目录）
                                std::wstring htmlPath = GetExecutableDir() + L"\\cand_web.html";
                                std::wstring encodedPath;
                                encodedPath.reserve(htmlPath.size() + 16);
                                for (wchar_t c : htmlPath) {
                                    if (c == L'\\') encodedPath += L'/';
                                    else if (c == L' ') encodedPath += L"%20";
                                    else if (c == L'%') encodedPath += L"%25";
                                    else if (c == L'#') encodedPath += L"%23";
                                    else if (c == L'?') encodedPath += L"%3F";
                                    else encodedPath += c;
                                }
                                std::wstring uri = L"file:///" + encodedPath;
                                // 防 WebView2 文件缓存：带时间戳参数，保证每次启动都加载最新页面
                                uri += L"?v=" + std::to_wstring(GetTickCount64());
                                LogBoot("Navigating to: %ls", uri.c_str());
                                HRESULT hrNav = g_webview->Navigate(uri.c_str());
                                if (FAILED(hrNav)) {
                                    LogBoot("Navigate failed: 0x%08X", hrNav);
                                    g_wv2Initializing = false;
                                    g_wv2InitFailed = true;
                                }
                            } else {
                                ResetWebView2Objects();
                                g_wv2Initializing = false;
                                g_wv2InitFailed = true;
                                return E_FAIL;
                            }
                            return S_OK;
                        }
                    ).Get());
                if (FAILED(hrCtrl)) {
                    LogBoot("CreateCoreWebView2Controller returned: 0x%08X", hrCtrl);
                    g_wv2Initializing = false;
                    g_wv2InitFailed = true;
                }
                return S_OK;
            }
        ).Get());
    LogBoot("CreateCoreWebView2EnvironmentWithOptions returned: 0x%08X", hrEnv);
    if (FAILED(hrEnv)) {
        g_wv2Initializing = false;
        g_wv2InitFailed = true;
    }
}

static LONG WINAPI CrashFilter(EXCEPTION_POINTERS* ep) {
    LogBoot("CRASH! ExceptionCode: 0x%08X at address %p", ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
    return EXCEPTION_CONTINUE_SEARCH;
}

static bool AcquireWebUIMutex(const std::wstring& mutexName, HANDLE* outMutex, bool* outAlreadyExisted = nullptr)
{
    if (!outMutex) return false;
    *outMutex = nullptr;
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, mutexName.c_str());
    DWORD errMutex = GetLastError();
    if (outAlreadyExisted) *outAlreadyExisted = (errMutex == ERROR_ALREADY_EXISTS);
    if (!hMutex) return false;
    if (errMutex == ERROR_ALREADY_EXISTS) {
        DWORD wait = WaitForSingleObject(hMutex, 100);
        if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) {
            CloseHandle(hMutex);
            return false;
        }
    }
    *outMutex = hMutex;
    return true;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int)
{
    SetUnhandledExceptionFilter(CrashFilter);
    LogBoot("=== MMfreeWebUI starting ===");
    // 关键修复 1：最先声明最高优先级 PerMonitorV2 DPI 感知，彻底杜绝 DWM 位图拉伸模糊！
    HMODULE hUser = GetModuleHandleW(L"user32.dll");
    if (hUser) {
        typedef BOOL (WINAPI *SetProcessDpiAwarenessContextFunc)(DPI_AWARENESS_CONTEXT);
        auto pSetDpi = (SetProcessDpiAwarenessContextFunc)GetProcAddress(hUser, "SetProcessDpiAwarenessContext");
        if (pSetDpi) {
            pSetDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        } else {
            typedef BOOL (WINAPI *SetProcessDPIAwareFunc)();
            auto pSetLegacy = (SetProcessDPIAwareFunc)GetProcAddress(hUser, "SetProcessDPIAware");
            if (pSetLegacy) pSetLegacy();
        }
    }

    // 桌面独立互斥锁（避免跨桌面/沙箱互斥冲突，同时保证同一桌面上唯一运行；禁止未建窗期间竞态双开）
    wchar_t deskName[64] = { 0 };
    HDESK hCurDesk = GetThreadDesktop(GetCurrentThreadId());
    if (hCurDesk) {
        GetUserObjectInformationW(hCurDesk, UOI_NAME, deskName, sizeof(deskName), nullptr);
    }
    std::wstring mutexName = L"MMfreeWebUI_Mutex_" + std::wstring(deskName);
    HANDLE hMutex = nullptr;
    bool existed = false;
    if (!AcquireWebUIMutex(mutexName, &hMutex, &existed)) {
        LogBoot("Another MMfreeWebUI instance owns mutex, exiting.");
        return 0;
    }
    LogBoot("CreateMutex: %p, existed: %d (desk: %ls)", hMutex, existed ? 1 : 0, deskName);
    if (existed) {
        HWND hExisting = FindWindowW(kWndClass, nullptr);
        if (hExisting) {
            LogBoot("Instance already exists and window found (%p), exiting.", (void*)hExisting);
            ReleaseMutex(hMutex);
            CloseHandle(hMutex);
            return 0;
        }
        LogBoot("Acquired orphaned MMfreeWebUI mutex, continuing as active instance...");
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = kWndClass;
    wc.hIcon = LoadIconW(hInstance,MAKEINTRESOURCEW(101));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);
    ATOM atom = RegisterClassExW(&wc);
    LogBoot("RegisterClassExW atom: %u, err: %lu", atom, GetLastError());

    float initDpi = GetDpiScale(nullptr);
    int initPhysicalW = (int)std::ceil(g_cssW * initDpi);
    int initPhysicalH = (int)std::ceil(g_cssH * initDpi);

    // 创建顶层非激活无边框窗口 (WS_EX_NOACTIVATE 绝对不抢打字焦点，允许 DirectComposition 硬件透明)
    g_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        kWndClass, kWndTitle, WS_POPUP,
        0, 0, initPhysicalW, initPhysicalH,
        nullptr, nullptr, hInstance, nullptr);

    LogBoot("CreateWindowExW hwnd: %p, err: %lu", g_hwnd, GetLastError());
    if (!g_hwnd) return 1;

    // 放行低完整性 / AppContainer 进程（Win11 记事本、Edge、UWP 应用等）向候选窗发送 WM_COPYDATA 与配置重载消息
    ChangeWindowMessageFilterEx(g_hwnd, WM_COPYDATA, MSGFLT_ALLOW, nullptr);
    ChangeWindowMessageFilterEx(g_hwnd, s_uMsgReload, MSGFLT_ALLOW, nullptr);

    // 启用 DWM 全景帧拓展 (DirectComposition 硬件级 Alpha 穿透透明合成)
    MARGINS margins = { -1, -1, -1, -1 };
    DwmExtendFrameIntoClientArea(g_hwnd, &margins);

    // 初始化 WebView2
    InitWebView2();

    // 默认先隐藏，等待 IPC 呼出
    ShowWindow(g_hwnd, SW_HIDE);

    // 剪贴板历史监听（单实例宿主负责记录，各应用内的 TIP 只在 Ctrl+Shift+V 时读取）
    if (!AddClipboardFormatListener(g_hwnd)) {
        LogBoot("AddClipboardFormatListener failed: %lu", GetLastError());
    }

    // 监听外部前台切换与弹窗显示事件：候选窗可见时立即校验 Z-order，避免被搜索栏/浮窗抢占置顶层
    g_fgEventHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                    CandidateWinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    g_showEventHook = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr,
                                      CandidateWinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);

    // 微信/QQ 式后台每日静默更新检测：启动 20 秒后在独立后台线程检查一次，绝不阻塞打字
    SetTimer(g_hwnd, kAutoUpdateTimer, 20000, nullptr);

    LogBoot("Entering message loop...");
    MSG msg;
    BOOL bRet;
    while ((bRet = GetMessageW(&msg, nullptr, 0, 0)) != 0) {
        if (bRet == -1) {
            LogBoot("GetMessageW error: %lu", GetLastError());
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    LogBoot("Exited message loop, bRet=%d, msg.message=0x%04X, wParam=%d", bRet, msg.message, (int)msg.wParam);

    CoUninitialize();
    if (hMutex) {
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
    }
    return (int)msg.wParam;
}

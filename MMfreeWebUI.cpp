// MMfreeWebUI.cpp - 极致轻量超清透明 WebUI 候选窗宿主程序
// 采用原生 Windows SDK + 微软官方 WebView2 架构，全高分屏 PerMonitorV2 刀锋级锐利渲染，背景透明合成，支持右键设置菜单与实时风格秒切
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl/client.h>
#include <wrl/event.h>
#include <string>
#include <fstream>
#include <sstream>
#include <vector>
#include <cmath>
#include <dwmapi.h>

#include "webview2_sdk/build/native/include/WebView2.h"

using namespace Microsoft::WRL;

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "webview2_sdk/build/native/x64/WebView2LoaderStatic.lib")

static const wchar_t* kWndClass = L"MMfreeWebUICandClass";
static const wchar_t* kWndTitle = L"MMfreeWebUICand";

static void LogBoot(const char* fmt, ...) {
    static wchar_t logPath[MAX_PATH] = { 0 };
    if (!logPath[0]) {
        wchar_t localApp[MAX_PATH] = { 0 };
        if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
            swprintf_s(logPath, L"%s\\MMfreeIME\\webui_boot.log", localApp);
        } else {
            wcscpy_s(logPath, L"webui_boot.log");
        }
    }
    FILE* fp = _wfopen(logPath, L"a");
    if (!fp) return;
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

static int g_caretX = 0;
static int g_caretY = 0;
static int g_cssW = 420;
static int g_cssH = 52;
static bool g_webReady = false;
static std::wstring g_pendingState = L"";
static std::wstring g_lastJsonState = L"";

static UINT s_uMsgPick = RegisterWindowMessageW(L"MMFREE_WEBUI_PICK_EVENT");
static UINT s_uMsgReload = RegisterWindowMessageW(L"MMFREE_CONFIG_RELOAD");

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

static void UpdatePosition()
{
    if (g_hwnd == nullptr) return;

    float dpiScale = GetDpiScale(g_hwnd);
    if (dpiScale < 0.5f) dpiScale = 1.0f;

    // 网页上报的是 CSS 逻辑像素，Win32 窗口位置与尺寸在 PerMonitorV2 下必须按物理像素精确定位
    int physicalW = (int)std::ceil(g_cssW * dpiScale);
    int physicalH = (int)std::ceil(g_cssH * dpiScale);

    // 获取当前光标所在的显示器工作区
    POINT pt = { g_caretX, g_caretY };
    HMONITOR hm = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { sizeof(mi) };
    RECT work = { 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
    if (hm && GetMonitorInfoW(hm, &mi)) {
        work = mi.rcWork;
    }

    int x = g_caretX - (int)(14 * dpiScale); // 扣除 body 14px 留白，让首字与光标精准左对齐
    int y = g_caretY + (int)(4 * dpiScale); // 默认在插入符正下方紧贴 (4px 呼吸间隙)

    // 屏幕边界防出界安全夹取
    if (y + physicalH > work.bottom) {
        y = g_caretY - physicalH - (int)(4 * dpiScale); // 向上自适应翻转
    }
    if (x + physicalW > work.right) {
        x = work.right - physicalW;
    }
    if (x < work.left) x = work.left;
    if (y < work.top) y = work.top;

    SetWindowPos(g_hwnd, HWND_TOPMOST, x, y, physicalW, physicalH, SWP_NOACTIVATE | SWP_NOOWNERZORDER);

    if (g_controller) {
        RECT bounds = { 0, 0, physicalW, physicalH };
        g_controller->put_Bounds(bounds);
    }
    if (g_controller3) {
        g_controller3->put_RasterizationScale(dpiScale);
    }
    LogBoot("UpdatePosition: cssW=%d, cssH=%d, physW=%d, physH=%d, x=%d, y=%d", g_cssW, g_cssH, physicalW, physicalH, x, y);
}

static void SaveConfigValue(const std::string& key, const std::string& val)
{
    auto writeIni = [&](const std::wstring& path) {
        std::ifstream fin(path);
        std::vector<std::string> lines;
        bool found = false;
        if (fin.is_open()) {
            std::string line;
            while (std::getline(fin, line)) {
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
        std::ofstream fout(path);
        if (fout.is_open()) {
            for (const auto& l : lines) fout << l << "\n";
            fout.flush();
        }
    };

    wchar_t localApp[MAX_PATH] = { 0 };
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
        std::wstring iniPath = std::wstring(localApp) + L"\\MMfreeIME\\tip_config.ini";
        writeIni(iniPath);
    }
    writeIni(L"tip_config.ini");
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

static void OnWebMessageReceived(PCWSTR message)
{
    if (message == nullptr) return;
    std::wstring msg = message;

    if (msg.find(L"\"action\":\"pick\"") != std::wstring::npos) {
        size_t idxPos = msg.find(L"\"index\":");
        if (idxPos != std::wstring::npos) {
            int picked = _wtoi(msg.c_str() + idxPos + 8);
            PostMessageW(HWND_BROADCAST, s_uMsgPick, (WPARAM)picked, 0);
            ShowWindow(g_hwnd, SW_HIDE);
        }
    } else if (msg.find(L"\"action\":\"resize\"") != std::wstring::npos) {
        size_t wPos = msg.find(L"\"width\":");
        size_t hPos = msg.find(L"\"height\":");
        if (wPos != std::wstring::npos && hPos != std::wstring::npos) {
            int nw = _wtoi(msg.c_str() + wPos + 8);
            int nh = _wtoi(msg.c_str() + hPos + 9);
            LogBoot("OnWebMessageReceived resize: nw=%d, nh=%d, oldW=%d, oldH=%d", nw, nh, g_cssW, g_cssH);
            if (nw > 60 && nw < 1400) g_cssW = nw;
            if (nh > 20 && nh < 600) g_cssH = nh;
            UpdatePosition();
        }
    } else if (msg.find(L"\"action\":\"saveStyle\"") != std::wstring::npos) {
        size_t sPos = msg.find(L"\"style\":");
        if (sPos != std::wstring::npos) {
            int st = _wtoi(msg.c_str() + sPos + 8);
            SaveConfigValue("style", std::to_string(st));
            PostMessageW(HWND_BROADCAST, s_uMsgReload, 0, 0);
        }
    } else if (msg.find(L"\"action\":\"saveTheme\"") != std::wstring::npos) {
        size_t tPos = msg.find(L"\"theme\":");
        if (tPos != std::wstring::npos) {
            int th = _wtoi(msg.c_str() + tPos + 8);
            SaveConfigValue("theme", std::to_string(th));
            PostMessageW(HWND_BROADCAST, s_uMsgReload, 0, 0);
        }
    } else if (msg.find(L"\"action\":\"openSettings\"") != std::wstring::npos) {
        wchar_t localApp[MAX_PATH] = { 0 };
        std::wstring dir = L".";
        if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
            dir = std::wstring(localApp) + L"\\MMfreeIME";
        }
        std::wstring exe = dir + L"\\MMfreeSetup.exe";
        if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) {
            exe = dir + L"\\tip_settings.exe";
        }
        ShellExecuteW(nullptr, L"open", exe.c_str(), L"/settings", nullptr, SW_SHOWNORMAL);
    } else if (msg.find(L"\"action\":\"openDataFolder\"") != std::wstring::npos) {
        wchar_t localApp[MAX_PATH] = { 0 };
        if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
            std::wstring dir = std::wstring(localApp) + L"\\MMfreeIME";
            ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_DESTROY || msg == WM_CLOSE || msg == WM_QUIT || msg == WM_NCDESTROY || msg == WM_ENDSESSION || msg == WM_QUERYENDSESSION) {
        LogBoot("WndProc termination msg: 0x%04X, wp: 0x%IX, lp: 0x%IX", msg, wp, lp);
    }
    switch (msg) {
    case WM_SIZE: {
        if (g_controller) {
            RECT bounds;
            GetClientRect(hwnd, &bounds);
            g_controller->put_Bounds(bounds);
        }
        return 0;
    }
    case WM_DPICHANGED: {
        float dpiScale = GetDpiScale(hwnd);
        if (g_controller3) {
            g_controller3->put_RasterizationScale(dpiScale);
        }
        UpdatePosition();
        return 0;
    }
    case WM_COPYDATA: {
        PCOPYDATASTRUCT pcds = (PCOPYDATASTRUCT)lp;
        if (pcds != nullptr) {
            if (pcds->dwData == 1) { // SHOW <caretX>|<caretY>[|<sugW>|<sugH>]|<json>
                const wchar_t* pData = (const wchar_t*)pcds->lpData;
                if (pData) {
                    std::wstring fullStr = pData;
                    size_t sep1 = fullStr.find(L'|');
                    size_t sep2 = (sep1 != std::wstring::npos) ? fullStr.find(L'|', sep1 + 1) : std::wstring::npos;
                    size_t sep3 = (sep2 != std::wstring::npos) ? fullStr.find(L'|', sep2 + 1) : std::wstring::npos;
                    size_t sep4 = (sep3 != std::wstring::npos) ? fullStr.find(L'|', sep3 + 1) : std::wstring::npos;

                    std::wstring jsonState;
                    if (sep4 != std::wstring::npos) {
                        g_caretX = _wtoi(fullStr.substr(0, sep1).c_str());
                        g_caretY = _wtoi(fullStr.substr(sep1 + 1, sep2 - sep1 - 1).c_str());
                        // 彻底杜绝使用 GDI 估计值覆盖 g_cssW / g_cssH！尺寸完全由 WebView2 DOM 真实尺寸上报！
                        jsonState = fullStr.substr(sep4 + 1);
                    } else if (sep2 != std::wstring::npos) {
                        g_caretX = _wtoi(fullStr.substr(0, sep1).c_str());
                        g_caretY = _wtoi(fullStr.substr(sep1 + 1, sep2 - sep1 - 1).c_str());
                        jsonState = fullStr.substr(sep2 + 1);
                    }

                    if (!jsonState.empty()) {
                        g_lastJsonState = jsonState;

                        // 关键：同步即时计算候选条所需的自然宽度，绝不等待异步回执，彻底根除首击与击键过程中的右侧截断！
                        int estW = 32;
                        size_t itemsPos = jsonState.find(L"\"items\":[");
                        if (itemsPos != std::wstring::npos) {
                            size_t itemsEnd = jsonState.find(L"]", itemsPos);
                            if (itemsEnd != std::wstring::npos) {
                                std::wstring itemsStr = jsonState.substr(itemsPos + 9, itemsEnd - itemsPos - 9);
                                int itemCount = 0;
                                int totalChars = 0;
                                bool inStr = false;
                                for (wchar_t c : itemsStr) {
                                    if (c == L'\"') {
                                        if (inStr) itemCount++;
                                        inStr = !inStr;
                                    } else if (inStr) {
                                        totalChars++;
                                    }
                                }
                                estW += itemCount * (16 + 12 + 4) + (int)(totalChars * 15.5f);
                            }
                        }
                        if (jsonState.find(L"\"pages\":1,") == std::wstring::npos && jsonState.find(L"\"pages\":0,") == std::wstring::npos) {
                            estW += 55; // 多页翻页指示器 1/14 ❯ + 间隙
                        }
                        estW += 52; // 充足的安全留白 (右圆角、外阴影与呼吸间距)
                        if (estW < 280) estW = 280;
                        if (estW > 1400) estW = 1400;

                        g_cssW = estW;
                        if (g_cssH < 52) g_cssH = 52;

                        LogBoot("WM_COPYDATA SHOW: caret=(%d,%d), estW=%d, g_cssH=%d", g_caretX, g_caretY, g_cssW, g_cssH);

                        if (g_webReady && g_webview) {
                            std::wstring script = L"window.__lastState = " + jsonState + L"; window.updateState(window.__lastState);";
                            g_webview->ExecuteScript(script.c_str(), nullptr);
                            UpdatePosition();
                            ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
                        } else {
                            g_pendingState = jsonState;
                        }
                    }
                }
                return TRUE;
            } else if (pcds->dwData == 2) { // HIDE
                ShowWindow(g_hwnd, SW_HIDE);
                return TRUE;
            } else if (pcds->dwData == 3) { // PING
                return TRUE;
            }
        }
        return FALSE;
    }
    case WM_DESTROY: {
        PostQuitMessage(0);
        return 0;
    }
    default:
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
    wchar_t localApp[MAX_PATH] = { 0 };
    std::wstring dataDir = L"";
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localApp) == S_OK) {
        dataDir = std::wstring(localApp) + L"\\MMfreeIME\\wv2_data";
        CreateDirectoryW((std::wstring(localApp) + L"\\MMfreeIME").c_str(), nullptr);
        CreateDirectoryW(dataDir.c_str(), nullptr);
    }

    LogBoot("Calling CreateCoreWebView2EnvironmentWithOptions, dataDir: %ls", dataDir.c_str());
    HRESULT hrEnv = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, dataDir.empty() ? nullptr : dataDir.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {
                LogBoot("CreateCoreWebView2EnvironmentCompletedHandler result: 0x%08X, env: %p", result, env);
                if (FAILED(result) || env == nullptr) return result;

                env->CreateCoreWebView2Controller(g_hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT {
                            LogBoot("CreateCoreWebView2ControllerCompletedHandler result: 0x%08X, controller: %p", result, controller);
                            if (FAILED(result) || controller == nullptr) return result;

                            g_controller = controller;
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
                                g_controller3->put_ShouldDetectMonitorScaleChanges(TRUE);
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

                                // 6. 页面加载完成回调
                                g_webview->add_NavigationCompleted(
                                    Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                        [](ICoreWebView2* sender, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
                                            LogBoot("WebView NavigationCompleted!");
                                            g_webReady = true;
                                            if (!g_pendingState.empty()) {
                                                std::wstring script = L"window.__lastState = " + g_pendingState + L"; window.updateState(window.__lastState);";
                                                g_webview->ExecuteScript(script.c_str(), nullptr);
                                                g_pendingState.clear();
                                                UpdatePosition();
                                                ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
                                            }
                                            return S_OK;
                                        }
                                    ).Get(), nullptr);

                                // 7. 导航到本地 cand_web.html
                                std::wstring htmlPath = GetExecutableDir() + L"\\cand_web.html";
                                std::wstring uri = L"file:///" + htmlPath;
                                for (auto& c : uri) { if (c == L'\\') c = L'/'; }
                                // 防 WebView2 文件缓存：带时间戳参数，保证每次启动都加载最新页面
                                uri += L"?v=" + std::to_wstring(GetTickCount64());
                                LogBoot("Navigating to: %ls", uri.c_str());
                                g_webview->Navigate(uri.c_str());
                            }
                            return S_OK;
                        }
                    ).Get());
                return S_OK;
            }
        ).Get());
    LogBoot("CreateCoreWebView2EnvironmentWithOptions returned: 0x%08X", hrEnv);
}

static LONG WINAPI CrashFilter(EXCEPTION_POINTERS* ep) {
    LogBoot("CRASH! ExceptionCode: 0x%08X at address %p", ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress);
    return EXCEPTION_CONTINUE_SEARCH;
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

    // 桌面独立互斥锁（避免跨桌面/沙箱互斥冲突，同时保证同一桌面上唯一运行）
    wchar_t deskName[64] = { 0 };
    HDESK hCurDesk = GetThreadDesktop(GetCurrentThreadId());
    if (hCurDesk) {
        GetUserObjectInformationW(hCurDesk, UOI_NAME, deskName, sizeof(deskName), nullptr);
    }
    std::wstring mutexName = L"MMfreeWebUI_Mutex_" + std::wstring(deskName);
    HANDLE hMutex = CreateMutexW(nullptr, FALSE, mutexName.c_str());
    DWORD errMutex = GetLastError();
    LogBoot("CreateMutex: %p, err: %lu (desk: %ls)", hMutex, errMutex, deskName);
    if (errMutex == ERROR_ALREADY_EXISTS) {
        HWND hExisting = FindWindowW(kWndClass, nullptr);
        if (hExisting) {
            LogBoot("Instance already exists and window found (%p), exiting.", (void*)hExisting);
            if (hMutex) CloseHandle(hMutex);
            return 0; // 已经在后台正常运行
        } else {
            LogBoot("Mutex exists but window not found, continuing as active instance...");
        }
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = kWndClass;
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

    // 启用 DWM 全景帧拓展 (DirectComposition 硬件级 Alpha 穿透透明合成)
    MARGINS margins = { -1, -1, -1, -1 };
    DwmExtendFrameIntoClientArea(g_hwnd, &margins);

    // 初始化 WebView2
    InitWebView2();

    // 默认先隐藏，等待 IPC 呼出
    ShowWindow(g_hwnd, SW_HIDE);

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
    if (hMutex) CloseHandle(hMutex);
    return (int)msg.wParam;
}

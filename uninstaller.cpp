// uninstaller.cpp - Nemesis 独立图形卸载程序（支持控制面板「应用与功能」、开始菜单与 /silent）
// 自动将自身复制到 %TEMP% 后再卸载原安装目录，实现彻底干净自删除；默认保留用户个人配置与词库。

#include "installer-core.h"
#include "installer-ui.h"
#include <dwmapi.h>
#include <mutex>
#include <thread>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

using namespace nemesis_setup;
using namespace nemesis_ui;

namespace {

constexpr UINT kMsgUninstallProgress = WM_APP + 20;
constexpr UINT kMsgUninstallDone     = WM_APP + 21;

enum Page { PageConfirm = 0, PageProgress = 1, PageFinish = 2 };

enum CtrlId {
    IdClose = 101,
    IdMinimize = 102,
    IdToggleTheme = 103,
    IdCancel = 201,
    IdStartUninstall = 202,
    IdCheckPurge = 203,
    IdFinish = 301
};

struct UninstallResult {
    bool ok = true;
    bool purgedUserData = false;
    bool scheduledReboot = false;
    std::wstring removedDir;
    std::wstring userDataDir;
};

struct UninstApp {
    HWND hwnd = nullptr;
    float scale = 1.0f;
    BrandLogoCache logo;
    bool darkTheme = false; // false=A 极光玉白（默认）, true=B 极光静曜

    Page page = PageConfirm;
    bool purgeUserData = false;
    bool running = false;
    bool previewMode = false;

    std::wstring installDir;
    std::wstring versionStr;
    std::wstring savedDesktopLnk;
    std::wstring userDataDir;

    int hoverId = 0;
    int pressId = 0;
    std::vector<HitRect> hits;

    std::mutex mu;
    int percent = 0;
    std::wstring status;
    UninstallResult result;
    std::thread worker;

    int LogicalWidth() const { return 500; }
    int LogicalHeight() const {
        if (page == PageConfirm) return 388;
        if (page == PageProgress) return 320;
        return 360;
    }

    void SyncSize(bool recenter = false) {
        if (!hwnd) return;
        scale = GetWindowScale(hwnd);
        int pw = static_cast<int>(std::lround(LogicalWidth() * scale));
        int ph = static_cast<int>(std::lround(LogicalHeight() * scale));
        if (recenter) {
            CenterWindowOnPrimaryWorkArea(hwnd, pw, ph);
        } else {
            RECT rc{};
            GetWindowRect(hwnd, &rc);
            SetWindowPos(hwnd, nullptr, rc.left, rc.top, pw, ph, SWP_NOZORDER | SWP_NOACTIVATE);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    }
};

UninstApp* g_uapp = nullptr;

void PostProg(UninstApp* app, int pct, const std::wstring& msg) {
    if (!app) return;
    {
        std::lock_guard<std::mutex> lk(app->mu);
        app->percent = pct;
        app->status = msg;
    }
    if (app->hwnd) PostMessageW(app->hwnd, kMsgUninstallProgress, 0, 0);
}

UninstallResult ExecuteUninstallCore(const std::wstring& installDir, const std::wstring& savedDeskLnk,
                                     const std::wstring& userDataDir, bool purgeUserData, UninstApp* uiApp) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    LogFile log(L"Mnemosyne-Uninstall.log");
    UninstallResult res;
    res.removedDir = NormalizeDir(installDir);
    res.userDataDir = userDataDir;
    res.purgedUserData = purgeUserData;

    log.Line(L"=== Mnemosyne 输入法卸载开始 ===");
    log.Line(L"目标目录: " + res.removedDir);

    PostProg(uiApp, 15, L"正在停止候选窗与设置中心进程…");
    StopOwnProcesses(&log);

    PostProg(uiApp, 30, L"正在从系统输入法列表移除 Mnemosyne…");
    UpdateUserLanguageList(false, &log);

    PostProg(uiApp, 45, L"正在停用语言档案…");
    if (!res.removedDir.empty()) {
        RunTipEnable(res.removedDir, false, &log);
    }

    PostProg(uiApp, 60, L"正在注销 32 位与 64 位系统输入法服务…");
    if (!res.removedDir.empty()) {
        RegisterDualArch(res.removedDir, true, &log);
    }
    // 清理可能残留的 HKCU 排序与档案项
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"SOFTWARE\\Microsoft\\CTF\\TIP\\") + kClsidStr).c_str());

    PostProg(uiApp, 75, L"正在移除开机自启、快捷方式与控制面板卸载项…");
    SetAutoStart(L"", false, &log);
    RemoveShortcuts(savedDeskLnk);
    DeleteUninstallRegistry();

    PostProg(uiApp, 88, L"正在清理安装目录程序文件…");
    bool rebootNeeded = false;
    if (!res.removedDir.empty()) {
        CleanupProgramFiles(res.removedDir, true, rebootNeeded, &log);
    }
    res.scheduledReboot = rebootNeeded;

    if (purgeUserData && !userDataDir.empty()) {
        PostProg(uiApp, 95, L"正在清除个人配置、学习词库与剪贴板历史…");
        PurgeUserDataDirectory(userDataDir, &log);
    }

    PostProg(uiApp, 100, L"卸载完成。");
    res.ok = true;
    log.Line(L"=== Mnemosyne 输入法卸载完成 ===");
    CoUninitialize();
    return res;
}

void PaintUninstaller(UninstApp* app, HDC targetDc) {
    RECT rc{};
    GetClientRect(app->hwnd, &rc);
    int pw = rc.right - rc.left;
    int ph = rc.bottom - rc.top;
    if (pw <= 0 || ph <= 0) return;

    const float s = app->scale;
    const float W = static_cast<float>(pw) / s;
    const float H = static_cast<float>(ph) / s;
    const UiPalette& P = GetPalette(app->darkTheme);

    HDC memDc = CreateCompatibleDC(targetDc);
    HBITMAP bmp = CreateCompatibleBitmap(targetDc, pw, ph);
    HGDIOBJ oldBmp = SelectObject(memDc, bmp);

    {
        Gdiplus::Graphics g(memDc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.ScaleTransform(s, s);

        app->hits.clear();

        DrawWindowBackdrop(g, W, H, P);

        DrawBrandIcon(g, app->logo.Get(), 20.0f, 13.0f, 20.0f);
        DrawTextBox(g, L"卸载 Mnemosyne 输入法", 47.0f, 8.0f, 220.0f, 30.0f, 12.5f, P.ink, true);

        DrawButton(g, app->hits, s, P, app->darkTheme ? L"玉白" : L"静曜", W - 134.0f, 9.0f, 46.0f, 28.0f,
                   IdToggleTheme, app->hoverId, app->pressId, false, false, true, 11.5f, true, false);
        DrawButton(g, app->hits, s, P, L"−", W - 82.0f, 9.0f, 32.0f, 28.0f, IdMinimize, app->hoverId, app->pressId, false, false, true, 14.0f);
        DrawButton(g, app->hits, s, P, L"×", W - 44.0f, 9.0f, 32.0f, 28.0f, IdClose, app->hoverId, app->pressId, false, false, !app->running, 14.0f, false, true);
        Gdiplus::Pen rulePen(C(P.line), 1.0f);
        g.DrawLine(&rulePen, 1.0f, 45.0f, W - 1.0f, 45.0f);

        if (app->page == PageConfirm) {
            DrawBrandIcon(g, app->logo.Get(), 30.0f, 66.0f, 46.0f);
            DrawTextBox(g, L"确定要卸载 Mnemosyne 输入法吗？", 90.0f, 66.0f, W - 122.0f, 28.0f, 17.0f, P.ink, true);
            std::wstring sub = L"版本 " + (app->versionStr.empty() ? Utf8ToWide(MNEMOSYNE_FILE_VERSION_STRING) : app->versionStr);
            DrawTextBox(g, sub, 90.0f, 95.0f, W - 122.0f, 20.0f, 12.0f, P.muted);

            FillRound(g, 30.0f, 132.0f, W - 60.0f, 108.0f, 10.0f, P.card);
            StrokeRound(g, 30.5f, 132.5f, W - 61.0f, 107.0f, 10.0f, P.line, 1.0f);
            DrawTextBox(g, L"将移除安装目录：" + app->installDir, 44.0f, 144.0f, W - 88.0f, 22.0f, 12.0f, P.ink);
            DrawTextBox(g, L"同时清理系统输入法列表、32/64 位注册项、快捷方式与开机自启。", 44.0f, 172.0f, W - 88.0f, 22.0f, 12.0f, P.muted);
            DrawTextBox(g, L"您的个人配置、学习词库与剪贴板历史默认保留，不会丢失。", 44.0f, 200.0f, W - 88.0f, 22.0f, 12.0f, P.accentText);

            float ckY = 260.0f;
            DrawCheckbox(g, 34.0f, ckY + 3.0f, 16.0f, app->purgeUserData, app->hoverId == IdCheckPurge, P);
            DrawTextBox(g, L"同时清除个人配置、学习词库与剪贴板历史（不可恢复）", 58.0f, ckY, W - 92.0f, 22.0f, 12.5f, app->purgeUserData ? P.danger : P.ink);
            app->hits.push_back({ ScaleRect(30.0f, ckY - 2.0f, W - 60.0f, 26.0f, s), IdCheckPurge });

            Gdiplus::SolidBrush footBr(C(P.footBg));
            g.FillRectangle(&footBr, 1.0f, H - 64.0f, W - 2.0f, 63.0f);
            g.DrawLine(&rulePen, 1.0f, H - 64.0f, W - 1.0f, H - 64.0f);
            DrawButton(g, app->hits, s, P, L"取消", W - 252.0f, H - 51.0f, 96.0f, 36.0f, IdCancel, app->hoverId, app->pressId);
            DrawButton(g, app->hits, s, P, L"开始卸载", W - 144.0f, H - 51.0f, 114.0f, 36.0f, IdStartUninstall, app->hoverId, app->pressId, false, true);
        } else if (app->page == PageProgress) {
            int pct = 0;
            std::wstring st;
            {
                std::lock_guard<std::mutex> lk(app->mu);
                pct = app->percent;
                st = app->status;
            }
            DrawTextBox(g, L"正在卸载 Mnemosyne 输入法…", 36.0f, 90.0f, W - 72.0f, 30.0f, 18.0f, P.ink, true, Gdiplus::StringAlignmentCenter);
            float barX = 44.0f, barY = 154.0f, barW = W - 88.0f, barH = 10.0f;
            FillRound(g, barX, barY, barW, barH, 5.0f, P.track);
            float fillW = barW * (std::max)(0, (std::min)(100, pct)) / 100.0f;
            if (fillW > 2.0f) FillRound(g, barX, barY, (std::max)(10.0f, fillW), barH, 5.0f, P.accent);
            DrawTextBox(g, st, barX, barY + 20.0f, barW - 52.0f, 22.0f, 12.0f, P.ink);
            DrawTextBox(g, std::to_wstring(pct) + L"%", barX + barW - 48.0f, barY + 20.0f, 48.0f, 22.0f, 12.0f, P.accentText, true, Gdiplus::StringAlignmentFar);
            DrawTextBox(g, L"卸载过程不会强制关闭您的工作软件，请稍候…", barX, 226.0f, barW, 22.0f, 11.5f, P.muted);
        } else {
            UninstallResult res;
            { std::lock_guard<std::mutex> lk(app->mu); res = app->result; }
            FillRound(g, (W - 46.0f) * 0.5f, 68.0f, 46.0f, 46.0f, 23.0f, P.accent);
            {
                Gdiplus::Pen ck(Gdiplus::Color(255, 255, 255, 255), 2.8f);
                ck.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
                ck.SetLineJoin(Gdiplus::LineJoinRound);
                float cx = W * 0.5f;
                g.DrawLine(&ck, cx - 9.5f, 92.0f, cx - 3.0f, 98.5f);
                g.DrawLine(&ck, cx - 3.0f, 98.5f, cx + 10.5f, 84.5f);
            }
            DrawTextBox(g, L"Mnemosyne 输入法已卸载完成", 32.0f, 126.0f, W - 64.0f, 30.0f, 18.0f, P.ink, true, Gdiplus::StringAlignmentCenter);
            FillRound(g, 30.0f, 168.0f, W - 60.0f, 96.0f, 10.0f, P.card);
            StrokeRound(g, 30.5f, 168.5f, W - 61.0f, 95.0f, 10.0f, P.line, 1.0f);
            DrawTextBox(g, res.purgedUserData ? L"个人配置、学习词库与剪贴板历史已一并清除。" : L"个人配置与学习词库已保留在 %LOCALAPPDATA%\\MMfreeIME。",
                        46.0f, 182.0f, W - 92.0f, 22.0f, 12.0f, P.ink);
            DrawTextBox(g, res.scheduledReboot ? L"提示：部分文件正被已打开的应用占用，将在下次重启后自动清理完毕。" : L"全部系统注册项、快捷方式与程序文件已安全清理。",
                        46.0f, 214.0f, W - 92.0f, 36.0f, 12.0f, res.scheduledReboot ? P.warnInk : P.muted,
                        false, Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentNear, true);

            Gdiplus::SolidBrush footBr(C(P.footBg));
            g.FillRectangle(&footBr, 1.0f, H - 64.0f, W - 2.0f, 63.0f);
            g.DrawLine(&rulePen, 1.0f, H - 64.0f, W - 1.0f, H - 64.0f);
            DrawButton(g, app->hits, s, P, L"完成", W - 144.0f, H - 51.0f, 114.0f, 36.0f, IdFinish, app->hoverId, app->pressId, true);
        }
    }

    BitBlt(targetDc, 0, 0, pw, ph, memDc, 0, 0, SRCCOPY);
    SelectObject(memDc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDc);
}

LRESULT CALLBACK UninstWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    UninstApp* app = g_uapp;
    switch (msg) {
    case WM_CREATE: {
        ApplyWindowFrame(hwnd, app->darkTheme);
        return 0;
    }
    case WM_NCHITTEST: {
        POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        ScreenToClient(hwnd, &pt);
        if (HitTest(app->hits, pt) == 0 && pt.y < static_cast<LONG>(46.0f * app->scale)) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_MOUSEMOVE: {
        POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        int h = HitTest(app->hits, pt);
        if (h != app->hoverId) { app->hoverId = h; InvalidateRect(hwnd, nullptr, FALSE); }
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (app->hoverId != 0) { app->hoverId = 0; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT pt{}; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
            SetCursor(LoadCursorW(nullptr, HitTest(app->hits, pt) ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN: {
        POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        int h = HitTest(app->hits, pt);
        if (h != 0) { app->pressId = h; SetCapture(hwnd); InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (app->pressId != 0) {
            int p = app->pressId;
            app->pressId = 0;
            ReleaseCapture();
            POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            InvalidateRect(hwnd, nullptr, FALSE);
            if (HitTest(app->hits, pt) == p) {
                if (p == IdMinimize) ShowWindow(hwnd, SW_MINIMIZE);
                else if (p == IdToggleTheme) {
                    app->darkTheme = !app->darkTheme;
                    ApplyWindowFrame(hwnd, app->darkTheme);
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (p == IdClose || p == IdCancel || p == IdFinish) {
                    if (!app->running) DestroyWindow(hwnd);
                } else if (p == IdCheckPurge) {
                    app->purgeUserData = !app->purgeUserData;
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (p == IdStartUninstall && !app->running) {
                    app->running = true;
                    app->page = PageProgress;
                    app->percent = 5;
                    app->status = L"准备卸载…";
                    app->SyncSize(false);
                    app->worker = std::thread([app]() {
                        auto r = ExecuteUninstallCore(app->installDir, app->savedDesktopLnk, app->userDataDir, app->purgeUserData, app);
                        { std::lock_guard<std::mutex> lk(app->mu); app->result = r; }
                        if (app->hwnd) PostMessageW(app->hwnd, kMsgUninstallDone, 0, 0);
                    });
                }
            }
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE && !app->running) { DestroyWindow(hwnd); return 0; }
        break;
    case WM_DPICHANGED:
        app->SyncSize(false);
        return 0;
    case kMsgUninstallProgress:
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case kMsgUninstallDone:
        app->running = false;
        if (app->worker.joinable()) app->worker.join();
        app->page = PageFinish;
        app->SyncSize(false);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        PaintUninstaller(app, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        PaintUninstaller(app, reinterpret_cast<HDC>(wp));
        return 0;
    case WM_DESTROY:
        if (app->worker.joinable()) app->worker.join();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    EnablePerMonitorDpi();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    bool isWorker = false, silent = false, purge = false;
    std::wstring explicitDir, previewState, previewPng;
    int previewThemeOverride = -1;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            if (_wcsicmp(argv[i], L"/worker") == 0 && i + 1 < argc) { isWorker = true; explicitDir = argv[++i]; }
            else if (_wcsicmp(argv[i], L"/silent") == 0) silent = true;
            else if (_wcsicmp(argv[i], L"/purge") == 0) purge = true;
            else if (_wcsicmp(argv[i], L"/preview-shot") == 0 && i + 2 < argc) { previewState = argv[++i]; previewPng = argv[++i]; }
            else if (_wcsicmp(argv[i], L"/theme") == 0 && i + 1 < argc) {
                const wchar_t* tv = argv[++i];
                if (_wcsicmp(tv, L"dark") == 0 || _wcsicmp(tv, L"1") == 0) previewThemeOverride = 1;
                else previewThemeOverride = 0;
            }
        }
        LocalFree(argv);
    }

    // 自删除跳板：从安装目录直接启动时，先复制一份到 %TEMP% 并由临时副本执行，才能完整删掉安装目录里的 Uninstall.exe
    if (previewState.empty() && !isWorker) {
        wchar_t selfPath[MAX_PATH] = { 0 };
        if (GetModuleFileNameW(nullptr, selfPath, MAX_PATH)) {
            std::wstring self(selfPath);
            size_t slash = self.find_last_of(L"\\/");
            std::wstring selfDir = (slash != std::wstring::npos) ? NormalizeDir(self.substr(0, slash)) : L"";
            wchar_t tempDir[MAX_PATH] = { 0 };
            if (GetTempPathW(MAX_PATH, tempDir)) {
                std::wstring tmpExe = NormalizeDir(tempDir) + L"\\Nemesis-Uninstall-Run.exe";
                if (!SameDir(selfDir, tempDir) && CopyFileW(self.c_str(), tmpExe.c_str(), FALSE)) {
                    MoveFileExW(tmpExe.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
                    std::wstring cmd = L"\"" + tmpExe + L"\" /worker \"" + selfDir + L"\"";
                    if (silent) cmd += L" /silent";
                    if (purge) cmd += L" /purge";
                    STARTUPINFOW si{ sizeof(si) };
                    PROCESS_INFORMATION pi{};
                    if (CreateProcessW(tmpExe.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, tempDir, &si, &pi)) {
                        CloseHandle(pi.hThread);
                        CloseHandle(pi.hProcess);
                        CoUninitialize();
                        return 0;
                    }
                }
            }
        }
    }

    ExistingInstall existing = DetectExistingInstall();
    std::wstring targetDir = !explicitDir.empty() ? NormalizeDir(explicitDir) : existing.oldDir;
    std::wstring userDataDir = ResolveLoggedInLocalAppDataDir();

    if (silent && previewState.empty()) {
        ExecuteUninstallCore(targetDir, existing.savedDesktopShortcutPath, userDataDir, purge, nullptr);
        CoUninitialize();
        return 0;
    }

    Gdiplus::GdiplusStartupInput gdipIn;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipIn, nullptr);

    UninstApp app;
    g_uapp = &app;
    app.previewMode = !previewState.empty();
    app.darkTheme = (previewThemeOverride == 0 || previewThemeOverride == 1)
                        ? (previewThemeOverride == 1)
                        : (!app.previewMode && ReadSavedDarkTheme(userDataDir));
    if (!app.previewMode) {
        app.installDir = targetDir.empty() ? DefaultProgramFilesDir() : targetDir;
        app.versionStr = existing.installedVersion;
        app.savedDesktopLnk = existing.savedDesktopShortcutPath;
        app.userDataDir = userDataDir;
        app.purgeUserData = purge;
    } else {
        app.installDir = L"D:\\Software\\MnemosyneIME";
        app.versionStr = Utf8ToWide(MNEMOSYNE_FILE_VERSION_STRING);
        if (previewState == L"finish") {
            app.page = PageFinish;
            app.result.ok = true;
            app.result.purgedUserData = false;
            app.result.scheduledReboot = false;
        }
    }

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = UninstWndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(101));
    wc.hIconSm = LoadIconW(hInst, MAKEINTRESOURCEW(101));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"NemesisUninstallerClass";
    RegisterClassExW(&wc);

    app.hwnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"卸载 Mnemosyne 输入法",
                               WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU,
                               CW_USEDEFAULT, CW_USEDEFAULT, 500, 388,
                               nullptr, nullptr, hInst, nullptr);
    if (!app.hwnd) {
        app.logo.Reset();
        Gdiplus::GdiplusShutdown(gdipToken);
        CoUninitialize();
        return 1;
    }

    app.SyncSize(true);
    if (app.previewMode) {
        ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);
        UpdateWindow(app.hwnd);
        Sleep(80);
        CaptureWindowToPng(app.hwnd, previewPng);
        DestroyWindow(app.hwnd);
    } else {
        ShowWindow(app.hwnd, SW_SHOWNORMAL);
        UpdateWindow(app.hwnd);
        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    app.logo.Reset();
    Gdiplus::GdiplusShutdown(gdipToken);
    CoUninitialize();
    return 0;
}

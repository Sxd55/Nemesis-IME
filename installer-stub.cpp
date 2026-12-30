// installer-stub.cpp - Nemesis 原生 Win32 + GDI+ 图形安装向导（单文件自解压安装程序）
// 特点：现代紧凑向导、自由选择安装目录、零 PowerShell 黑框闪烁、32/64 位双架构注册、
//      AppContainer/Users 权限配置、控制面板卸载集成、覆盖升级平滑迁移、降权启动候选窗。

#include "installer-core.h"
#include "installer-ui.h"
#include <dwmapi.h>
#include <commctrl.h>
#include <mutex>
#include <thread>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")

using namespace nemesis_setup;
using namespace nemesis_ui;

namespace {

constexpr UINT kMsgInstallProgress = WM_APP + 10;
constexpr UINT kMsgInstallDone     = WM_APP + 11;
constexpr UINT_PTR kTimerAutoClose = 0x4D88;

enum Page { PageHome = 0, PageProgress = 1, PageFinish = 2 };

enum CtrlId {
    IdClose = 101,
    IdMinimize = 102,
    IdToggleTheme = 103,
    IdInstallNow = 201,
    IdToggleCustom = 202,
    IdBrowse = 203,
    IdCheckAutoStart = 204,
    IdCheckDesktop = 205,
    IdFinishBtn = 301,
    IdCheckOpenSettings = 302,
    IdDownloadWebView2 = 303,
    IdOpenLog = 304,
    IdPathEdit = 401
};

struct ProgressSnapshot {
    int percent = 0;
    std::wstring status;
};

struct InstallOutcome {
    bool ok = false;
    bool missingWebView2 = false;
    bool needsAppRestart = false;
    bool upgraded = false;
    std::wstring finalDir;
    std::wstring logPath;
    std::wstring errorMsg;
};

struct AppState {
    HWND hwnd = nullptr;
    HWND editPath = nullptr;
    HFONT editFont = nullptr;
    HBRUSH editBgLight = nullptr;
    HBRUSH editBgDark = nullptr;
    float scale = 1.0f;
    BrandLogoCache logo;
    bool darkTheme = false; // false=A 极光玉白（默认）, true=B 极光静曜

    Page page = PageHome;
    bool customExpanded = false;
    bool autoStart = true;
    bool createDesktopLnk = false;
    bool openSettingsAfter = true;

    ExistingInstall existing;
    std::wstring installDir;
    std::wstring pathError;
    std::wstring spaceInfo;
    bool pathValid = true;
    std::uint64_t requiredBytes = 22ull * 1024 * 1024;

    int hoverId = 0;
    int pressId = 0;
    std::vector<HitRect> hits;

    std::mutex mu;
    ProgressSnapshot progress;
    InstallOutcome outcome;
    std::thread worker;
    bool installing = false;
    bool previewMode = false;
    bool autoUpdateMode = false;
    int autoCloseSec = 0;

    void RefreshPathValidation() {
        pathValid = ValidateInstallDir(installDir, pathError);
        std::uint64_t freeBytes = 0;
        if (QueryDiskFreeBytes(installDir, freeBytes)) {
            spaceInfo = L"所需约 " + FormatSpaceText(requiredBytes) + L" · 磁盘可用 " + FormatSpaceText(freeBytes);
        } else {
            spaceInfo = L"所需约 " + FormatSpaceText(requiredBytes) + L" · 磁盘不可用";
        }
    }

    float CustomCardTop() const {
        return existing.found ? 336.0f : 306.0f;
    }

    int LogicalWidth() const { return 540; }
    int LogicalHeight() const {
        if (page == PageHome) {
            if (customExpanded) return existing.found ? 574 : 544;
            return existing.found ? 360 : 332;
        }
        if (page == PageProgress) return 348;
        if (!outcome.ok) return 388;
        if (outcome.missingWebView2) return 498;
        return outcome.needsAppRestart ? 444 : 420;
    }

    void SyncWindowSize(bool recenter = false) {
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
        SyncEditControl();
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void SyncEditControl() {
        if (!editPath) return;
        bool show = (page == PageHome && customExpanded);
        if (show) {
            int fontPx = static_cast<int>(std::lround(13.5f * scale));
            HFONT newFont = CreateFontW(-fontPx, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                        CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
            if (newFont) {
                SendMessageW(editPath, WM_SETFONT, reinterpret_cast<WPARAM>(newFont), FALSE);
                if (editFont) DeleteObject(editFont);
                editFont = newFont;
            }
            float cardY = CustomCardTop();
            int x = static_cast<int>(std::lround(50.0f * scale));
            int y = static_cast<int>(std::lround((cardY + 42.0f) * scale));
            int w = static_cast<int>(std::lround(350.0f * scale));
            int h = static_cast<int>(std::lround(22.0f * scale));
            SetWindowPos(editPath, nullptr, x, y, w, h, SWP_NOZORDER | SWP_SHOWWINDOW);
        } else {
            ShowWindow(editPath, SW_HIDE);
        }
    }
};

AppState* g_app = nullptr;

void PostProgress(AppState* app, int pct, const std::wstring& msg) {
    {
        std::lock_guard<std::mutex> lk(app->mu);
        app->progress.percent = pct;
        app->progress.status = msg;
    }
    if (app->hwnd) PostMessageW(app->hwnd, kMsgInstallProgress, 0, 0);
}

void RunInstallWorker(AppState* app, std::wstring targetDir, bool autoStart, bool createDesktop) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    LogFile log(L"Mnemosyne-Install.log");
    InstallOutcome out;
    out.finalDir = NormalizeDir(targetDir);
    out.logPath = log.Path();
    out.upgraded = app->existing.found;

    log.Line(L"=== Mnemosyne 输入法图形安装开始 ===");
    log.Line(L"版本: " + Utf8ToWide(MNEMOSYNE_FILE_VERSION_STRING) + L" (" + Utf8ToWide(MNEMOSYNE_BUILD_ID) + L")");
    log.Line(L"目标目录: " + out.finalDir);
    if (app->existing.found) {
        log.Line(L"检测到已安装旧目录: " + app->existing.oldDir + (app->existing.isLegacyAppData ? L" (旧版 AppData)" : L""));
    }

    wchar_t selfPath[MAX_PATH] = { 0 };
    if (!GetModuleFileNameW(nullptr, selfPath, MAX_PATH)) {
        out.errorMsg = L"无法读取安装包自身路径。";
        goto finish;
    }

    {
        HANDLE source = CreateFileW(selfPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (source == INVALID_HANDLE_VALUE) {
            out.errorMsg = L"无法打开安装包文件，请检查防病毒软件是否拦截。";
            goto finish;
        }

        Footer footer{};
        std::uint64_t payloadOffset = 0, totalBytes = 0;
        if (!ReadEmbeddedFooter(source, footer, payloadOffset, totalBytes)) {
            CloseHandle(source);
            out.errorMsg = L"安装包内容不完整或已损坏，请重新获取完整安装包。";
            goto finish;
        }

        PostProgress(app, 8, L"正在准备安装目录与停止旧版候选窗进程…");
        StopOwnProcesses(&log);

        int dirRes = SHCreateDirectoryExW(nullptr, out.finalDir.c_str(), nullptr);
        if (dirRes != ERROR_SUCCESS && dirRes != ERROR_ALREADY_EXISTS && dirRes != ERROR_FILE_EXISTS) {
            CloseHandle(source);
            out.errorMsg = L"无法创建目标安装目录（错误码 " + std::to_wstring(dirRes) + L"），请换选其他目录。";
            goto finish;
        }
        CleanupStaleOldFiles(out.finalDir);

        LARGE_INTEGER seekPos{};
        seekPos.QuadPart = static_cast<LONGLONG>(payloadOffset);
        if (!SetFilePointerEx(source, seekPos, nullptr, FILE_BEGIN)) {
            CloseHandle(source);
            out.errorMsg = L"无法定位内置安装包数据。";
            goto finish;
        }

        for (int i = 0; i < kPayloadCount; ++i) {
            int pct = 12 + (i * 42) / kPayloadCount;
            PostProgress(app, pct, L"正在写入组件 (" + std::to_wstring(i + 1) + L"/" + std::to_wstring(kPayloadCount) + L")：" + kPayloadNames[i]);
            std::wstring dstFile = out.finalDir + L"\\" + kPayloadNames[i];
            bool replacedLocked = false;
            if (!ExtractPayloadFile(source, dstFile, footer.lengths[i], replacedLocked)) {
                CloseHandle(source);
                out.errorMsg = std::wstring(L"写入文件失败：") + kPayloadNames[i] + L"，请检查磁盘空间或权限。";
                log.Line(L"[ERROR] " + out.errorMsg);
                goto finish;
            }
            if (replacedLocked) {
                out.needsAppRestart = true;
                log.Line(std::wstring(L"已通过换位更新运行中文件：") + kPayloadNames[i]);
            }
        }
        CloseHandle(source);
        WriteInstalledMarker(out.finalDir);

        // 确保当前登录用户的个人数据目录存在（绝不改动已有配置或学习表）
        std::wstring userDataDir = ResolveLoggedInLocalAppDataDir();
        if (!userDataDir.empty()) {
            SHCreateDirectoryExW(nullptr, userDataDir.c_str(), nullptr);
        }

        PostProgress(app, 58, L"正在配置安装目录权限（支持 Win11 现代应用与普通用户）…");
        GrantDirectoryAcl(out.finalDir, &log);

        PostProgress(app, 68, L"正在注册 32 位与 64 位系统输入法服务…");
        if (!RegisterDualArch(out.finalDir, false, &log)) {
            out.errorMsg = L"TSF 系统输入法注册失败（regsvr32 返回异常），请查看安装日志。";
            log.Line(L"[ERROR] " + out.errorMsg);
            goto finish;
        }

        PostProgress(app, 78, L"正在启用机器默认与当前用户语言档案…");
        RunTipEnable(out.finalDir, true, &log);
        UpdateUserLanguageList(true, &log);

        PostProgress(app, 86, L"正在写入控制面板卸载信息、开始菜单与开机自启…");
        SetAutoStart(out.finalDir, autoStart, &log);

        // 创建开始菜单快捷方式（同时清理旧版 Nemesis 快捷方式防止重复）
        RemoveShortcuts(L"");
        std::wstring startDir = ResolveStartMenuFolder();
        if (!startDir.empty()) {
            SHCreateDirectoryExW(nullptr, startDir.c_str(), nullptr);
            CreateShortcutW(startDir + L"\\Mnemosyne 设置中心.lnk",
                            out.finalDir + L"\\MMfreeSetup.exe", L"/settings", out.finalDir,
                            out.finalDir + L"\\MMfreeSetup.exe", 0, L"配置 Mnemosyne 输入法的外观、标点与个人记忆");
            CreateShortcutW(startDir + L"\\卸载 Mnemosyne 输入法.lnk",
                            out.finalDir + L"\\Uninstall.exe", L"", out.finalDir,
                            out.finalDir + L"\\Uninstall.exe", 0, L"从系统安全卸载 Mnemosyne 输入法");
        }

        // 处理桌面快捷方式
        std::wstring deskLnkPath;
        if (createDesktop) {
            std::wstring deskDir = ResolveLoggedInDesktopDir();
            if (!deskDir.empty()) {
                deskLnkPath = deskDir + L"\\Mnemosyne 设置中心.lnk";
                CreateShortcutW(deskLnkPath,
                                out.finalDir + L"\\MMfreeSetup.exe", L"/settings", out.finalDir,
                                out.finalDir + L"\\MMfreeSetup.exe", 0, L"打开 Mnemosyne 输入法设置中心");
                log.Line(L"已创建桌面快捷方式：" + deskLnkPath);
            }
        } else if (!app->existing.savedDesktopShortcutPath.empty()) {
            DeleteFileW(app->existing.savedDesktopShortcutPath.c_str());
        }

        DWORD estKB = static_cast<DWORD>((totalBytes + 1023) / 1024);
        WriteUninstallRegistry(out.finalDir, estKB, autoStart, deskLnkPath);

        // 若从旧目录（如旧版 AppData 或先前自定义目录）迁移，清理旧目录中属于 Nemesis 的程序文件
        if (app->existing.found && !app->existing.oldDir.empty() && !SameDir(app->existing.oldDir, out.finalDir)) {
            PostProgress(app, 92, L"正在清理旧安装目录中的程序副本（保留全部个人数据）…");
            bool oldLocked = false;
            CleanupProgramFiles(app->existing.oldDir, !app->existing.isLegacyAppData, oldLocked, &log);
            if (oldLocked) out.needsAppRestart = true;
        }

        // 检测 WebView2 Runtime（不阻断安装，但完成页明确提示）
        std::wstring wv2 = DetectWebView2Version();
        out.missingWebView2 = wv2.empty();
        log.Line(out.missingWebView2 ? L"[WARN] 未检测到 WebView2 Runtime" : (L"WebView2 Runtime: " + wv2));

        // 关键收尾：以当前登录普通用户权限（Medium IL）立即拉起新版候选窗宿主！
        // 彻底避免装完/覆盖升级后因为旧进程被杀而出现“打字出不来打字框”的现象。
        PostProgress(app, 97, L"正在启动新版 Mnemosyne 候选窗服务…");
        bool launched = LaunchUnelevated(out.finalDir + L"\\MMfreeWebUI.exe", L"", out.finalDir, false, false);
        log.Line(std::wstring(L"降权拉起 MMfreeWebUI.exe: ") + (launched ? L"成功" : L"失败"));

        PostProgress(app, 100, L"安装完成！");
        out.ok = true;
        // 若由自动更新临时目录拉起，登记重启后自动清理临时安装包，保持 %TEMP% 整洁
        std::wstring selfLow = ToLower(selfPath);
        if (selfLow.find(L"\\mnemosyne-updates\\") != std::wstring::npos ||
            selfLow.find(L"\\nemesis-updates\\") != std::wstring::npos) {
            MoveFileExW(selfPath, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        }
        log.Line(L"=== Mnemosyne 安装成功 ===");
    }

finish:
    {
        std::lock_guard<std::mutex> lk(app->mu);
        app->outcome = out;
    }
    CoUninitialize();
    if (app->hwnd) PostMessageW(app->hwnd, kMsgInstallDone, 0, 0);
}

void PaintInstaller(AppState* app, HDC targetDc) {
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

        // 纯平克制底色与 1px 细边框（对齐右键 UI 语言，零光晕零渐变）
        DrawWindowBackdrop(g, W, H, P);

        // 顶栏（可拖拽）
        DrawBrandIcon(g, app->logo.Get(), 20.0f, 13.0f, 20.0f);
        DrawTextBox(g, L"Mnemosyne 安装程序", 47.0f, 8.0f, 155.0f, 30.0f, 12.5f, P.ink, true);
        DrawTextBox(g, L"v" + Utf8ToWide(MNEMOSYNE_FILE_VERSION_STRING), 204.0f, 8.0f, 126.0f, 30.0f, 11.5f, P.muted);

        DrawButton(g, app->hits, s, P, app->darkTheme ? L"玉白" : L"静曜", W - 134.0f, 9.0f, 46.0f, 28.0f,
                   IdToggleTheme, app->hoverId, app->pressId, false, false, true, 11.5f, true, false);
        DrawButton(g, app->hits, s, P, L"−", W - 82.0f, 9.0f, 32.0f, 28.0f, IdMinimize, app->hoverId, app->pressId, false, false, true, 14.0f);
        bool canClose = !app->installing;
        DrawButton(g, app->hits, s, P, L"×", W - 44.0f, 9.0f, 32.0f, 28.0f, IdClose, app->hoverId, app->pressId, false, false, canClose, 14.0f, false, true);

        Gdiplus::Pen rulePen(C(P.line), 1.0f);
        g.DrawLine(&rulePen, 1.0f, 45.0f, W - 1.0f, 45.0f);

        if (app->page == PageHome) {
            // 居中品牌主视觉区（清爽平实，零光环杂光）
            DrawBrandIcon(g, app->logo.Get(), (W - 56.0f) * 0.5f, 66.0f, 56.0f);
            DrawTextBox(g, L"Mnemosyne 输入法", 32.0f, 130.0f, W - 64.0f, 34.0f, 21.0f, P.ink, true, Gdiplus::StringAlignmentCenter);
            DrawTextBox(g, L"现代双架构中文拼音输入法 · 支持 32/64 位与 Win11 现代应用", 32.0f, 165.0f, W - 64.0f, 22.0f, 12.0f, P.muted, false, Gdiplus::StringAlignmentCenter);

            float y = 200.0f;
            if (app->existing.found) {
                FillRound(g, 56.0f, y, W - 112.0f, 30.0f, 8.0f, P.accentSoft);
                StrokeRound(g, 56.5f, y + 0.5f, W - 113.0f, 29.0f, 8.0f, P.outerBorder, 1.0f);
                std::wstring badge = app->existing.isLegacyAppData
                    ? L"检测到旧版安装，将平滑升级并保留全部配置与词库"
                    : L"检测到已安装版本，将直接覆盖升级并保留个人数据";
                DrawTextBox(g, badge, 66.0f, y, W - 132.0f, 30.0f, 11.5f, P.accentText, true, Gdiplus::StringAlignmentCenter);
                y += 42.0f;
            } else {
                y += 12.0f;
            }

            // 主按钮：单色实心主按钮（立即安装 / 立即升级）
            std::wstring cta = app->existing.found ? L"立即升级" : L"立即安装";
            DrawButton(g, app->hits, s, P, cta, (W - 224.0f) * 0.5f, y, 224.0f, 42.0f,
                       IdInstallNow, app->hoverId, app->pressId, true, false, app->pathValid, 14.5f);
            y += 56.0f;

            // 安装位置预览 + 展开/收起按钮
            std::wstring dirLine = L"安装位置：" + app->installDir;
            DrawTextBox(g, dirLine, 34.0f, y, W - 166.0f, 26.0f, 12.0f, P.muted);
            std::wstring toggleTxt = app->customExpanded ? L"收起选项 ▴" : L"自定义选项 ▾";
            COLORREF toggleClr = (app->hoverId == IdToggleCustom) ? P.accentHov : P.accentText;
            DrawTextBox(g, toggleTxt, W - 128.0f, y, 96.0f, 26.0f, 12.0f, toggleClr, true, Gdiplus::StringAlignmentFar);
            app->hits.push_back({ ScaleRect(W - 132.0f, y - 2.0f, 104.0f, 30.0f, s), IdToggleCustom });

            if (app->customExpanded) {
                float cardY = app->CustomCardTop();
                float cardH = 212.0f;
                FillRound(g, 28.0f, cardY, W - 56.0f, cardH, 10.0f, P.card);
                StrokeRound(g, 28.5f, cardY + 0.5f, W - 57.0f, cardH - 1.0f, 10.0f, P.line, 1.0f);

                DrawTextBox(g, L"目标安装目录", 44.0f, cardY + 12.0f, 140.0f, 20.0f, 12.0f, P.ink, true);
                DrawTextBox(g, app->spaceInfo, 184.0f, cardY + 12.0f, W - 228.0f, 20.0f, 11.5f,
                            app->pathValid ? P.muted : P.danger, false, Gdiplus::StringAlignmentFar);

                // 路径输入框视觉外框（内嵌原生 Win32 EDIT 控件）
                float boxY = cardY + 36.0f;
                FillRound(g, 44.0f, boxY, 362.0f, 34.0f, 7.0f, P.inputBg);
                StrokeRound(g, 44.5f, boxY + 0.5f, 361.0f, 33.0f, 7.0f, app->pathValid ? P.line : P.danger, 1.0f);
                DrawButton(g, app->hits, s, P, L"浏览…", 414.0f, boxY, 82.0f, 34.0f,
                           IdBrowse, app->hoverId, app->pressId, false, false, true, 12.5f, true);

                if (!app->pathValid && !app->pathError.empty()) {
                    DrawTextBox(g, app->pathError, 44.0f, boxY + 37.0f, W - 88.0f, 18.0f, 11.0f, P.danger);
                } else {
                    DrawTextBox(g, L"个人配置、词库与剪贴板历史统一留在 %LOCALAPPDATA%\\MMfreeIME", 44.0f, boxY + 37.0f, W - 88.0f, 18.0f, 11.0f, P.muted);
                }

                // 复选框 1：开机静默启动候选窗与剪贴板
                float ck1Y = cardY + 104.0f;
                DrawCheckbox(g, 44.0f, ck1Y + 2.0f, 16.0f, app->autoStart, app->hoverId == IdCheckAutoStart, P);
                DrawTextBox(g, L"开机静默启动候选窗与剪贴板服务（推荐，确保现代应用首次打字即出框）", 68.0f, ck1Y, W - 112.0f, 22.0f, 12.0f, P.ink);
                app->hits.push_back({ ScaleRect(40.0f, ck1Y - 2.0f, W - 80.0f, 26.0f, s), IdCheckAutoStart });

                // 复选框 2：创建桌面快捷方式
                float ck2Y = cardY + 138.0f;
                DrawCheckbox(g, 44.0f, ck2Y + 2.0f, 16.0f, app->createDesktopLnk, app->hoverId == IdCheckDesktop, P);
                DrawTextBox(g, L"在桌面创建「Mnemosyne 设置中心」快捷方式", 68.0f, ck2Y, W - 112.0f, 22.0f, 12.0f, P.ink);
                app->hits.push_back({ ScaleRect(40.0f, ck2Y - 2.0f, W - 80.0f, 26.0f, s), IdCheckDesktop });

                // 说明底注
                DrawTextBox(g, L"安装同时写入控制面板卸载项与开始菜单快捷方式，覆盖升级不丢失个人词库。", 44.0f, cardY + 174.0f, W - 88.0f, 22.0f, 11.0f, P.muted);
            }
        } else if (app->page == PageProgress) {
            ProgressSnapshot snap;
            {
                std::lock_guard<std::mutex> lk(app->mu);
                snap = app->progress;
            }
            DrawBrandIcon(g, app->logo.Get(), (W - 48.0f) * 0.5f, 74.0f, 48.0f);
            DrawTextBox(g, app->existing.found ? L"正在升级 Mnemosyne 输入法…" : L"正在安装 Mnemosyne 输入法…",
                        36.0f, 134.0f, W - 72.0f, 30.0f, 18.5f, P.ink, true, Gdiplus::StringAlignmentCenter);

            // 进度条轨道与纯色填充
            float barX = 48.0f, barY = 192.0f, barW = W - 96.0f, barH = 10.0f;
            FillRound(g, barX, barY, barW, barH, 5.0f, P.track);
            float fillW = barW * (std::max)(0, (std::min)(100, snap.percent)) / 100.0f;
            if (fillW > 2.0f) {
                FillRound(g, barX, barY, (std::max)(10.0f, fillW), barH, 5.0f, P.accent);
            }
            DrawTextBox(g, snap.status, barX, barY + 20.0f, barW - 56.0f, 22.0f, 12.0f, P.ink);
            DrawTextBox(g, std::to_wstring(snap.percent) + L"%", barX + barW - 52.0f, barY + 20.0f, 52.0f, 22.0f, 12.0f, P.accentText, true, Gdiplus::StringAlignmentFar);

            DrawTextBox(g, L"目标位置：" + app->installDir, barX, 260.0f, barW, 22.0f, 11.5f, P.muted);
            DrawTextBox(g, L"安装过程不会关闭您正在使用的软件，请稍候片刻…", barX, 288.0f, barW, 22.0f, 11.5f, P.muted);
        } else {
            // 完成页（成功或失败）
            InstallOutcome out;
            {
                std::lock_guard<std::mutex> lk(app->mu);
                out = app->outcome;
            }
            if (!out.ok) {
                FillRound(g, (W - 48.0f) * 0.5f, 70.0f, 48.0f, 48.0f, 24.0f, P.errBg);
                DrawTextBox(g, L"!", (W - 48.0f) * 0.5f, 70.0f, 48.0f, 48.0f, 24.0f, P.danger, true, Gdiplus::StringAlignmentCenter);
                DrawTextBox(g, L"安装未完成", 32.0f, 128.0f, W - 64.0f, 30.0f, 18.5f, P.ink, true, Gdiplus::StringAlignmentCenter);

                FillRound(g, 36.0f, 170.0f, W - 72.0f, 92.0f, 10.0f, P.card);
                StrokeRound(g, 36.5f, 170.5f, W - 73.0f, 91.0f, 10.0f, P.danger, 1.0f, 140);
                DrawTextBox(g, out.errorMsg, 52.0f, 180.0f, W - 104.0f, 46.0f, 12.5f, P.danger, false, Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentNear, true);
                DrawTextBox(g, L"日志文件：" + out.logPath, 52.0f, 232.0f, W - 104.0f, 20.0f, 11.0f, P.muted);

                Gdiplus::SolidBrush footBr(C(P.footBg));
                g.FillRectangle(&footBr, 1.0f, H - 64.0f, W - 2.0f, 63.0f);
                g.DrawLine(&rulePen, 1.0f, H - 64.0f, W - 1.0f, H - 64.0f);
                DrawButton(g, app->hits, s, P, L"查看安装日志", 32.0f, H - 51.0f, 132.0f, 36.0f, IdOpenLog, app->hoverId, app->pressId);
                DrawButton(g, app->hits, s, P, L"关闭", W - 144.0f, H - 51.0f, 112.0f, 36.0f, IdClose, app->hoverId, app->pressId, true);
            } else {
                float y = 66.0f;
                // 简洁单色完成圆章（零光晕）
                FillRound(g, (W - 46.0f) * 0.5f, y, 46.0f, 46.0f, 23.0f, P.accent);
                {
                    Gdiplus::Pen ck(Gdiplus::Color(255, 255, 255, 255), 2.8f);
                    ck.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
                    ck.SetLineJoin(Gdiplus::LineJoinRound);
                    float cx = W * 0.5f;
                    g.DrawLine(&ck, cx - 9.5f, y + 24.0f, cx - 3.0f, y + 30.5f);
                    g.DrawLine(&ck, cx - 3.0f, y + 30.5f, cx + 10.5f, y + 16.5f);
                }
                y += 56.0f;
                DrawTextBox(g, out.upgraded ? L"Mnemosyne 输入法升级完成" : L"Mnemosyne 输入法安装完成",
                            32.0f, y, W - 64.0f, 30.0f, 18.5f, P.ink, true, Gdiplus::StringAlignmentCenter);
                y += 38.0f;

                if (out.missingWebView2) {
                    FillRound(g, 32.0f, y, W - 64.0f, 66.0f, 9.0f, P.warnBg);
                    StrokeRound(g, 32.5f, y + 0.5f, W - 65.0f, 65.0f, 9.0f, P.warnBd, 1.0f);
                    DrawTextBox(g, L"未检测到 Microsoft Edge WebView2 Runtime", 46.0f, y + 8.0f, W - 216.0f, 20.0f, 12.5f, P.warnInk, true);
                    DrawTextBox(g, L"若缺少此微软运行库，输入法候选框将无法渲染。", 46.0f, y + 32.0f, W - 216.0f, 22.0f, 11.5f, P.warnInk);
                    DrawButton(g, app->hits, s, P, L"前往官网下载", W - 160.0f, y + 15.0f, 114.0f, 34.0f,
                               IdDownloadWebView2, app->hoverId, app->pressId, true, false, true, 12.0f);
                    y += 78.0f;
                }

                // 摘要与快捷上手卡片
                float cardH = out.needsAppRestart ? 124.0f : 100.0f;
                FillRound(g, 32.0f, y, W - 64.0f, cardH, 10.0f, P.card);
                StrokeRound(g, 32.5f, y + 0.5f, W - 65.0f, cardH - 1.0f, 10.0f, P.line, 1.0f);
                DrawTextBox(g, L"安装位置：" + out.finalDir, 48.0f, y + 12.0f, W - 96.0f, 22.0f, 12.0f, P.ink);
                DrawTextBox(g, L"切换输入法：Win + 空格   ·   中英切换：Shift   ·   剪贴板：Ctrl + Shift + V", 48.0f, y + 40.0f, W - 96.0f, 22.0f, 12.0f, P.muted);
                DrawTextBox(g, L"新版候选窗已在后台就绪，右下角任务栏可点击 中 / 英 图标切换模式。", 48.0f, y + 66.0f, W - 96.0f, 22.0f, 11.5f, P.accentText);
                if (out.needsAppRestart) {
                    DrawTextBox(g, L"提示：部分已打开的应用仍加载着旧组件，重启对应应用后即可切换至新版。", 48.0f, y + 92.0f, W - 96.0f, 22.0f, 11.5f, P.warnInk);
                }
                y += cardH + 16.0f;

                // 复选框：立即打开设置中心
                DrawCheckbox(g, 36.0f, y + 3.0f, 16.0f, app->openSettingsAfter, app->hoverId == IdCheckOpenSettings, P);
                DrawTextBox(g, L"立即打开 Mnemosyne 设置中心（自定义皮肤、字号与个人词库）", 60.0f, y, W - 100.0f, 22.0f, 12.5f, P.ink);
                app->hits.push_back({ ScaleRect(32.0f, y - 2.0f, W - 64.0f, 26.0f, s), IdCheckOpenSettings });

                // 平实底栏
                Gdiplus::SolidBrush footBr(C(P.footBg));
                g.FillRectangle(&footBr, 1.0f, H - 62.0f, W - 2.0f, 61.0f);
                g.DrawLine(&rulePen, 1.0f, H - 62.0f, W - 1.0f, H - 62.0f);
                DrawButton(g, app->hits, s, P, app->autoCloseSec > 0 ? (L"立即完成 (" + std::to_wstring(app->autoCloseSec) + L"s)") : L"完成",
                           W - 160.0f, H - 49.0f, 128.0f, 36.0f,
                           IdFinishBtn, app->hoverId, app->pressId, true, false, true, 13.0f);
            }
        }
    }

    BitBlt(targetDc, 0, 0, pw, ph, memDc, 0, 0, SRCCOPY);
    SelectObject(memDc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(memDc);
}

void HandleAction(AppState* app, int id) {
    switch (id) {
    case IdMinimize:
        ShowWindow(app->hwnd, SW_MINIMIZE);
        break;
    case IdToggleTheme:
        app->darkTheme = !app->darkTheme;
        ApplyWindowFrame(app->hwnd, app->darkTheme);
        if (app->editPath) InvalidateRect(app->editPath, nullptr, TRUE);
        InvalidateRect(app->hwnd, nullptr, FALSE);
        break;
    case IdClose:
        if (!app->installing) DestroyWindow(app->hwnd);
        break;
    case IdToggleCustom:
        app->customExpanded = !app->customExpanded;
        if (app->customExpanded && app->editPath) {
            SetWindowTextW(app->editPath, app->installDir.c_str());
        }
        app->SyncWindowSize(false);
        break;
    case IdBrowse: {
        std::wstring chosen;
        if (BrowseFolderModern(app->hwnd, app->installDir, chosen)) {
            app->installDir = chosen;
            if (app->editPath) SetWindowTextW(app->editPath, app->installDir.c_str());
            app->RefreshPathValidation();
            InvalidateRect(app->hwnd, nullptr, FALSE);
        }
        break;
    }
    case IdCheckAutoStart:
        app->autoStart = !app->autoStart;
        InvalidateRect(app->hwnd, nullptr, FALSE);
        break;
    case IdCheckDesktop:
        app->createDesktopLnk = !app->createDesktopLnk;
        InvalidateRect(app->hwnd, nullptr, FALSE);
        break;
    case IdInstallNow:
        if (!app->pathValid || app->installing) break;
        app->installing = true;
        app->page = PageProgress;
        app->progress = { 2, L"正在初始化安装任务…" };
        app->SyncWindowSize(false);
        app->worker = std::thread(RunInstallWorker, app, app->installDir, app->autoStart, app->createDesktopLnk);
        break;
    case IdCheckOpenSettings:
        app->openSettingsAfter = !app->openSettingsAfter;
        if (app->autoCloseSec > 0) {
            app->autoCloseSec = 0;
            KillTimer(app->hwnd, kTimerAutoClose);
        }
        InvalidateRect(app->hwnd, nullptr, FALSE);
        break;
    case IdDownloadWebView2:
        OpenUrlUnelevated(kWebView2Url);
        break;
    case IdOpenLog: {
        std::wstring lp;
        { std::lock_guard<std::mutex> lk(app->mu); lp = app->outcome.logPath; }
        if (!lp.empty()) {
            std::wstring notepad = GetSystemRootDir() + L"\\notepad.exe";
            LaunchUnelevated(notepad, L"\"" + lp + L"\"", L"", false, false);
        }
        break;
    }
    case IdFinishBtn: {
        InstallOutcome out;
        { std::lock_guard<std::mutex> lk(app->mu); out = app->outcome; }
        if (out.ok && app->openSettingsAfter) {
            LaunchUnelevated(out.finalDir + L"\\MMfreeSetup.exe", L"/settings", out.finalDir, false, false);
        }
        DestroyWindow(app->hwnd);
        break;
    }
    default:
        break;
    }
}

LRESULT CALLBACK InstallerWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    AppState* app = g_app;
    switch (msg) {
    case WM_CREATE: {
        ApplyWindowFrame(hwnd, app->darkTheme);
        app->editBgLight = CreateSolidBrush(GetPalette(false).inputBg);
        app->editBgDark  = CreateSolidBrush(GetPalette(true).inputBg);
        app->editPath = CreateWindowExW(0, L"EDIT", app->installDir.c_str(),
                                        WS_CHILD | ES_AUTOHSCROLL | ES_LEFT,
                                        0, 0, 10, 10, hwnd,
                                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IdPathEdit)),
                                        GetModuleHandleW(nullptr), nullptr);
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        HDC hdc = reinterpret_cast<HDC>(wp);
        const UiPalette& P = GetPalette(app->darkTheme);
        SetTextColor(hdc, P.ink);
        SetBkColor(hdc, P.inputBg);
        return reinterpret_cast<LRESULT>(app->darkTheme ? app->editBgDark : app->editBgLight);
    }
    case WM_COMMAND: {
        if (LOWORD(wp) == IdPathEdit && HIWORD(wp) == EN_CHANGE && app->editPath) {
            wchar_t buf[512] = { 0 };
            GetWindowTextW(app->editPath, buf, 512);
            app->installDir = buf;
            app->RefreshPathValidation();
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_NCHITTEST: {
        POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        ScreenToClient(hwnd, &pt);
        if (HitTest(app->hits, pt) == 0 && pt.y < static_cast<LONG>(46.0f * app->scale)) {
            return HTCAPTION;
        }
        return HTCLIENT;
    }
    case WM_MOUSEMOVE: {
        POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        int h = HitTest(app->hits, pt);
        if (h != app->hoverId) {
            app->hoverId = h;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (app->hoverId != 0) {
            app->hoverId = 0;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_SETCURSOR: {
        if (LOWORD(lp) == HTCLIENT) {
            POINT pt{};
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            SetCursor(LoadCursorW(nullptr, HitTest(app->hits, pt) ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    }
    case WM_LBUTTONDOWN: {
        POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
        int h = HitTest(app->hits, pt);
        if (h != 0) {
            app->pressId = h;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (app->pressId != 0) {
            int pressed = app->pressId;
            app->pressId = 0;
            ReleaseCapture();
            POINT pt{ static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) };
            InvalidateRect(hwnd, nullptr, FALSE);
            if (HitTest(app->hits, pt) == pressed) {
                HandleAction(app, pressed);
            }
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE && !app->installing) { DestroyWindow(hwnd); return 0; }
        if (wp == VK_RETURN && app->page == PageHome && app->pathValid) { HandleAction(app, IdInstallNow); return 0; }
        if (wp == VK_RETURN && app->page == PageFinish) { HandleAction(app, app->outcome.ok ? IdFinishBtn : IdClose); return 0; }
        break;
    case WM_DPICHANGED: {
        app->SyncWindowSize(false);
        return 0;
    }
    case kMsgInstallProgress:
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case kMsgInstallDone:
        app->installing = false;
        if (app->worker.joinable()) app->worker.join();
        app->page = PageFinish;
        if (app->autoUpdateMode && app->outcome.ok && !app->outcome.missingWebView2) {
            app->autoCloseSec = 3;
            SetTimer(hwnd, kTimerAutoClose, 1000, nullptr);
        }
        app->SyncWindowSize(false);
        return 0;
    case WM_TIMER:
        if (wp == kTimerAutoClose) {
            if (app->autoCloseSec > 1) {
                --app->autoCloseSec;
                InvalidateRect(hwnd, nullptr, FALSE);
            } else {
                KillTimer(hwnd, kTimerAutoClose);
                app->autoCloseSec = 0;
                HandleAction(app, IdFinishBtn);
            }
            return 0;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        PaintInstaller(app, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_PRINTCLIENT: {
        PaintInstaller(app, reinterpret_cast<HDC>(wp));
        return 0;
    }
    case WM_DESTROY:
        if (app->worker.joinable()) app->worker.join();
        if (app->editFont) DeleteObject(app->editFont);
        if (app->editBgLight) DeleteObject(app->editBgLight);
        if (app->editBgDark) DeleteObject(app->editBgDark);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int RunVerifyOrExtractCli(const std::wstring& mode, const std::wstring& outDir) {
    wchar_t selfPath[MAX_PATH] = { 0 };
    if (!GetModuleFileNameW(nullptr, selfPath, MAX_PATH)) return 2;
    HANDLE source = CreateFileW(selfPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (source == INVALID_HANDLE_VALUE) return 3;
    Footer footer{};
    std::uint64_t offset = 0, total = 0;
    bool ok = ReadEmbeddedFooter(source, footer, offset, total);
    if (!ok) { CloseHandle(source); return 4; }
    if (mode == L"/verify-self") {
        CloseHandle(source);
        return 0;
    }
    std::wstring dst = NormalizeDir(outDir);
    if (dst.empty()) { CloseHandle(source); return 5; }
    SHCreateDirectoryExW(nullptr, dst.c_str(), nullptr);
    LARGE_INTEGER pos{};
    pos.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(source, pos, nullptr, FILE_BEGIN)) { CloseHandle(source); return 6; }
    for (int i = 0; i < kPayloadCount; ++i) {
        bool locked = false;
        if (!ExtractPayloadFile(source, dst + L"\\" + kPayloadNames[i], footer.lengths[i], locked)) {
            CloseHandle(source);
            return 10 + i;
        }
    }
    CloseHandle(source);
    return 0;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    EnablePerMonitorDpi();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring previewState, previewPng;
    int previewThemeOverride = -1;
    bool autoUpdateMode = false;
    bool reopenSettings = false;
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            if (_wcsicmp(argv[i], L"/verify-self") == 0) {
                int rc = RunVerifyOrExtractCli(L"/verify-self", L"");
                LocalFree(argv);
                CoUninitialize();
                return rc;
            }
            if (_wcsicmp(argv[i], L"/extract-only") == 0 && i + 1 < argc) {
                int rc = RunVerifyOrExtractCli(L"/extract-only", argv[i + 1]);
                LocalFree(argv);
                CoUninitialize();
                return rc;
            }
            if (_wcsicmp(argv[i], L"/preview-shot") == 0 && i + 2 < argc) {
                previewState = argv[i + 1];
                previewPng = argv[i + 2];
                i += 2;
            } else if (_wcsicmp(argv[i], L"/theme") == 0 && i + 1 < argc) {
                const wchar_t* tv = argv[++i];
                if (_wcsicmp(tv, L"dark") == 0 || _wcsicmp(tv, L"1") == 0) previewThemeOverride = 1;
                else previewThemeOverride = 0;
            } else if (_wcsicmp(argv[i], L"/update") == 0) {
                autoUpdateMode = true;
            } else if (_wcsicmp(argv[i], L"/reopen-settings") == 0) {
                reopenSettings = true;
            }
        }
        LocalFree(argv);
    }

    Gdiplus::GdiplusStartupInput gdipIn;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipIn, nullptr);

    AppState app;
    g_app = &app;
    app.previewMode = !previewState.empty();
    app.autoUpdateMode = autoUpdateMode && !app.previewMode;
    app.darkTheme = (previewThemeOverride == 0 || previewThemeOverride == 1)
                        ? (previewThemeOverride == 1)
                        : (!app.previewMode && ReadSavedDarkTheme(ResolveLoggedInLocalAppDataDir()));
    if (app.autoUpdateMode) {
        app.openSettingsAfter = reopenSettings;
    }

    if (!app.previewMode) {
        // 先校验内嵌数据完整，避免用户点完安装才报损坏
        wchar_t selfPath[MAX_PATH] = { 0 };
        if (GetModuleFileNameW(nullptr, selfPath, MAX_PATH)) {
            HANDLE src = CreateFileW(selfPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (src != INVALID_HANDLE_VALUE) {
                Footer f{};
                std::uint64_t off = 0, tot = 0;
                if (ReadEmbeddedFooter(src, f, off, tot)) {
                    app.requiredBytes = tot;
                }
                CloseHandle(src);
            }
        }
        app.existing = DetectExistingInstall();
        app.installDir = app.existing.defaultTarget;
        app.autoStart = app.existing.savedAutoStart;
        app.createDesktopLnk = app.existing.savedDesktopShortcut;
    } else {
        // 纯视觉验收预览模式：绝不读取或修改真实系统状态
        app.installDir = L"D:\\Software\\MnemosyneIME";
        app.existing.found = (previewState == L"home");
        app.existing.isLegacyAppData = false;
        if (previewState == L"custom") {
            app.customExpanded = true;
            app.autoStart = true;
            app.createDesktopLnk = false;
        } else if (previewState == L"progress") {
            app.page = PageProgress;
            app.installing = true;
            app.progress = { 68, L"正在注册 32 位与 64 位系统输入法服务…" };
        } else if (previewState == L"finish" || previewState == L"finish-nowv2") {
            app.page = PageFinish;
            app.outcome.ok = true;
            app.outcome.upgraded = false;
            app.outcome.finalDir = L"D:\\Software\\MnemosyneIME";
            app.outcome.missingWebView2 = (previewState == L"finish-nowv2");
            app.outcome.needsAppRestart = false;
        }
    }
    app.RefreshPathValidation();

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = InstallerWndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(101));
    wc.hIconSm = LoadIconW(hInst, MAKEINTRESOURCEW(101));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"NemesisSetupWizardClass";
    RegisterClassExW(&wc);

    app.hwnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"Mnemosyne 输入法安装程序",
                               WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN,
                               CW_USEDEFAULT, CW_USEDEFAULT, 540, 380,
                               nullptr, nullptr, hInst, nullptr);
    if (!app.hwnd) {
        app.logo.Reset();
        Gdiplus::GdiplusShutdown(gdipToken);
        CoUninitialize();
        return 1;
    }

    app.SyncWindowSize(true);
    if (app.previewMode) {
        ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);
        UpdateWindow(app.hwnd);
        Sleep(80);
        CaptureWindowToPng(app.hwnd, previewPng);
        DestroyWindow(app.hwnd);
    } else {
        ShowWindow(app.hwnd, SW_SHOWNORMAL);
        UpdateWindow(app.hwnd);
        // 微信/QQ 式一键更新模式：跳过首页「立即升级」确认，自动沿用原安装路径静默开始升级！
        if (app.autoUpdateMode && app.pathValid) {
            HandleAction(&app, IdInstallNow);
        }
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

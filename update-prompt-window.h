#pragma once
// update-prompt-window.h - 微信/QQ 式原生「发现新版本」一键更新弹窗（Win32 + GDI+）
// 与右键菜单 / 设置中心共享统一克制设计语言，支持 A 极光玉白（默认）与 B 极光静曜双主题实时切换。
#include "approved-settings-native.h"
#include "settings-updates.h"
#include "brand-icons.h"
#include "build-version.h"
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace nemesis_update_ui {

enum PromptAction {
    ActNone = 0,
    ActClose = 1,
    ActUpdateNow = 2,
    ActLater = 3,
    ActSkipVersion = 4,
    ActCancelDownload = 5,
    ActOpenPage = 6,
    ActToggleTheme = 7
};

struct PromptState {
    HWND hwnd = nullptr;
    float scale = 1.0f;
    int hover = 0;
    int pressed = 0;
    int uiTheme = 0; // 0 = A 极光玉白（默认）, 1 = B 极光静曜
    bool previewMode = false;
    std::wstring currentVersion;
    imesettings::UpdateSnapshot previewSnap;
    imesettings::UpdateController* controller = nullptr;
    std::vector<mnsettings::Hit> hits;
};

inline RECT MakeRect(float x, float y, float w, float h, float s) {
    return { (LONG)std::lround(x * s), (LONG)std::lround(y * s), (LONG)std::lround((x + w) * s), (LONG)std::lround((y + h) * s) };
}

inline void ApplyPromptFrame(HWND hwnd, bool dark) {
    if (!hwnd) return;
    BOOL d = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &d, sizeof(d));
    DWORD corner = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));
}

inline void DrawMultilineText(Gdiplus::Graphics& g, const std::wstring& text, float x, float y, float w, float h,
                              float size, COLORREF color, bool bold = false) {
    Gdiplus::Font font(L"Microsoft YaHei UI", size, bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush brush(mnsettings::C(color));
    Gdiplus::StringFormat fmt;
    fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
    fmt.SetAlignment(Gdiplus::StringAlignmentNear);
    fmt.SetLineAlignment(Gdiplus::StringAlignmentNear);
    g.DrawString(text.c_str(), (INT)text.size(), &font, Gdiplus::RectF(x, y, w, h), &fmt, &brush);
}

inline void PaintPrompt(PromptState* st, HDC targetDc, int pw, int ph) {
    if (pw <= 0 || ph <= 0) return;
    const auto snap = st->previewMode ? st->previewSnap : (st->controller ? st->controller->GetSnapshot() : imesettings::UpdateSnapshot{});
    const auto& T = mnsettings::GetThemePalette(st->uiTheme == 1);
    const float s = st->scale;
    const float W = (float)pw / s;
    const float H = (float)ph / s;

    HDC mem = CreateCompatibleDC(targetDc);
    HBITMAP bmp = CreateCompatibleBitmap(targetDc, pw, ph);
    HGDIOBJ old = SelectObject(mem, bmp);
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        g.ScaleTransform(s, s);
        mnsettings::DrawFlatBackdrop(g, W, H, T);
        st->hits.clear();

        auto addHit = [&](float x, float y, float w, float h, int act) {
            if (act) st->hits.push_back({ MakeRect(x, y, w, h, s), act });
        };
        auto drawBtn = [&](const std::wstring& label, float x, float y, float w, float h, int act,
                           bool primary, bool enabled = true, bool outline = false, bool closeCap = false) {
            const bool over = act == st->hover, down = act == st->pressed;
            COLORREF fg = enabled ? T.ink : T.muted;
            if (primary && enabled) {
                COLORREF bg = down ? T.accentDown : (over ? T.accentHover : T.accent);
                mnsettings::Round(g, x, y, w, h, 7.f, bg);
                fg = RGB(255, 255, 255);
            } else if (closeCap && over && enabled) {
                mnsettings::Round(g, x, y, w, h, 7.f, T.danger);
                fg = RGB(255, 255, 255);
            } else if (outline) {
                COLORREF bg = enabled ? (down ? T.tileDown : (over ? T.tile : T.surface)) : T.disabledBg;
                mnsettings::Round(g, x, y, w, h, 7.f, bg);
                mnsettings::StrokeRound(g, x + 0.5f, y + 0.5f, w - 1.f, h - 1.f, 7.f, T.line, 1.f);
            } else {
                COLORREF bg = enabled ? (down ? T.tileDown : (over ? T.tileHover : T.tile)) : T.disabledBg;
                mnsettings::Round(g, x, y, w, h, 7.f, bg);
            }
            mnsettings::Text(g, label, x + 6.f, y, w - 12.f, h, 12.f, fg, primary, true);
            if (enabled) addHit(x, y, w, h, act);
        };

        // 顶栏（品牌 Logo + 标题 + 主题切换 + 关闭）
        mnsettings::BrandMark(g, 20.f, 15.f, 23.f);
        mnsettings::Text(g, L"Mnemosyne 更新", 52.f, 12.f, 152.f, 28.f, 15.f, T.ink, true);
        mnsettings::Round(g, 198.f, 16.f, 76.f, 22.f, 6.f, T.accentSoft);
        mnsettings::Text(g, L"发现新版本", 198.f, 16.f, 76.f, 22.f, 11.f, T.accentText, true, true);
        drawBtn(st->uiTheme == 1 ? L"玉白" : L"静曜", W - 98.f, 12.f, 46.f, 28.f, ActToggleTheme, false, true, true, false);
        if (!snap.downloading) {
            drawBtn(L"×", W - 44.f, 12.f, 30.f, 28.f, ActClose, false, true, false, true);
        }
        mnsettings::Rule(g, 1.f, 52.f, W - 2.f, T.line);

        // 版本对比行
        const std::wstring newVer = snap.version.empty() ? L"正在检查…" : mnemosyne::updates::detail::Utf8ToWide(snap.version);
        std::wstring verLine = L"当前版本 v" + st->currentVersion + L"   →   最新版本 " + newVer;
        if (snap.assetSize > 0) {
            verLine += L"  (" + imesettings::update_detail::FormatBytes(snap.assetSize) + L")";
        }
        mnsettings::Text(g, verLine, 22.f, 64.f, W - 44.f, 24.f, 12.5f, T.accentText, true);

        // 更新日志内容区（平实卡片）
        const float boxX = 22.f, boxY = 96.f, boxW = W - 44.f, boxH = 148.f;
        mnsettings::Round(g, boxX, boxY, boxW, boxH, 10.f, T.tile);
        mnsettings::StrokeRound(g, boxX + 0.5f, boxY + 0.5f, boxW - 1.f, boxH - 1.f, 10.f, T.line, 1.f);

        std::wstring notes = snap.releaseNotes;
        if (notes.empty()) {
            if (snap.stage == imesettings::UpdateStage::Checking) notes = L"正在从 GitHub 获取最新正式版本信息，请稍候…";
            else if (snap.stage == imesettings::UpdateStage::Current) notes = L"当前已经是最新版本，无需更新。";
            else notes = L"• 性能优化与稳定性提升\n• 点击「立即更新」将自动下载并校验安装包，随后平滑覆盖升级，保留全部个人词库与设置。";
        }
        DrawMultilineText(g, notes, boxX + 14.f, boxY + 12.f, boxW - 28.f, boxH - 24.f, 12.f, T.ink, false);

        // 进度条 / 状态提示区
        const float statusY = 256.f;
        if (snap.downloading || snap.stage == imesettings::UpdateStage::ReadyToInstall || snap.stage == imesettings::UpdateStage::Launching) {
            const float barW = W - 44.f, barH = 8.f;
            mnsettings::Round(g, 22.f, statusY, barW, barH, 4.f, T.track);
            const int pct = (std::max)(0, (std::min)(100, snap.downloadPercent));
            const float fillW = barW * (float)pct / 100.f;
            if (fillW > 2.f) {
                mnsettings::Round(g, 22.f, statusY, (std::max)(8.f, fillW), barH, 4.f, T.accent);
            }
            const std::wstring prog = snap.progressText.empty() ? snap.statusText : snap.progressText;
            mnsettings::Text(g, prog, 22.f, statusY + 14.f, barW - 46.f, 20.f, 11.5f, T.muted);
            mnsettings::Text(g, std::to_wstring(pct) + L"%", W - 66.f, statusY + 14.f, 44.f, 20.f, 11.5f, T.accentText, true, false, true);
        } else {
            COLORREF msgColor = (snap.stage == imesettings::UpdateStage::Failed) ? T.dangerText : T.muted;
            mnsettings::Text(g, snap.statusText, 22.f, statusY + 4.f, W - 44.f, 26.f, 12.f, msgColor);
        }

        // 底部平实按钮栏
        Gdiplus::SolidBrush footBr(mnsettings::C(T.sidebar));
        g.FillRectangle(&footBr, 1.f, H - 56.f, W - 2.f, 55.f);
        mnsettings::Rule(g, 1.f, H - 56.f, W - 2.f, T.line);
        const float btnY = H - 45.f;
        if (snap.downloading) {
            mnsettings::Text(g, L"下载校验完成后将自动启动升级程序", 22.f, btnY, W - 150.f, 34.f, 11.5f, T.muted);
            drawBtn(L"取消下载", W - 116.f, btnY, 94.f, 34.f, ActCancelDownload, false, true);
        } else if (snap.canOneClick || snap.stage == imesettings::UpdateStage::Failed) {
            if (!snap.version.empty()) {
                drawBtn(L"跳过此版本", 20.f, btnY, 92.f, 34.f, ActSkipVersion, false, true, true);
            }
            if (snap.stage == imesettings::UpdateStage::Failed && snap.hasRelease) {
                drawBtn(L"发布页", W - 294.f, btnY, 76.f, 34.f, ActOpenPage, false, true);
            }
            drawBtn(L"稍后提醒", W - 210.f, btnY, 88.f, 34.f, ActLater, false, true);
            drawBtn(snap.stage == imesettings::UpdateStage::Failed ? L"重试更新" : L"立即更新",
                    W - 114.f, btnY, 92.f, 34.f, ActUpdateNow, true, snap.canOneClick);
        } else {
            if (snap.hasRelease) {
                drawBtn(L"打开发布页", W - 216.f, btnY, 100.f, 34.f, ActOpenPage, true, true);
            }
            drawBtn(L"关闭", W - 106.f, btnY, 84.f, 34.f, ActClose, !snap.hasRelease, true);
        }
    }
    BitBlt(targetDc, 0, 0, pw, ph, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

inline bool SavePromptPng(HWND hwnd, const std::wstring& pngPath) {
    RECT rc{};
    GetClientRect(hwnd, &rc);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return false;
    HDC screen = GetDC(nullptr), mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    SendMessageW(hwnd, WM_PRINTCLIENT, (WPARAM)mem, PRF_CLIENT);
    CLSID clsid{};
    UINT num = 0, sz = 0;
    Gdiplus::GetImageEncodersSize(&num, &sz);
    std::vector<BYTE> buf(sz);
    auto* list = (Gdiplus::ImageCodecInfo*)buf.data();
    Gdiplus::GetImageEncoders(num, sz, list);
    bool found = false;
    for (UINT i = 0; i < num; ++i) {
        if (wcscmp(list[i].MimeType, L"image/png") == 0) { clsid = list[i].Clsid; found = true; break; }
    }
    bool ok = false;
    if (found) {
        Gdiplus::Bitmap out(bmp, nullptr);
        ok = out.Save(pngPath.c_str(), &clsid, nullptr) == Gdiplus::Ok;
    }
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    return ok;
}

inline LRESULT CALLBACK PromptWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<PromptState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        st = reinterpret_cast<PromptState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
        st->hwnd = hwnd;
        return TRUE;
    }
    if (!st) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
    case WM_CREATE: {
        ApplyPromptFrame(hwnd, st->uiTheme == 1);
        mnbrand::ApplyWindowIcons(hwnd, GetModuleHandleW(nullptr));
        if (!st->previewMode && st->controller) {
            st->controller->CheckNow();
            SetTimer(hwnd, imesettings::kUpdateRepaintTimer, 100, nullptr);
        }
        return 0;
    }
    case WM_NCHITTEST: {
        POINT pt{ (short)LOWORD(lp), (short)HIWORD(lp) };
        ScreenToClient(hwnd, &pt);
        for (const auto& h : st->hits) if (PtInRect(&h.rect, pt)) return HTCLIENT;
        if (pt.y < (LONG)(54.f * st->scale)) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_MOUSEMOVE: {
        POINT pt{ (short)LOWORD(lp), (short)HIWORD(lp) };
        int h = 0;
        for (const auto& hit : st->hits) if (PtInRect(&hit.rect, pt)) { h = hit.action; break; }
        if (h != st->hover) { st->hover = h; InvalidateRect(hwnd, nullptr, FALSE); }
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (st->hover) { st->hover = 0; InvalidateRect(hwnd, nullptr, FALSE); }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT pt{};
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            bool hit = false;
            for (const auto& h : st->hits) if (PtInRect(&h.rect, pt)) { hit = true; break; }
            SetCursor(LoadCursorW(nullptr, hit ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN: {
        POINT pt{ (short)LOWORD(lp), (short)HIWORD(lp) };
        for (const auto& h : st->hits) {
            if (PtInRect(&h.rect, pt)) {
                st->pressed = h.action;
                SetCapture(hwnd);
                InvalidateRect(hwnd, nullptr, FALSE);
                break;
            }
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        if (st->pressed) {
            int act = st->pressed;
            st->pressed = 0;
            ReleaseCapture();
            POINT pt{ (short)LOWORD(lp), (short)HIWORD(lp) };
            int hit = 0;
            for (const auto& h : st->hits) if (PtInRect(&h.rect, pt)) { hit = h.action; break; }
            if (hit == act) {
                if (act == ActToggleTheme) {
                    st->uiTheme = (st->uiTheme == 1) ? 0 : 1;
                    ApplyPromptFrame(hwnd, st->uiTheme == 1);
                } else if (st->controller) {
                    if (act == ActClose || act == ActLater) {
                        DestroyWindow(hwnd);
                    } else if (act == ActSkipVersion) {
                        st->controller->SkipAvailableVersion();
                        DestroyWindow(hwnd);
                    } else if (act == ActUpdateNow) {
                        if (st->controller->StartOneClickUpdate()) {
                            SetTimer(hwnd, imesettings::kUpdateRepaintTimer, 100, nullptr);
                        }
                    } else if (act == ActCancelDownload) {
                        st->controller->CancelDownload();
                    } else if (act == ActOpenPage) {
                        st->controller->OpenReleasePage(hwnd);
                    }
                }
            }
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE && st->controller && !st->controller->GetSnapshot().downloading) {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    case WM_TIMER:
        if (wp == imesettings::kUpdateRepaintTimer && st->controller) {
            bool busy = st->controller->Poll(hwnd);
            std::wstring readyPath;
            if (st->controller->TakeReadyInstaller(readyPath)) {
                KillTimer(hwnd, imesettings::kUpdateRepaintTimer);
                if (imesettings::UpdateController::LaunchDownloadedInstaller(hwnd, readyPath, false)) {
                    DestroyWindow(hwnd);
                } else {
                    st->controller->NotifyLaunchCancelled();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            if (!busy) {
                KillTimer(hwnd, imesettings::kUpdateRepaintTimer);
                auto snap = st->controller->GetSnapshot();
                if (snap.stage == imesettings::UpdateStage::Current) {
                    DestroyWindow(hwnd);
                    return 0;
                }
            }
            return 0;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        PaintPrompt(st, hdc, rc.right - rc.left, rc.bottom - rc.top);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_PRINTCLIENT: {
        RECT rc{};
        GetClientRect(hwnd, &rc);
        PaintPrompt(st, (HDC)wp, rc.right - rc.left, rc.bottom - rc.top);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, imesettings::kUpdateRepaintTimer);
        mnbrand::ReleaseWindowIcons(hwnd);
        if (st->controller) st->controller->Shutdown();
        mnsettings::ClearAssets();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

inline int RunUpdatePromptWindow(HINSTANCE hInst, imesettings::UpdateController& controller,
                                 const std::wstring& previewState = L"", const std::wstring& previewPng = L"",
                                 int previewThemeOverride = -1) {
    HANDLE mutex = nullptr;
    if (previewState.empty()) {
        mutex = CreateMutexW(nullptr, TRUE, L"Local\\Nemesis.UpdatePrompt.SingleInstance");
        if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
            HWND existing = FindWindowW(L"NemesisUpdatePromptClass", nullptr);
            if (existing) { ShowWindow(existing, SW_RESTORE); SetForegroundWindow(existing); }
            CloseHandle(mutex);
            return 0;
        }
    }

    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartupInput gsi;
    Gdiplus::GdiplusStartup(&gdipToken, &gsi, nullptr);

    PromptState st;
    st.previewMode = !previewState.empty();
    st.controller = &controller;
    st.uiTheme = (previewThemeOverride == 0 || previewThemeOverride == 1)
                     ? previewThemeOverride
                     : mnsettings::ReadSavedUiThemeFromIni();
    st.currentVersion = mnemosyne::updates::detail::Utf8ToWide(MNEMOSYNE_FILE_VERSION_STRING);
    if (st.previewMode) {
        st.previewSnap.hasRelease = true;
        st.previewSnap.canOneClick = true;
        st.previewSnap.version = "v" MNEMOSYNE_FILE_VERSION_STRING;
        st.previewSnap.assetSize = 21283912;
        st.previewSnap.releaseNotes =
            L"• 修复水下焦散与微场皮肤选中字背景黑框\n"
            L"• 移除液态光学预设，保留 16 套精选皮肤（完整保留 iOS 26/27 液态玻璃）\n"
            L"• 全套 5 界面对齐右键 UI 克制语言，支持极光玉白（默认）与极光静曜双主题";
        if (previewState == L"downloading") {
            st.previewSnap.stage = imesettings::UpdateStage::Downloading;
            st.previewSnap.downloading = true;
            st.previewSnap.downloadPercent = 64;
            st.previewSnap.progressText = L"已下载 13.0 MB / 20.3 MB  ·  9.8 MB/s";
        } else {
            st.previewSnap.stage = imesettings::UpdateStage::Available;
            st.previewSnap.statusText = L"点击「立即更新」自动下载校验并无缝升级（保留全部词库与配置）";
        }
    }

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW;
    wc.lpfnWndProc = PromptWndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(mnbrand::kApplicationIcon));
    wc.hIconSm = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(mnbrand::kApplicationIcon), IMAGE_ICON, 16, 16, LR_SHARED);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);
    wc.lpszClassName = L"NemesisUpdatePromptClass";
    RegisterClassExW(&wc);

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    HDC sc = GetDC(nullptr);
    st.scale = sc ? (float)GetDeviceCaps(sc, LOGPIXELSX) / 96.0f : 1.0f;
    if (sc) ReleaseDC(nullptr, sc);
    if (st.scale < 1.0f) st.scale = 1.0f;

    const int pw = (int)std::lround(472.f * st.scale);
    const int ph = (int)std::lround(356.f * st.scale);
    const int x = work.left + (work.right - work.left - pw) / 2;
    const int y = work.top + (work.bottom - work.top - ph) / 2;

    HWND hwnd = CreateWindowExW(
        WS_EX_APPWINDOW | WS_EX_TOPMOST,
        wc.lpszClassName,
        L"Mnemosyne 输入法 · 发现新版本",
        WS_POPUP | WS_SYSMENU,
        x, y, pw, ph,
        nullptr, nullptr, hInst, &st);

    if (hwnd) {
        if (st.previewMode) {
            ShowWindow(hwnd, SW_SHOWNOACTIVATE);
            UpdateWindow(hwnd);
            Sleep(60);
            SavePromptPng(hwnd, previewPng);
            DestroyWindow(hwnd);
        } else {
            ShowWindow(hwnd, SW_SHOWNORMAL);
            UpdateWindow(hwnd);
            MSG msg{};
            while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }

    Gdiplus::GdiplusShutdown(gdipToken);
    if (mutex) { ReleaseMutex(mutex); CloseHandle(mutex); }
    return 0;
}

} // namespace nemesis_update_ui

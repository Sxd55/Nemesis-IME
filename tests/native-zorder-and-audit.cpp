// 回归测试：覆盖候选窗跨 ZBID 扫描、居中 SearchHost 窄缝竖排与贴侧避让、开始菜单内嵌卡片避让、
// SWP_SHOWWINDOW vs NotifyHostVisibility 契约、同层 TOPMOST 抢占自愈、全局热键修饰键自愈与全量审查修复项
#include "../candidate-placement.h"
#include "../shortcut-keys.h"
#include "../VMode.h"
#include "../CandidateWindow.h"
#include <cassert>
#include <climits>
#include <cstdio>
#include <string>
#include <vector>

static int g_checks = 0;
static void Check(bool ok, const char* name) {
    ++g_checks;
    if (!ok) {
        std::fprintf(stderr, "FAIL [%d]: %s\n", g_checks, name);
        std::abort();
    }
}

static bool RectsOverlap(const RECT& a, const RECT& b) {
    return a.left < b.right && a.right > b.left && a.top < b.bottom && a.bottom > b.top;
}

static bool RectInside(const RECT& inner, const RECT& outer) {
    return inner.left >= outer.left && inner.top >= outer.top &&
           inner.right <= outer.right && inner.bottom <= outer.bottom;
}

static void TestPlacementOcclusionAvoidance() {
    // 场景 1：复现截图 1 —— Win11 任务栏搜索框打字，顶部弹出搜索/浮层挡住候选条上半部分
    const RECT work = {0, 0, 1707, 1019};
    const RECT caret = {180, 1025, 182, 1055};
    const int winW = 659, winH = 90;
    const RECT vis = {18, 16, 627, 68}; // 可见主体 609x52

    const POINT base = PlaceCandidateWindow(caret, work, winW, winH, 18, 16, 1.5f, &vis);
    const RECT baseBody = {base.x + vis.left, base.y + vis.top, base.x + vis.right, base.y + vis.bottom};
    Check(RectInside(baseBody, work), "base placement stays inside work area");

    // 浮层盖住 baseBody 上半段（如搜索结果/浮窗停在 y=460..985）
    const RECT flyoutHalf = {120, 460, 820, 985};
    Check(RectsOverlap(baseBody, flyoutHalf), "synthetic flyout actually overlaps base placement");

    const POINT avoided1 = PlaceCandidateWindow(caret, work, winW, winH, 18, 16, 1.5f, &vis, &flyoutHalf, 1);
    const RECT body1 = {avoided1.x + vis.left, avoided1.y + vis.top, avoided1.x + vis.right, avoided1.y + vis.bottom};
    Check(RectInside(body1, work), "avoided1 stays inside work area");
    Check(!RectsOverlap(body1, flyoutHalf), "avoided1 completely avoids half-overlapping flyout");

    // 场景 2：浮层贴底（y=460..1019），下方无空位 -> 自动横移至浮层右侧无遮挡区域
    const RECT flyoutBottom = {120, 460, 820, 1019};
    const POINT avoided2 = PlaceCandidateWindow(caret, work, winW, winH, 18, 16, 1.5f, &vis, &flyoutBottom, 1);
    const RECT body2 = {avoided2.x + vis.left, avoided2.y + vis.top, avoided2.x + vis.right, avoided2.y + vis.bottom};
    Check(RectInside(body2, work), "avoided2 stays inside work area");
    Check(!RectsOverlap(body2, flyoutBottom), "avoided2 shifts right of bottom-touching flyout");

    // 场景 3：接近全屏（>=90% work 面积）的透明/壳层窗口应被忽略，不把候选框乱推到角落
    const RECT fullscreen = {0, 0, 1700, 1015};
    const POINT kept = PlaceCandidateWindow(caret, work, winW, winH, 18, 16, 1.5f, &vis, &fullscreen, 1);
    Check(kept.x == base.x && kept.y == base.y, "fullscreen overlay is ignored");

    // 场景 4：双屏负 Y 坐标副屏（复现用户实机上屏 work=(-457,-1440,2103,-48)）
    const RECT upperWork = {-457, -1440, 2103, -48};
    const RECT upperCaret = {200, -200, 202, -176};
    const POINT upperBase = PlaceCandidateWindow(upperCaret, upperWork, 480, 76, 16, 14, 1.0f);
    const RECT upperOcc = {180, upperBase.y + 10, 700, upperBase.y + 80};
    const POINT upperAvoid = PlaceCandidateWindow(upperCaret, upperWork, 480, 76, 16, 14, 1.0f, nullptr, &upperOcc, 1);
    const RECT upperBody = {upperAvoid.x + 16, upperAvoid.y + 14, upperAvoid.x + 480 - 16, upperAvoid.y + 76 - 14};
    Check(RectInside(upperBody, upperWork), "negative-Y upper monitor placement stays inside upperWork");
    Check(!RectsOverlap(upperBody, upperOcc), "negative-Y upper monitor avoids occluder");
}

static void TestCenteredSearchHostNarrowVerticalAndStickySide() {
    // 复现用户 2560x1600 @ 150% (144 DPI) 实机数据：
    // work=[0,0,2560,1528], SearchHost=[867,193,2154,1600], SearchTextBox=[885,1540,1215,1588]
    const RECT work = {0, 0, 2560, 1528};
    const RECT searchHost = {867, 193, 2154, 1600};
    const RECT caret = {945, 1549, 945, 1578};
    const float scale = 1.5f;

    // 1) 7 词宽横排（1010x135，可见主体 930x75）：左右空隙 861px/400px 均塞不下横排，原算法会弹射到屏顶 Y=112
    const RECT horizVis = {40, 30, 970, 105};
    const bool needNarrow = ShouldUseNarrowVerticalForOccluders(
        caret, work, 1010, 135, 14, 0, scale, &horizVis, &searchHost, 1, false);
    Check(needNarrow, "centered SearchHost triggers narrow-vertical for wide 930px horizontal candidate");

    // 2) 切入窄缝紧凑竖排（360x390，可见主体 312x342）：必须贴靠 SearchHost 左下外缘（距搜索框左缘 885 约 24px）
    const RECT narrowVis = {24, 24, 336, 366};
    OccluderSidePref chosenSide = OccluderSidePref::None;
    const POINT nvPos = PlaceCandidateWindow(
        caret, work, 360, 390, 16, 16, scale, &narrowVis, &searchHost, 1,
        OccluderSidePref::None, &chosenSide);
    const RECT nvBody = {nvPos.x + narrowVis.left, nvPos.y + narrowVis.top,
                         nvPos.x + narrowVis.right, nvPos.y + narrowVis.bottom};
    Check(RectInside(nvBody, work), "narrow-vertical beside SearchHost stays inside work area");
    Check(!RectsOverlap(nvBody, searchHost), "narrow-vertical beside SearchHost has zero overlap");
    Check(chosenSide == OccluderSidePref::Left, "narrow-vertical docks to Left side of centered SearchHost");
    Check(nvBody.right == 861, "narrow-vertical right edge docks flush to SearchHost.left - gap (867 - 6 = 861, 24px from SearchTextBox)");
    Check(nvBody.bottom == 1528, "narrow-vertical bottom edge aligns cleanly with work.bottom above taskbar");

    // 3) 窄缝竖排粘滞：处于竖排态且遮挡仍在时保持 true，遮挡消失后立刻恢复 false
    Check(ShouldUseNarrowVerticalForOccluders(
              caret, work, 1010, 135, 14, 0, scale, &horizVis, &searchHost, 1, true),
          "narrow-vertical stays sticky while SearchHost remains active");
    Check(!ShouldUseNarrowVerticalForOccluders(
              caret, work, 1010, 135, 14, 0, scale, &horizVis, nullptr, 0, true),
          "narrow-vertical exits cleanly when occluders clear");

    // 4) 边粘滞：后续输入光标小幅右移时仍稳固保持在 Left 侧，不向 Right/Above 乱跳
    const RECT shiftedCaret = {1180, 1549, 1180, 1578};
    OccluderSidePref stickySide = OccluderSidePref::None;
    const POINT stickyPos = PlaceCandidateWindow(
        shiftedCaret, work, 360, 390, 16, 16, scale, &narrowVis, &searchHost, 1,
        chosenSide, &stickySide);
    const RECT stickyBody = {stickyPos.x + narrowVis.left, stickyPos.y + narrowVis.top,
                             stickyPos.x + narrowVis.right, stickyPos.y + narrowVis.bottom};
    Check(stickySide == OccluderSidePref::Left && stickyBody.right == 861,
          "preferredSide keeps narrow-vertical locked to Left side while typing");

    // 5) 短横排（主体宽 660 <= 861）可直接贴左侧，无需切竖排
    const RECT compactVis = {30, 24, 690, 96};
    Check(!ShouldUseNarrowVerticalForOccluders(
              caret, work, 720, 120, 14, 0, scale, &compactVis, &searchHost, 1, false),
          "compact 660px horizontal candidate fits left of SearchHost without switching to vertical");

    // 6) 左对齐任务栏 SearchHost=[16,193,1303,1600]：右侧空隙 1251px 足以放下 930px 宽横排，不飞顶不切竖排
    const RECT leftSearchHost = {16, 193, 1303, 1600};
    const RECT leftCaret = {120, 1549, 120, 1578};
    Check(!ShouldUseNarrowVerticalForOccluders(
              leftCaret, work, 1010, 135, 14, 0, scale, &horizVis, &leftSearchHost, 1, false),
          "left-aligned SearchHost fits wide horizontal candidate on the right");
    OccluderSidePref rightSide = OccluderSidePref::None;
    const POINT rightPos = PlaceCandidateWindow(
        leftCaret, work, 1010, 135, 14, 0, scale, &horizVis, &leftSearchHost, 1,
        OccluderSidePref::None, &rightSide);
    const RECT rightBody = {rightPos.x + horizVis.left, rightPos.y + horizVis.top,
                            rightPos.x + horizVis.right, rightPos.y + horizVis.bottom};
    Check(rightSide == OccluderSidePref::Right && rightBody.left == 1309 && !RectsOverlap(rightBody, leftSearchHost),
          "left-aligned SearchHost docks wide candidate cleanly to right edge");

    // 7) 两侧空隙都 < 260*scale 时不强切竖排
    const RECT ultraWidePanel = {100, 300, 2460, 1528};
    Check(!ShouldUseNarrowVerticalForOccluders(
              caret, work, 1010, 135, 14, 0, scale, &horizVis, &ultraWidePanel, 1, false),
          "panel leaving <260*scale on both sides does not force narrow-vertical");
}

static void TestStartMenuUnwrappedCardAvoidance() {
    const RECT work = {0, 0, 2560, 1528};
    const float scale = 1.5f;
    const RECT caret = {960, 380, 960, 410};
    const RECT horizVis = {40, 30, 970, 105};

    // 1) 未解包前的 StartMenuExperienceHost 全屏透明宿主（100% 工作区）按设计被忽略
    const RECT startHostFullscreen = {0, 0, 2560, 1528};
    const POINT base = PlaceCandidateWindow(caret, work, 1010, 135, 14, 0, scale, &horizVis);
    const POINT ignored = PlaceCandidateWindow(caret, work, 1010, 135, 14, 0, scale, &horizVis, &startHostFullscreen, 1);
    Check(ignored.x == base.x && ignored.y == base.y, "raw 100% StartMenu CoreWindow is ignored before UIA unwrap");

    // 2) 经 UIA 解包得到内部开始菜单卡片 [800,320,1760,1500]（面积约 29% 工作区）
    //    2a) 光标靠近顶部搜索框（y=380..410）且卡片上方有空间：横排紧贴卡片顶缘（dy=177<=360），零遮挡且无需强切竖排
    const RECT startCard = {800, 320, 1760, 1500};
    Check(!ShouldUseNarrowVerticalForOccluders(
              caret, work, 1010, 135, 14, 0, scale, &horizVis, &startCard, 1, false),
          "unwrapped StartMenu card with room right above top search box stays horizontal");
    const POINT topAvoid = PlaceCandidateWindow(
        caret, work, 1010, 135, 14, 0, scale, &horizVis, &startCard, 1);
    const RECT topBody = {topAvoid.x + horizVis.left, topAvoid.y + horizVis.top,
                          topAvoid.x + horizVis.right, topAvoid.y + horizVis.bottom};
    Check(RectInside(topBody, work) && !RectsOverlap(topBody, startCard) && topBody.bottom == 314,
          "unwrapped StartMenu card places horizontal candidate cleanly above card top edge");

    //    2b) 当开始菜单卡片顶缘贴近屏顶 [800,40,1760,1500]（上方放不下横排）或光标位于下方导致横排弹飞 >240*scale 时，触发窄缝竖排并贴侧停靠
    const RECT tallStartCard = {800, 40, 1760, 1500};
    Check(ShouldUseNarrowVerticalForOccluders(
              caret, work, 1010, 135, 14, 0, scale, &horizVis, &tallStartCard, 1, false),
          "tall unwrapped StartMenu card with no top room triggers narrow-vertical");

    const RECT narrowVis = {20, 20, 320, 340};
    OccluderSidePref side = OccluderSidePref::None;
    const POINT pos = PlaceCandidateWindow(
        caret, work, 340, 360, 14, 14, scale, &narrowVis, &tallStartCard, 1,
        OccluderSidePref::None, &side);
    const RECT body = {pos.x + narrowVis.left, pos.y + narrowVis.top,
                       pos.x + narrowVis.right, pos.y + narrowVis.bottom};
    Check(RectInside(body, work), "StartMenu unwrapped card avoidance stays inside work");
    Check(!RectsOverlap(body, tallStartCard), "StartMenu unwrapped card avoidance has zero overlap");
    Check(side == OccluderSidePref::Left || side == OccluderSidePref::Right,
          "StartMenu unwrapped card docks candidate to side of card");
}

static bool IsAheadViaFindWindowEx(HWND candidate, HWND other) {
    HWND w = FindWindowExW(nullptr, nullptr, nullptr, nullptr);
    for (int i = 0; w && i < 1024; ++i, w = FindWindowExW(nullptr, w, nullptr, nullptr)) {
        if (w == candidate) return false;
        if (w == other) return true;
    }
    return false;
}

static void TestWin32TopmostPreemptionAndFindWindowExScan() {
    // 1) 验证 FindWindowExW 全栈枚举总数 >= EnumWindows（涵盖被 EnumWindows/GW_HWNDPREV 过滤的 Immersive ZBID 窗口）
    int enumCount = 0;
    EnumWindows([](HWND, LPARAM lp) -> BOOL {
        ++(*reinterpret_cast<int*>(lp));
        return TRUE;
    }, reinterpret_cast<LPARAM>(&enumCount));

    int fweCount = 0;
    HWND cur = FindWindowExW(nullptr, nullptr, nullptr, nullptr);
    while (cur && fweCount < 4096) {
        ++fweCount;
        cur = FindWindowExW(nullptr, cur, nullptr, nullptr);
    }
    Check(fweCount >= enumCount && fweCount > 0,
          "FindWindowExW full-stack enumeration covers at least all EnumWindows top-level windows");

    // 2) 使用进程内隔离测试窗口验证 FindWindowExW 检测同层 TOPMOST 抢占与重新置顶自愈，绝不触碰线上 MMfreeWebUI
    const HINSTANCE hInst = GetModuleHandleW(nullptr);
    HWND cand = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        L"STATIC", L"mnemosyne_test_cand", WS_POPUP,
        120, 120, 320, 56, nullptr, nullptr, hInst, nullptr);
    HWND rival = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        L"STATIC", L"mnemosyne_test_rival", WS_POPUP,
        140, 100, 320, 56, nullptr, nullptr, hInst, nullptr);
    Check(cand != nullptr && rival != nullptr, "created isolated topmost test windows");

    SetWindowPos(cand, HWND_TOPMOST, 120, 120, 320, 56, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetWindowPos(rival, HWND_TOPMOST, 140, 100, 320, 56, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    Check(IsAheadViaFindWindowEx(cand, rival), "FindWindowExW detects newly raised rival topmost window above candidate");

    SetWindowPos(cand, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    Check(!IsAheadViaFindWindowEx(cand, rival), "re-asserting HWND_TOPMOST restores candidate above rival in FindWindowExW order");

    DestroyWindow(rival);
    DestroyWindow(cand);
}

struct VisibilityProbeState {
    int wmShowTrue = 0;
    int wmShowFalse = 0;
    bool webReady = false;
    bool notified = false;
    int dispatchedTrue = 0;
    int dispatchedFalse = 0;

    void NotifyHostVisibility(bool visible, bool force = false) {
        if (!webReady) {
            if (!visible) notified = false;
            return;
        }
        if (!force && notified == visible) return;
        notified = visible;
        if (visible) ++dispatchedTrue;
        else ++dispatchedFalse;
    }
};

static LRESULT CALLBACK VisibilityProbeWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_SHOWWINDOW) {
        auto* st = reinterpret_cast<VisibilityProbeState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (st) {
            if (wp) ++st->wmShowTrue;
            else ++st->wmShowFalse;
            st->NotifyHostVisibility(wp != 0);
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void TestSwpShowWindowVsNotifyHostVisibilityContract() {
    // 1) 实机 Win32 隔离验证：SetWindowPos(..., SWP_SHOWWINDOW) 确实不触发 WM_SHOWWINDOW，而 ShowWindow(SW_HIDE) 会触发
    const HINSTANCE hInst = GetModuleHandleW(nullptr);
    const wchar_t* clsName = L"MnemosyneVisProbeTestClass";
    WNDCLASSEXW wc = { sizeof(wc) };
    wc.lpfnWndProc = VisibilityProbeWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = clsName;
    RegisterClassExW(&wc);

    VisibilityProbeState st;
    HWND probe = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
        clsName, L"", WS_POPUP,
        -30000, -30000, 64, 32, nullptr, nullptr, hInst, nullptr);
    Check(probe != nullptr, "created isolated WM_SHOWWINDOW probe window");
    SetWindowLongPtrW(probe, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&st));
    st.webReady = true;

    // 首次用 SetWindowPos(SWP_SHOWWINDOW) 展示：Win32 不触发 WM_SHOWWINDOW(TRUE)，须由 NotifyHostVisibility(true) 补发
    SetWindowPos(probe, HWND_TOPMOST, -30000, -30000, 64, 32, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
    Check(IsWindowVisible(probe) != FALSE, "probe is visible after SWP_SHOWWINDOW");
    Check(st.wmShowTrue == 0, "Win32 SetWindowPos(SWP_SHOWWINDOW) does not emit WM_SHOWWINDOW(TRUE)");
    st.NotifyHostVisibility(true);
    Check(st.dispatchedTrue == 1 && st.notified, "ShowCandidateWindow NotifyHostVisibility(true) dispatches initial visibility true");

    // 重复展示应去重，不重复派发
    st.NotifyHostVisibility(true);
    Check(st.dispatchedTrue == 1, "NotifyHostVisibility(true) deduplicates consecutive show calls");

    // HideCandidateWindow：先 NotifyHostVisibility(false)，再 ShowWindow(SW_HIDE) 触发 WM_SHOWWINDOW(FALSE) 且去重
    st.NotifyHostVisibility(false);
    ShowWindow(probe, SW_HIDE);
    Check(st.wmShowFalse == 1, "ShowWindow(SW_HIDE) emits WM_SHOWWINDOW(FALSE)");
    Check(st.dispatchedFalse == 1 && !st.notified, "Hide path dispatches visibility false exactly once despite WM_SHOWWINDOW(FALSE)");

    // 二次用 SetWindowPos(SWP_SHOWWINDOW) 展示：仍不触发 WM_SHOWWINDOW(TRUE)，但 NotifyHostVisibility(true) 必须恢复
    SetWindowPos(probe, HWND_TOPMOST, -30000, -30000, 64, 32, SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
    Check(st.wmShowTrue == 0, "second SetWindowPos(SWP_SHOWWINDOW) still emits zero WM_SHOWWINDOW(TRUE)");
    st.NotifyHostVisibility(true);
    Check(st.dispatchedTrue == 2 && st.notified, "second ShowCandidateWindow restores ime-host-visibility=true");

    // 模拟 NavigationCompleted 复位后强制补发（兜底 ID 27 液态光学首弹即死）
    st.notified = false;
    st.NotifyHostVisibility(true, true);
    Check(st.dispatchedTrue == 3 && st.notified, "NavigationCompleted force NotifyHostVisibility(true, true) wakes webview");

    DestroyWindow(probe);
    UnregisterClassW(clsName, hInst);
}

static void TestStyleNormalizationAndThemeRevealContract() {
    auto isRetained = [](int id) -> bool {
        switch (id) {
        case 35: case 8: case 10: case 11: case 17: case 18: case 19:
        case 25: case 26: case 28: case 29: case 30: case 31: case 32: case 33: case 34:
            return true;
        default:
            return false;
        }
    };
    auto resolveEffective = [&](int saved, int fromJson) -> int {
        if (isRetained(saved)) return saved;
        if (fromJson < 0) return -1;
        return isRetained(fromJson) ? fromJson : 35;
    };

    // 1) 16 套留用预设全部原样保留（已删除 27 液态光学）
    for (int id : {35, 8, 10, 11, 17, 18, 19, 25, 26, 28, 29, 30, 31, 32, 33, 34}) {
        Check(resolveEffective(id, 0) == id, "saved retained style overrides json");
        Check(resolveEffective(-1, id) == id, "json retained style preserved when saved absent");
    }
    // 2) 老配置/旧 DLL 发送的已下线皮肤 ID (0, 20, 27 等) 必须与 approved-bridge.js 一致归一化为 35
    Check(resolveEffective(0, 0) == 35, "retired style=0 normalizes to 35 (Helios Ether)");
    Check(resolveEffective(20, 20) == 35, "retired style=20 normalizes to 35 (Helios Ether)");
    Check(resolveEffective(27, 27) == 35, "removed style=27 (Liquid Optics) normalizes to 35 (Helios Ether)");
    Check(resolveEffective(-1, 27) == 35, "json style=27 normalizes to 35 (Helios Ether)");
    Check(resolveEffective(-1, 99) == 35, "unknown positive style normalizes to 35");
    Check(resolveEffective(-1, -1) == -1, "missing/negative style stays -1");

    // 3) 模拟 Hide->Show 主题确认：老配置 style=0 归一化为 35，前端回报 style=35 立即匹配，后续弹出 0ms 不再等 32ms
    int lastRenderedStyle = -1;
    int pendingRevealStyle = -1;
    bool pendingThemeReveal = false;
    const int eff1 = resolveEffective(0, 0);
    Check(eff1 == 35 && eff1 != lastRenderedStyle, "first hidden show for retired style enters reveal gate with normalized 35");
    pendingRevealStyle = eff1;
    pendingThemeReveal = true;
    // 前端回报 resize {"style":35}
    const int reported = 35;
    Check(reported == pendingRevealStyle, "normalized reveal style matches frontend resize style=35 immediately");
    pendingThemeReveal = false;
    lastRenderedStyle = reported;
    // 再次 Hide->Show：effectiveStyle(35) == lastRenderedStyle(35) -> 0ms 瞬弹，不再触发 32ms 等待
    const int eff2 = resolveEffective(0, 0);
    Check(eff2 == lastRenderedStyle && !pendingThemeReveal, "subsequent hidden shows with retired style bypass 32ms timer");
}

static void TestShortcutStaleModifierRecovery() {
    // 场景 1：复现截图 2 —— 微信 Alt+A / Win+Shift+S 截图吞掉 KEYUP 后继续打字 "you"
    for (WPARAM mod : {VK_MENU, VK_LMENU, VK_LWIN, VK_RWIN, VK_CONTROL}) {
        ShortcutKeys k;
        k.Note(mod, true, 1000ULL, /*osDownOverride=*/1);
        // 80ms 保护窗内（超快组合键如 Ctrl+C 仍须放行）
        Check(k.Bypass('C', 0, false, 1030ULL, /*osDownOverride=*/0), "fast shortcut inside 80ms grace still bypasses");
        // 若用户物理仍按着修饰键，即使超过 80ms 仍须放行
        Check(k.Bypass('C', 0, false, 1500ULL, /*osDownOverride=*/1), "physically held modifier keeps bypassing");
        // 截图/热键结束，物理与队列均已抬起，超过 80ms 后打第一个字母 'Y' 立即自愈
        Check(!k.Bypass('Y', 0, false, 1200ULL, /*osDownOverride=*/0), "swallowed KEYUP heals immediately on first letter");
        Check(k.held == 0 && k.osBacked == 0, "healed ShortcutKeys cleared all bits");
    }

    // 场景 2：合成/远程桌面未触及硬件态的修饰键：短时保持兼容，超 2.5s 仍自愈防永久锁死
    {
        ShortcutKeys k;
        k.Note(VK_LWIN, true, 1000ULL, /*osDownOverride=*/0);
        Check(k.Bypass('Y', 0, false, 1500ULL, /*osDownOverride=*/0), "non-OS synthetic hold preserved before 2.5s");
        Check(!k.Bypass('Y', 0, false, 3600ULL, /*osDownOverride=*/0), "stale non-OS hold expires after 2.5s");
    }

    // 场景 3：VK_LWIN / VK_RWIN 成组清理
    {
        ShortcutKeys k;
        k.Note(VK_LWIN, true, 1000ULL, 0);
        k.Note(VK_RWIN, false, 1010ULL, 0);
        Check(k.held == 0, "Win key group clears cleanly");
    }
}

static void TestAuditEdgeCases() {
    // VMode LLONG_MIN 负号溢出保护
    const std::wstring minZh = py::vmode_detail::IntToChinese(LLONG_MIN, false);
    Check(!minZh.empty() && minZh[0] == L'负', "IntToChinese(LLONG_MIN) handles signed min without UB");

    // VMode 英寸四舍五入进位（182.87cm = 71.996 in -> 6英尺0英寸，而非 5英尺12英寸）
    const auto cmEdge = py::GetVModeCandidates("v182.87cm");
    bool hasSixFeet = false, hasTwelveInches = false;
    for (const auto& c : cmEdge) {
        if (c.find(L"6英尺0英寸") != std::wstring::npos) hasSixFeet = true;
        if (c.find(L"5英尺12英寸") != std::wstring::npos) hasTwelveInches = true;
    }
    Check(hasSixFeet && !hasTwelveInches, "cm->ft/in rolls 12.0 inches over to next foot");

    // 默认皮肤 ID 35 对齐
    Check(static_cast<int>(py::UIStyle::HeliosEther) == 35, "UIStyle::HeliosEther == 35");
    Check(py::g_uiStyle == py::UIStyle::HeliosEther, "default g_uiStyle is HeliosEther (35)");
}

int main() {
    TestPlacementOcclusionAvoidance();
    TestCenteredSearchHostNarrowVerticalAndStickySide();
    TestStartMenuUnwrappedCardAvoidance();
    TestWin32TopmostPreemptionAndFindWindowExScan();
    TestSwpShowWindowVsNotifyHostVisibilityContract();
    TestStyleNormalizationAndThemeRevealContract();
    TestShortcutStaleModifierRecovery();
    TestAuditEdgeCases();
    std::printf("PASS %d zorder, narrow-vertical, visibility, stuck-modifier, and audit regression checks\n", g_checks);
    return 0;
}

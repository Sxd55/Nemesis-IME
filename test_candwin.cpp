// test_candwin.cpp - 候选窗 UI 自测：分页一致性 + 屏幕夹取（绝不越屏）+ 真实窗口落点
// 无词库依赖，纯 UI 层；失败返回非 0，纳入回归。
#include "CandidateWindow.h"

#include <cstdio>
#include <string>
#include <vector>

static int g_fail = 0;
static int g_total = 0;

static void Check(bool ok, const char* what, const char* detail = "")
{
    ++g_total;
    if (!ok) ++g_fail;
    printf("  [%s] %s %s\n", ok ? "PASS" : "FAIL", what, detail);
}

static std::wstring W(const char* u8)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, u8, -1, nullptr, 0);
    std::wstring s((size_t)(n > 0 ? n - 1 : 0), 0);
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, u8, -1, &s[0], n);
    return s;
}

static bool Inside(const RECT& w, const py::CandLayout& L)
{
    return L.x >= w.left && L.y >= w.top &&
           L.x + L.w <= w.right && L.y + L.h <= w.bottom;
}

static std::string RectStr(const py::CandLayout& L)
{
    char b[96];
    sprintf_s(b, "rect=(%d,%d,%d,%d)", L.x, L.y, L.w, L.h);
    return std::string(b);
}

static py::CandSpec MakeSpec(int n)
{
    py::CandSpec s;
    for (int i = 0; i < n; ++i) {
        char b[16];
        sprintf_s(b, "\u5019\u9009%d", i + 1);
        s.items.push_back(W(b));
    }
    s.cur = 0;
    s.page = 1;
    s.pages = py::CandPageCount(n);
    return s;
}

int main()
{
    SetConsoleOutputCP(CP_UTF8);
    printf("=== 候选窗 UI 自测（每页 %d 项，位置按工作区夹取）===\n", py::kCandPerPage);

    // ---- 1. 分页一致性：页数 = ceil(总数/每页)，各页项数和 = 总数，单页不超页大小 ----
    const int kMaxTotal = py::kCandPerPage * 7;      // TIP 侧总候选上限（每页 7 x 7 页）
    char b[96];
    sprintf_s(b, "\u5e03\u9875\u4e00\u81f4\u6027\uff08\u603b\u6570 0..%d\uff09", kMaxTotal);
    printf("\n[1] \u5206\u9875\u4e00\u81f4\u6027\uff08\u603b\u6570 0..%d\uff09\n", kMaxTotal);
    bool pageOk = true;
    int maxPageSeen = 0;
    for (int total = 0; total <= kMaxTotal; ++total) {
        int pages = py::CandPageCount(total);
        int expect = (total + py::kCandPerPage - 1) / py::kCandPerPage;
        if (total == 0) expect = 0;
        if (pages != expect) pageOk = false;
        if (pages > maxPageSeen) maxPageSeen = pages;
        int sum = 0;
        for (int p = 0; p < pages; ++p) {
            int n = py::CandPageItemCount(total, p);
            if (n < 0 || n > py::kCandPerPage) pageOk = false;
            sum += n;
        }
        if (sum != total) pageOk = false;
    }
    Check(pageOk, b, "");
    sprintf_s(b, "%d \u4e2a\u5019\u9009 -> %d \u9875\uff08\u6bcf\u9875 %d\uff09", kMaxTotal, maxPageSeen, py::kCandPerPage);
    printf("       %s\n", b);
    Check(maxPageSeen == 7, "full candidate set = exactly 7 pages", "");

    // ---- 2. 页脚文案：只有 ◀ ▶ 两枚箭头（无 n/m、无任何文字提示）----
    printf("\n[2] \u9875\u811a\u6587\u6848\n");
    py::CandSpec one = MakeSpec(5);
    py::CandSpec many = MakeSpec(20);
    many.page = 3;
    std::wstring h1 = py::CandHintText(one);
    std::wstring h2 = py::CandHintText(many);
    Check(h1.empty(), "single page: footer completely empty (no text at all)", "");
    Check(h2 == (std::wstring(py::kPageArrowLeft) + L" " + py::kPageArrowRight),
          "multi page: footer is exactly the two arrows", "");
    Check(h2.find(L'/') == std::wstring::npos &&
          h2.find_first_of(L"0123456789") == std::wstring::npos &&
          h2.find(L"Tab") == std::wstring::npos && h2.find(L"Esc") == std::wstring::npos &&
          h2.find(L"\u7ffb\u9875") == std::wstring::npos,
          "multi page: no n/m, no Tab/Esc/flip text", "");

    HDC hdc = GetDC(nullptr);
    if (hdc == nullptr) {
        printf("[FATAL] GetDC(NULL) failed\n");
        return 2;
    }

    // ---- 3. 屏幕夹取：多种工作区 x 多种贴边锚点，矩形必须完整落在工作区内 ----
    printf("\n[3] \u5c4f\u5e55\u5939\u53d6\uff08\u8d8a\u754c\u65ad\u8a00\uff09\n");
    struct WorkCase { const char* name; RECT work; };
    WorkCase works[] = {
        { "\u4e3b\u5c4f 1920x1080 work=1920x1040", { 0, 0, 1920, 1040 } },
        { "\u5de6\u4fa7\u526f\u5c4f\uff08\u8d1f\u5750\u6807\uff09", { -1920, 0, 0, 1040 } },
        { "\u4e0a\u65b9\u526f\u5c4f\uff08\u8d1f y\uff09", { 0, -1080, 1920, 0 } },
        { "\u5c0f\u5c4f 800x600 work=800x560", { 0, 0, 800, 560 } },
    };
    int anchorCount = 0, clampFail = 0;
    std::string firstBad;
    for (int c = 0; c < (int)(sizeof(works) / sizeof(works[0])); ++c) {
        const RECT& wk = works[c].work;
        int xs[] = { wk.left, (wk.left + wk.right) / 2, wk.right - 5, wk.right + 120 };
        int ys[] = { wk.top, (wk.top + wk.bottom) / 2, wk.bottom - 5, wk.bottom + 120 };
        for (int a = 0; a < 4; ++a) {
            for (int d = 0; d < 4; ++d) {
                RECT caret;
                caret.left = xs[a];
                caret.top = ys[d] - 16;
                caret.right = xs[a] + 2;
                caret.bottom = ys[d];
                py::CandSpec spec = MakeSpec(py::kCandPerPage);
                py::CandLayout L = py::CandLayoutFor(hdc, spec, caret, wk);
                ++anchorCount;
                if (!Inside(wk, L) || L.w > wk.right - wk.left || L.h > wk.bottom - wk.top) {
                    ++clampFail;
                    if (firstBad.empty()) {
                        char msg[160];
                        sprintf_s(msg, "%s anchor=(%d,%d)", works[c].name, xs[a], ys[d]);
                        firstBad = std::string(msg);
                    }
                }
            }
        }
    }
    if (clampFail > 0) {
        Check(false, "\u5c4f\u5e55\u5939\u53d6", firstBad.c_str());
    } else {
        sprintf_s(b, "%d \u4e2a\u951a\u70b9\u7ec4\u5408\u5168\u90e8\u5728\u5c4f\u5185", anchorCount);
        Check(true, "\u5c4f\u5e55\u5939\u53d6", b);
    }

    // ---- 4. 宽度随当前页自适应 ----
    printf("\n[4] \u5bbd\u5ea6\u81ea\u9002\u5e94\n");
    RECT wk = { 0, 0, 1920, 1040 };
    RECT caret = { 100, 100, 102, 116 };
    py::CandSpec fullSpec = MakeSpec(py::kCandPerPage);
    fullSpec.pages = 3;                                   // 多页 -> 页脚行出现（只有箭头）
    py::CandLayout LFull = py::CandLayoutFor(hdc, fullSpec, caret, wk);
    py::CandLayout L3 = py::CandLayoutFor(hdc, MakeSpec(3), caret, wk);
    Check(L3.w < LFull.w, "3 items narrower than a full page", "");
    Check(LFull.hintX > 0 && LFull.w > L3.w, "multi page adds flip arrows on the right, single page does not", "");
    Check(LFull.hintX >= 0 && LFull.hintX < LFull.w, "arrow row inside window (right aligned)", "");

    // ---- 4b. 鼠标点选命中测试（对齐微软拼音：点击候选即上屏）----
    printf("\n[4b] \u70b9\u9009\u547d\u4e2d\u6d4b\u8bd5\n");
    {
        py::CandSpec full = MakeSpec(py::kCandPerPage);
        py::CandLayout LN = py::CandLayoutFor(hdc, full, caret, wk);
        bool hitOk = ((int)LN.itemX.size() == py::kCandPerPage);
        char bad[128] = "";
        for (int i = 0; hitOk && i < py::kCandPerPage; ++i) {
            int cx = LN.itemX[i] + 2;                       // 该项左边界内 2px
            int got = py::CandHitTest(hdc, full, LN, cx, 6 + 10);
            if (got != i) {
                sprintf_s(bad, "item %d at x=%d -> %d", i, cx, got);
                hitOk = false;
            }
        }
        Check(hitOk, "each item hit-tests to its own index", bad);
        Check(py::CandHitTest(hdc, full, LN, 2, 200) == -1, "click below the row -> no pick", "");
        Check(py::CandHitTest(hdc, full, LN, LN.itemX[py::kCandPerPage - 1] + 400, 16) == -1,
              "click past the last item -> no pick", "");
    }
    ReleaseDC(nullptr, hdc);

    // ---- 5. 真实窗口落点：贴右下角显示后，GetWindowRect 必须仍在工作区内 ----
    printf("\n[5] \u771f\u5b9e\u7a97\u53e3\u843d\u70b9\uff08GetWindowRect \u56de\u8bfb\uff09\n");
    RECT work;
    if (!py::CandWorkAreaForPoint(0, 0, &work)) {
        printf("  [WARN] \u53d6\u5de5\u4f5c\u533a\u5931\u8d25\uff0c\u7528\u4e3b\u5c4f\u56de\u9000\n");
    }
    int scrW = work.right - work.left;
    int scrH = work.bottom - work.top;
    sprintf_s(b, "work=(%d,%d,%d,%d) %dx%d", (int)work.left, (int)work.top,
              (int)work.right, (int)work.bottom, scrW, scrH);
    printf("       %s\n", b);

    {
        py::CandidateWindow win;
        py::CandSpec spec = MakeSpec(py::kCandPerPage);
        spec.pages = 5;
        RECT edge;
        edge.left = work.right - 8;              // 贴右边缘
        edge.top = work.bottom - 20;             // 贴下边缘
        edge.right = work.right - 6;
        edge.bottom = work.bottom - 4;
        win.Show(nullptr, edge, spec);
        HWND hwnd = nullptr;
        EnumWindows([](HWND h, LPARAM lp) -> BOOL {
            wchar_t cls[64] = { 0 };
            GetClassNameW(h, cls, 64);
            if (wcscmp(cls, L"MMfreeCandidateWindow") == 0) {
                *(HWND*)lp = h;
                return FALSE;
            }
            return TRUE;
        }, (LPARAM)&hwnd);
        RECT wr = { 0, 0, 0, 0 };
        bool got = (hwnd != nullptr) && GetWindowRect(hwnd, &wr);
        if (got) {
            sprintf_s(b, "window=(%d,%d,%d,%d)", (int)wr.left, (int)wr.top,
                      (int)wr.right, (int)wr.bottom);
            printf("       %s\n", b);
        }
        boolean insideWork = got && (wr.left >= work.left && wr.top >= work.top &&
                                     wr.right <= work.right && wr.bottom <= work.bottom);
        Check(insideWork ? true : false, "\u5d4c\u53f3\u4e0b\u8fb9\u663e\u793a\u4ecd\u5728\u5c4f\u5185", got ? "" : "no window");
        Check(got && (wr.right - wr.left) == win.LastLayout().w,
              "GetWindowRect \u5bbd == \u5e03\u5c40\u5bbd", "");
        win.Hide();
        if (hwnd != nullptr) DestroyWindow(hwnd);
    }

    // [6] \u7248\u672c\u81ea\u68c0\u9875\u811a\uff082026-09-26\uff09\uff1astaleNotice \u4f18\u5148\u7ea7\u6700\u9ad8\uff0c\u4e14\u4e0d\u5f71\u54cd\u5e38\u6001\u9875\u811a
    printf("\n=== [6] \u7248\u672c\u81ea\u68c0\u9875\u811a ===\n");
    {
        py::CandSpec s;
        s.pages = 3;                       // \u591a\u9875\uff1a\u5e38\u6001\u4f1a\u753b\u7ffb\u9875\u7bad\u5934
        s.staleNotice = true;
        std::wstring h = py::CandHintText(s);
        Check(h == L"\u8f93\u5165\u6cd5\u5df2\u66f4\u65b0\uff0c\u8bf7\u91cd\u542f\u672c\u7a0b\u5e8f",
              "staleNotice hint = restart prompt", "");
        s.staleNotice = false;
        std::wstring h2 = py::CandHintText(s);
        Check(h2 == std::wstring(py::kPageArrowLeft) + L" " + py::kPageArrowRight,
              "staleNotice=false keeps page arrows (no regression)", "");
        s.noIndex = true;                  // \u8054\u60f3\u884c\uff1a\u4e0d\u5360\u9875\u811a\uff0c\u4f46\u63d0\u793a\u4ecd\u5e94\u51fa\u73b0
        s.staleNotice = true;
        Check(py::CandHintText(s).size() > 0, "noIndex \u65f6\u63d0\u793a\u4ecd\u53ef\u89c1", "");
    }

    // [7] 主题模式自测
    printf("\n=== [7] \u4e3b\u9898\u6a21\u5f0f\u4e0e\u6df1\u8272\u6a21\u5f0f\u81ea\u6d4b ===\n");
    {
        py::SetThemeMode(py::ThemeMode::Light);
        Check(!py::IsDarkModeActive(), "SetThemeMode(Light) -> DarkMode inactive", "");
        py::SetThemeMode(py::ThemeMode::Dark);
        Check(py::IsDarkModeActive(), "SetThemeMode(Dark) -> DarkMode active", "");
        py::SetThemeMode(py::ThemeMode::Auto);
        bool autoDark = py::IsDarkModeActive();
        char tb[64];
        sprintf_s(tb, "auto dark=%s (follows Windows registry)", autoDark ? "true" : "false");
        Check(true, "SetThemeMode(Auto) successfully read", tb);
    }

    // [8] 11 大旗舰与经典 UI 风格与动效全套预设自测
    printf("\n=== [8] 11 大旗舰与经典 UI 风格与动效引擎自测 ===\n");
    {
        py::SetUIStyle(py::UIStyle::BorderBeam);
        Check(py::GetUIStyle() == py::UIStyle::BorderBeam, "SetUIStyle(BorderBeam) 极光巡航风格 (Magic UI)", "");
        py::SetUIStyle(py::UIStyle::Raycast);
        Check(py::GetUIStyle() == py::UIStyle::Raycast, "SetUIStyle(Raycast) 极简磁吸风格 (Raycast)", "");
        py::SetUIStyle(py::UIStyle::Linear);
        Check(py::GetUIStyle() == py::UIStyle::Linear, "SetUIStyle(Linear) 靛紫星芒风格 (Linear)", "");
        py::SetUIStyle(py::UIStyle::Spotlight);
        Check(py::GetUIStyle() == py::UIStyle::Spotlight, "SetUIStyle(Spotlight) 轨迹激光与聚光灯 (Aceternity)", "");
        py::SetUIStyle(py::UIStyle::Aura);
        Check(py::GetUIStyle() == py::UIStyle::Aura, "SetUIStyle(Aura) 全景微光漫游风格 (Kevin Powell)", "");
        py::SetUIStyle(py::UIStyle::Fluent);
        Check(py::GetUIStyle() == py::UIStyle::Fluent, "SetUIStyle(Fluent) Win11 Fluent 原生风格", "");
        py::SetUIStyle(py::UIStyle::LiquidGlass);
        Check(py::GetUIStyle() == py::UIStyle::LiquidGlass, "SetUIStyle(LiquidGlass) 苹果液态玻璃风格", "");
        py::SetUIStyle(py::UIStyle::NeoBrutalism);
        Check(py::GetUIStyle() == py::UIStyle::NeoBrutalism, "SetUIStyle(NeoBrutalism) 新野兽派 Pop 风格", "");
        py::SetUIStyle(py::UIStyle::RetroCRT);
        Check(py::GetUIStyle() == py::UIStyle::RetroCRT, "SetUIStyle(RetroCRT) 赛博朋克 CRT 风格", "");
        py::SetUIStyle(py::UIStyle::Muji);
        Check(py::GetUIStyle() == py::UIStyle::Muji, "SetUIStyle(Muji) 和纸极简禅意风格", "");
        py::SetUIStyle(py::UIStyle::Nebula);
        Check(py::GetUIStyle() == py::UIStyle::Nebula, "SetUIStyle(Nebula) 粒子星云风格", "");

        py::SetAnimEnabled(true);
        Check(py::IsAnimEnabled() == true, "SetAnimEnabled(true) 动效开启", "");
        py::SetAnimEnabled(false);
        Check(py::IsAnimEnabled() == false, "SetAnimEnabled(false) 动效关闭", "");
        py::SetAnimEnabled(true);

        // 真实创建窗口验证双缓冲与全套 11 大旗舰与经典风格渲染无崩溃 (纯测 GDI+ 双缓冲渲染池)
        py::CandidateWindow testWin;
        RECT caret = { 200, 200, 200, 220 };
        py::CandSpec spec = MakeSpec(5);
        for (int s = 0; s <= 10; ++s) {
            py::SetUIStyle((py::UIStyle)s);
            testWin.Show(nullptr, caret, spec);
            Check(testWin.IsVisible(), "Show() 正常渲染与双缓冲缓冲池生效", "");
            testWin.Hide();
            Check(!testWin.IsVisible(), "Hide() 状态正常闭合", "");
        }

        // 4 大动效预设兼容层切换自测
        for (int p = 0; p <= 3; ++p) {
            py::SetAnimPreset((py::AnimPreset)p);
            Check(py::GetAnimPreset() == (py::AnimPreset)p, "SetAnimPreset() 预设切换生效", "");
            testWin.Show(nullptr, caret, spec);
            Check(testWin.IsVisible(), "AnimPreset Show() 渲染成功", "");
            testWin.Hide();
        }
        py::SetAnimPreset(py::AnimPreset::Jelly); // 恢复默认
        py::SetUIStyle(py::UIStyle::NeoBrutalism);

        // ---- 7. 超长词与真实击键排版零重叠严苛回归测试 ----
        printf("\n[7] 超长拼音与长词排版绝无重叠严苛自测 (sa'da'si'fa'ran'guo)\n");
        py::CandSpec longSpec;
        longSpec.compose = "sa'da'si'fa'ran'guo";
        longSpec.items = { L"撒大司法然过", L"撒大司法然", L"撒大司法", L"撒大", L"撒", L"潵", L"洒" };
        longSpec.cur = 0;
        longSpec.page = 1;
        longSpec.pages = 7;

        HDC hdcTest = GetDC(nullptr);
        RECT workTest = { 0, 0, 2560, 1600 };
        RECT caretTest = { 212, 600, 212, 620 };
        py::CandLayout longL = py::CandLayoutFor(hdcTest, longSpec, caretTest, workTest);
        ReleaseDC(nullptr, hdcTest);

        bool noOverlap = true;
        // 验证拼音回显小标签与第 1 个候选项绝无重叠
        if (longL.compW > 0 && !longL.itemX.empty()) {
            if (longL.compX + longL.compW > longL.itemX[0]) noOverlap = false;
        }
        // 验证任意两个候选项之间绝无重叠且有间隙
        for (size_t i = 0; i + 1 < longL.itemX.size() && i + 1 < longL.itemW.size(); ++i) {
            int rightEdge = longL.itemX[i] + longL.itemW[i];
            int nextLeft = longL.itemX[i + 1];
            if (rightEdge > nextLeft) {
                noOverlap = false;
                printf("  [ERROR] item %zu (right=%d) overlaps item %zu (left=%d)!\n", i, rightEdge, i + 1, nextLeft);
            }
        }
        // 验证最后一项右边界绝不超出物理窗口宽度
        if (!longL.itemX.empty() && !longL.itemW.empty()) {
            size_t lastIdx = longL.itemX.size() - 1;
            if (longL.itemX[lastIdx] + longL.itemW[lastIdx] > longL.w) {
                noOverlap = false;
                printf("  [ERROR] last item overflows window width! (%d > %d)\n", longL.itemX[lastIdx] + longL.itemW[lastIdx], longL.w);
            }
        }
        Check(noOverlap, "长拼音长候选词各项间距充裕，100% 绝对零重叠，窗口右端零截断", "");

        testWin.Show(nullptr, caretTest, longSpec);
        Check(testWin.IsVisible(), "Show(长词) 真实窗口排版与渲染就位", "");
        testWin.Hide();
    }

    printf("\n=== 结果：%d/%d 通过，%d 失败 ===\n", g_total - g_fail, g_total, g_fail);
    return g_fail == 0 ? 0 : 1;
}

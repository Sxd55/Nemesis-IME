// Synthetic, isolated host routing checks. No installed TIP/WebView is contacted.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cwctype>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>

static std::wstring testRoot;
static HRESULT TestFolderPath(HWND, int, HANDLE, DWORD, LPWSTR result) {
    return wcscpy_s(result, MAX_PATH, testRoot.c_str()) == 0 ? S_OK : E_FAIL;
}
// Log/config paths in the included host resolve only within our unique temp root.
#define SHGetFolderPathW TestFolderPath
#define wWinMain UnusedHostEntryPoint
#include "../MMfreeWebUI.cpp"
#undef wWinMain
#undef SHGetFolderPathW

static int assertions = 0;
static void Check(bool condition, const char* message) {
    ++assertions;
    if (!condition) throw std::runtime_error(message);
}
struct Receipt { HWND hwnd; UINT event; WPARAM argument; LPARAM session; };
static std::vector<Receipt> receipts;
static LRESULT CALLBACK TestWindowProc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
    if (message == s_uMsgPick || message == s_uMsgPage || message == s_uMsgUndoLearning) {
        receipts.push_back({hwnd, message, wp, lp});
        return 0;
    }
    return DefWindowProcW(hwnd, message, wp, lp);
}
static void Drain() {
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}
static LRESULT ShowFor(HWND owner, unsigned session) {
    const std::wstring state = L"10|20|{\"items\":[\"synthetic\"],\"undoAvailable\":true,\"undoToken\":77,\"caretTop\":0,\"session\":" +
        std::to_wstring(session) + L"}";
    COPYDATASTRUCT data{1, static_cast<DWORD>((state.size() + 1) * sizeof(wchar_t)),
        const_cast<wchar_t*>(state.c_str())};
    return WndProc(g_hwnd, WM_COPYDATA, reinterpret_cast<WPARAM>(owner),
        reinterpret_cast<LPARAM>(&data));
}
static LRESULT HideFor(HWND owner) {
    COPYDATASTRUCT data{2, 0, nullptr};
    return WndProc(g_hwnd, WM_COPYDATA, reinterpret_cast<WPARAM>(owner),
        reinterpret_cast<LPARAM>(&data));
}
static std::wstring Event(const wchar_t* action, unsigned session, unsigned epoch,
    const wchar_t* argument = L"\"index\":1") {
    return L"{\"action\":\"" + std::wstring(action) + L"\"," + argument +
        L",\"session\":" + std::to_wstring(session) + L",\"hostRoute\":" +
        std::to_wstring(epoch) + L"}";
}
int wmain() {
    HWND ownerA = nullptr, ownerB = nullptr, witness = nullptr;
    try {
        wchar_t temp[MAX_PATH];
        Check(GetTempPathW(MAX_PATH, temp) != 0, "temporary directory");
        testRoot = std::wstring(temp) + L"mnemosyne-route-test-" + std::to_wstring(GetCurrentProcessId());
        Check(CreateDirectoryW(testRoot.c_str(), nullptr) != 0, "unique test directory");
        Check(CreateDirectoryW((testRoot + L"\\MMfreeIME").c_str(), nullptr) != 0, "isolated host directory");
        const HWND foreground = GetForegroundWindow();
        WNDCLASSW klass{};
        klass.hInstance = GetModuleHandleW(nullptr);
        klass.lpszClassName = L"MnemosyneIsolatedCandidateRouteTest";
        klass.lpfnWndProc = TestWindowProc;
        Check(RegisterClassW(&klass) != 0, "test window class");
        auto create = [&]() { return CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
            klass.lpszClassName, L"Synthetic route test", WS_POPUP,
            -32000, -32000, 2, 2, nullptr, nullptr, klass.hInstance, nullptr); };
        g_hwnd = create(); ownerA = create(); ownerB = create(); witness = create();
        Check(g_hwnd && ownerA && ownerB && witness, "isolated windows");
        ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
        Check(IsWindowVisible(g_hwnd), "offscreen host visible without focus");

        Check(JsonUnsigned(L"{\"session\" : 4294967295}", L"session") == UINT32_MAX, "uint32 maximum");
        for (const auto* json : {L"{}", L"{\"session\":-1}", L"{\"session\":4294967296}",
            L"{\"session\":1.5}", L"{\"session\":\"2\"}", L"{\"session\":2x}"})
            Check(JsonUnsigned(json, L"session") == 0, "invalid route number rejected");
        Check(ShowFor(ownerA, 7) == TRUE, "owner A show");
        const unsigned epochA = g_candidateRoute.epoch;
        Check(g_pendingState.find(L"synthetic") != std::wstring::npos, "pending state kept before WebView init");
        auto pick = Event(L"pick", 7, epochA);
        OnWebMessageReceived(pick.c_str()); Drain();
        Check(receipts.size() == 1 && receipts.back().hwnd == ownerA &&
            receipts.back().event == s_uMsgPick && receipts.back().argument == 1 &&
            receipts.back().session == 7, "pick delivered exactly once to owner A");
        Check(IsWindowVisible(g_hwnd), "host does not hide before TSF success receipt");
        auto page = Event(L"pageRequested", 7, epochA, L"\"delta\":-1");
        OnWebMessageReceived(page.c_str()); Drain();
        Check(receipts.size() == 2 && receipts.back().hwnd == ownerA &&
            receipts.back().event == s_uMsgPage && static_cast<INT_PTR>(receipts.back().argument) == -1,
            "page delivered only to owner A");
        Check(ShowFor(ownerB, 7) == TRUE, "owner B may reuse the same local session");
        const unsigned epochB = g_candidateRoute.epoch;
        Check(epochB != epochA, "host epoch changes across owner takeover");
        OnWebMessageReceived(pick.c_str()); Drain();
        Check(receipts.size() == 2, "old DOM pick cannot target owner B");
        Check(HideFor(ownerA) == FALSE && IsWindowVisible(g_hwnd), "old owner cannot hide new owner");
        pick = Event(L"pick", 7, epochB);
        OnWebMessageReceived(pick.c_str()); Drain();
        Check(receipts.size() == 3 && receipts.back().hwnd == ownerB, "new DOM pick targets owner B");
        for (const auto* argument : {L"\"index\":-1", L"\"index\":9"}) {
            auto invalid = Event(L"pick", 7, epochB, argument);
            OnWebMessageReceived(invalid.c_str());
        }
        auto staleSession = Event(L"pick", 6, epochB);
        OnWebMessageReceived(staleSession.c_str());
        OnWebMessageReceived(L"{\"action\":\"pick\",\"index\":1}"); Drain();
        Check(receipts.size() == 3, "invalid index or missing/stale session ignored");
        const int priorWidth = g_cssW;
        auto oldResize = Event(L"resize", 7, epochA, L"\"width\":12,\"height\":12,\"visible\":false");
        OnWebMessageReceived(oldResize.c_str());
        OnWebMessageReceived(L"{\"action\":\"resize\",\"width\":12,\"height\":12,\"visible\":false}");
        Check(IsWindowVisible(g_hwnd) && g_cssW == priorWidth, "stale or boot resize cannot hide/resize current owner");
        auto currentResize = Event(L"resize", 7, epochB, L"\"width\":12,\"height\":12,\"visible\":true");
        OnWebMessageReceived(currentResize.c_str());
        Check(g_cssW == 12 && g_cssH == 12 && IsWindowVisible(g_hwnd), "current rendered route controls size");
        ShowWindow(g_hwnd, SW_HIDE);
        OnWebMessageReceived(currentResize.c_str());
        Check(IsWindowVisible(g_hwnd), "current visible measurement honors native show intent");
        Check(HideFor(ownerB) == TRUE && !IsWindowVisible(g_hwnd) && g_pendingState.empty(),
            "owner hide clears pending initialization and visibility");
        OnWebMessageReceived(pick.c_str()); Drain();
        Check(receipts.size() == 3, "hidden candidate rejects pending clicks");
        OnWebMessageReceived(currentResize.c_str());
        Check(!IsWindowVisible(g_hwnd), "late resize cannot revive hidden owner");

        ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
        Check(ShowFor(nullptr, 0) == TRUE, "legacy display probe still accepted");
        auto legacy = Event(L"pick", 0, g_candidateRoute.epoch);
        OnWebMessageReceived(legacy.c_str()); Drain();
        Check(receipts.size() == 3, "legacy display without owner cannot broadcast picks");
        COPYDATASTRUCT malformed{1, 3, const_cast<wchar_t*>(L"x")};
        const auto priorEpoch = g_candidateRoute.epoch;
        WndProc(g_hwnd, WM_COPYDATA, reinterpret_cast<WPARAM>(ownerA), reinterpret_cast<LPARAM>(&malformed));
        Check(g_candidateRoute.epoch == priorEpoch, "odd-size copydata rejected");
        wchar_t unterminated[] = {L'1',L'|',L'2',L'|'};
        malformed = {1, sizeof(unterminated), unterminated};
        WndProc(g_hwnd, WM_COPYDATA, reinterpret_cast<WPARAM>(ownerA), reinterpret_cast<LPARAM>(&malformed));
        Check(g_candidateRoute.epoch == priorEpoch, "unterminated copydata rejected");
        Check(ShowFor(ownerA,14)==TRUE,"undo command owner show");
        const auto undoEpoch=g_candidateRoute.epoch;const auto priorUndo=receipts.size();
        auto invalidUndo=Event(L"undoLearning",14,undoEpoch,L"\"undoToken\":78");
        OnWebMessageReceived(invalidUndo.c_str());Drain();Check(receipts.size()==priorUndo,"wrong undo token rejected");
        auto oldUndo=Event(L"undoLearning",13,undoEpoch,L"\"undoToken\":77");
        OnWebMessageReceived(oldUndo.c_str());Drain();Check(receipts.size()==priorUndo,"wrong undo candidate session rejected");
        auto undo=Event(L"undoLearning",14,undoEpoch,L"\"undoToken\":77");
        OnWebMessageReceived(undo.c_str());Drain();Check(receipts.size()==priorUndo+1&&receipts.back().hwnd==ownerA&&receipts.back().event==s_uMsgUndoLearning&&receipts.back().argument==77,"undo targets matching owner and receipt");
        ShowFor(ownerB,14);OnWebMessageReceived(undo.c_str());Drain();Check(receipts.size()==priorUndo+1,"old owner undo cannot affect takeover");
        CandidateRouteState wrapped;
        wrapped.epoch = UINT32_MAX;
        wrapped.Show(1, 1);
        Check(wrapped.epoch == 1 && wrapped.Accept(1, 1), "epoch zero skipped on wrap");
        Check(GetForegroundWindow() == foreground, "test does not steal foreground focus");
        printf("PASS: %d candidate route assertions; isolated windows only.\n", assertions);
    } catch (const std::exception& error) {
        fprintf(stderr, "FAIL after %d assertions: %s\n", assertions, error.what());
        for (HWND window : {g_hwnd, ownerA, ownerB, witness}) if (window) DestroyWindow(window);
        if (!testRoot.empty()) std::filesystem::remove_all(testRoot);
        return 1;
    }
    for (HWND window : {g_hwnd, ownerA, ownerB, witness}) if (window) DestroyWindow(window);
    std::filesystem::remove_all(testRoot);
    return 0;
}

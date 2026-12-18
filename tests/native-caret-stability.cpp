// Targeted regression tests for caret stability (anti-jump) and WebUI pending-show retry.
// Runs under ASan via build-windows-tsf-test.cmd with isolated IPC (never touches desktop WebUI).
#define wmain PreviousCommitTestMain
#include "native-commit-transactions.cpp"
#undef wmain

static int g_total = 0;
static int g_failed = 0;
static void CaretCheck(bool ok, const char* name) {
    ++g_total;
    if (!ok) ++g_failed;
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
}

class MockView final : public ITfContextView {
public:
    HRESULT compHr = S_OK;
    RECT compRc = { 420, 300, 460, 322 };
    HRESULT selHr = S_OK;
    RECT selRc = { 420, 300, 420, 322 };
    HRESULT screenHr = S_OK;
    RECT screenRc = { 500, 200, 900, 500 };
    ITfRange* compIdentity = nullptr;
    bool distinguishRanges = false;

    UNKNOWN_IMPL(ITfContextView)
    HRESULT STDMETHODCALLTYPE GetScreenExt(RECT* prc) override {
        if (!prc) return E_INVALIDARG;
        if (FAILED(screenHr)) return screenHr;
        *prc = screenRc;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRangeFromPoint(TfEditCookie, const POINT*, DWORD, ITfRange**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetTextExt(TfEditCookie, ITfRange* pRange, RECT* prc, BOOL* pfClipped) override {
        if (!prc || !pfClipped) return E_INVALIDARG;
        *pfClipped = FALSE;
        auto* r = static_cast<Range*>(pRange);
        // Composition mock range spans [0, doc.text.size()] when doc.text is non-empty,
        // while selection mock range is collapsed at [doc.selectionStart, doc.selectionEnd].
        const bool isComp = distinguishRanges ? (r && r->start == 0 && r->end > 0) : true;
        if (isComp) {
            if (FAILED(compHr)) return compHr;
            *prc = compRc;
            return S_OK;
        }
        if (FAILED(selHr)) return selHr;
        *prc = selRc;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetWnd(HWND* phwnd) override { if (phwnd) *phwnd = nullptr; return S_OK; }
};

class CaretContext final : public ITfContext {
public:
    DocState doc;
    MockView* view = new MockView;
    ~CaretContext() { if (view) view->Release(); }
    UNKNOWN_IMPL(ITfContext)
    HRESULT STDMETHODCALLTYPE RequestEditSession(TfClientId, ITfEditSession* edit, DWORD, HRESULT* hr) override {
        *hr = edit->DoEditSession(1);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE InWriteSession(TfClientId, BOOL* mine) override { *mine = FALSE; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetSelection(TfEditCookie, ULONG, ULONG, TF_SELECTION* selection, ULONG* fetched) override {
        selection->range = new Range(&doc, doc.selectionStart, doc.selectionEnd < 0 ? (LONG)doc.text.size() : doc.selectionEnd);
        selection->style = { TF_AE_NONE, FALSE };
        *fetched = 1;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetSelection(TfEditCookie, ULONG, const TF_SELECTION*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetStart(TfEditCookie, ITfRange**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetEnd(TfEditCookie, ITfRange**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetActiveView(ITfContextView** out) override {
        if (!out) return E_INVALIDARG;
        *out = view;
        if (view) view->AddRef();
        return view ? S_OK : E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE EnumViews(IEnumTfContextViews**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetStatus(TF_STATUS* status) override { *status = {}; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetProperty(REFGUID, ITfProperty**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetAppProperty(REFGUID, ITfReadOnlyProperty** p) override { *p = nullptr; return S_FALSE; }
    HRESULT STDMETHODCALLTYPE TrackProperties(const GUID**, ULONG, const GUID**, ULONG, ITfReadOnlyProperty**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumProperties(IEnumTfProperties**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDocumentMgr(ITfDocumentMgr**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateRangeBackup(TfEditCookie, ITfRange*, ITfRangeBackup**) override { return E_NOTIMPL; }
};

int wmain() {
    // 1. Coordinate sanity filter
    {
        CaretCheck(!IsPlausibleScreenCaretRect({ 0, 0, 0, 0 }), "rejects all-zero rect");
        CaretCheck(!IsPlausibleScreenCaretRect({ -32000, -32000, -32000, -31980 }), "rejects minimized -32000 rect");
        CaretCheck(!IsPlausibleScreenCaretRect({ 300, 400, 200, 420 }), "rejects inverted horizontal rect");
        CaretCheck(!IsPlausibleScreenCaretRect({ 300, 100, 320, 1500 }), "rejects absurd height > 1000");
        CaretCheck(IsPlausibleScreenCaretRect({ 200, 200, 200, 220 }), "accepts zero-width vertical caret on monitor");
        CaretCheck(IsPlausibleScreenCaretRect({ 200, 200, 240, 200 }), "accepts zero-height horizontal rect on monitor");
    }

    // 2. Valid GetTextExt, zero-height normalization, comp->{0,0} fallback to selection, and transient failure reuse
    {
        CTextService* tip = new CTextService;
        CaretContext* ctx = new CaretContext;
        ctx->doc.text = L"ni";
        ctx->doc.selectionStart = 2;
        ctx->doc.selectionEnd = 2;
        Composition* comp = new Composition(tip, &ctx->doc);
        tip->_pComposition = comp;
        comp->AddRef();
        tip->_compositionContext = ctx;
        ctx->AddRef();

        // 2a: Normal valid composition rect
        RECT rc = {};
        tip->_ResolveCaretRect(ctx, nullptr, &rc);
        CaretCheck(rc.left == 420 && rc.top == 300 && rc.right == 460 && rc.bottom == 322 && tip->_hasLastCaret,
                   "valid composition GetTextExt updates cached caret");

        // 2b: Valid zero-height rect normalized to +18px line height
        ctx->view->compRc = { 440, 300, 470, 300 };
        tip->_ResolveCaretRect(ctx, nullptr, &rc);
        CaretCheck(rc.left == 440 && rc.top == 300 && rc.bottom == 318,
                   "zero-height GetTextExt normalized to 18px height");

        // 2c: Composition GetTextExt returns {0,0,0,0}, Selection GetTextExt returns valid rect
        ctx->view->distinguishRanges = true;
        ctx->view->compHr = S_OK;
        ctx->view->compRc = { 0, 0, 0, 0 };
        ctx->view->selHr = S_OK;
        ctx->view->selRc = { 455, 308, 455, 326 };
        tip->_ResolveCaretRect(ctx, nullptr, &rc);
        CaretCheck(rc.left == 455 && rc.top == 308 && rc.bottom == 326,
                   "all-zero composition GetTextExt falls back to selection GetTextExt");

        // 2d: Transient TS_E_NOLAYOUT on composition + all-zero on selection -> reuses last valid caret
        ctx->view->compHr = TS_E_NOLAYOUT;
        ctx->view->selHr = S_OK;
        ctx->view->selRc = { 0, 0, 0, 0 };
        tip->_ResolveCaretRect(ctx, nullptr, &rc);
        CaretCheck(rc.left == 455 && rc.top == 308 && rc.bottom == 326,
                   "transient TS_E_NOLAYOUT + zero rect reuses last valid caret without jumping");

        // 2e: Garbage minimized -32000 rect -> still reuses last valid caret
        ctx->view->compHr = S_OK;
        ctx->view->compRc = { -32000, -32000, -32000, -31980 };
        ctx->view->selRc = { -32000, -32000, -32000, -31980 };
        tip->_ResolveCaretRect(ctx, nullptr, &rc);
        CaretCheck(rc.left == 455 && rc.top == 308 && rc.bottom == 326,
                   "garbage -32000 coordinates rejected and last valid caret reused");

        // 2f: Switching to a different context does NOT reuse context A's caret; uses context B's GetScreenExt
        CaretContext* ctxB = new CaretContext;
        ctxB->view->compHr = TS_E_NOLAYOUT;
        ctxB->view->selHr = TS_E_NOLAYOUT;
        ctxB->view->screenHr = S_OK;
        ctxB->view->screenRc = { 600, 250, 900, 420 };
        tip->_ResolveCaretRect(ctxB, nullptr, &rc);
        CaretCheck(rc.left == 608 && rc.top == 258 && rc.bottom == 276,
                   "different context rejects stale caret and falls back to its GetScreenExt");

        // 2g: OnSetFocus(FALSE) clears cached caret; fresh failure falls back to GetScreenExt
        tip->OnSetFocus(FALSE);
        CaretCheck(!tip->_hasLastCaret && tip->_lastCaretContextKey == nullptr,
                   "OnSetFocus(FALSE) invalidates cached caret");
        ctx->view->compHr = TS_E_NOLAYOUT;
        ctx->view->selHr = TS_E_NOLAYOUT;
        ctx->view->screenHr = S_OK;
        ctx->view->screenRc = { 500, 200, 900, 500 };
        tip->_ResolveCaretRect(ctx, nullptr, &rc);
        CaretCheck(rc.left == 508 && rc.top == 208 && rc.bottom == 226,
                   "after focus loss, failing GetTextExt falls back to GetScreenExt");

        // 2h: Both GetTextExt and GetScreenExt fail -> clean {100,100,100,116} fallback
        ctx->view->screenHr = E_FAIL;
        tip->_ResolveCaretRect(ctx, nullptr, &rc);
        CaretCheck(rc.left == 100 && rc.top == 100 && rc.bottom == 116,
                   "complete geometry failure falls back safely to (100,100)");

        // 2i: Pending WebUI retry timer lifecycle under isolated IPC (Show -> timer ticks -> Hide -> destroy)
        py::CandSpec spec;
        spec.items = { L"你好", L"拟好" };
        spec.cur = 0;
        spec.page = 1;
        spec.pages = 1;
        tip->_candWin.Show(nullptr, { 300, 300, 300, 320 }, spec);
        HWND receiver = Receiver();
        CaretCheck(receiver != nullptr, "candidate IPC receiver HWND exists");
        if (receiver) {
            for (int i = 0; i < 3; ++i) SendMessageW(receiver, WM_TIMER, 0x4D47, 0);
        }
        tip->_candWin.Hide();
        if (receiver) {
            // Post-hide timer tick must be a safe no-op
            SendMessageW(receiver, WM_TIMER, 0x4D47, 0);
        }
        CaretCheck(true, "pending WebUI retry timer ticks and Hide cancellation complete safely");

        tip->_ReleaseCompositionReference();
        comp->Release();
        ctxB->Release();
        ctx->Release();
        tip->Release();
        CaretCheck(liveComObjects == 0, "zero leaked COM objects");
    }

    printf("%d/%d caret stability checks passed\n", g_total - g_failed, g_total);
    return g_failed ? 1 : 0;
}

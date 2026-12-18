// Native TSF input indicator. Windows owns its position, theme and DPI scaling.
// Uses documented GUID_LBI_INPUTMODE / ITfLangBarItemButton, not a second tray app.
#pragma once
#include "Globals.h"
#include "editable-context.h"
#include <ctfutb.h>
#include <ctffunc.h>
#include <oleauto.h>
#include <olectl.h>
#include <strsafe.h>

class InputModeIndicator final : public ITfLangBarItemButton, public ITfSource,
    public ITfCompartmentEventSink, public ITfThreadMgrEventSink {
public:
    using ChangeMode = bool (*)(void*, bool, ITfContext*);
    InputModeIndicator(void* owner, ChangeMode change, bool english)
        : _owner(owner), _change(change), _english(english) { InterlockedIncrement(&g_cRefDll); }
    STDMETHODIMP QueryInterface(REFIID iid, void** out) override {
        if (!out) return E_INVALIDARG;
        *out = nullptr;
        if (iid == IID_IUnknown || iid == IID_ITfLangBarItem || iid == IID_ITfLangBarItemButton)
            *out = static_cast<ITfLangBarItemButton*>(this);
        else if (iid == IID_ITfSource) *out = static_cast<ITfSource*>(this);
        else if (iid == IID_ITfCompartmentEventSink) *out = static_cast<ITfCompartmentEventSink*>(this);
        else if (iid == IID_ITfThreadMgrEventSink) *out = static_cast<ITfThreadMgrEventSink*>(this);
        else return E_NOINTERFACE;
        AddRef(); return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&_refs); }
    STDMETHODIMP_(ULONG) Release() override { const LONG n = InterlockedDecrement(&_refs); if (!n) delete this; return n; }

    HRESULT Attach(ITfThreadMgr* manager, TfClientId client) {
        if (!manager || _manager || !_owner) return E_INVALIDARG;
        _manager = manager; _manager->AddRef(); _client = client;
        HRESULT hr = manager->QueryInterface(IID_ITfLangBarItemMgr, reinterpret_cast<void**>(&_items));
        if (FAILED(hr) || !_items) { Disconnect(); return FAILED(hr) ? hr : E_NOINTERFACE; }
        hr = _items->AddItem(static_cast<ITfLangBarItemButton*>(this));
        if (FAILED(hr)) { Disconnect(); return hr; }
        _added = true;
        _threadEvents.Connect(manager, IID_ITfThreadMgrEventSink, static_cast<ITfThreadMgrEventSink*>(this));
        ConnectCompartment(manager, GUID_COMPARTMENT_KEYBOARD_OPENCLOSE, _open, _openEvents);
        ConnectCompartment(manager, GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION, _conversion, _conversionEvents);
        ConnectCompartment(manager, GUID_COMPARTMENT_KEYBOARD_DISABLED, _threadDisabled, _threadDisabledEvents);
        ConnectCompartment(manager, GUID_COMPARTMENT_EMPTYCONTEXT, _threadEmpty, _threadEmptyEvents);
        RefreshContext();
        LONG open = 1, conversion = TF_CONVERSIONMODE_NATIVE;
        const bool hasOpen = Read(_open, open), hasConversion = Read(_conversion, conversion);
        const bool english = (hasOpen && !open) || (hasConversion && !(conversion & TF_CONVERSIONMODE_NATIVE));
        if (hasOpen || hasConversion) AcceptExternal(english);
        else PublishMode();
        Notify(TF_LBI_BTNALL | TF_LBI_STATUS);
        return S_OK;
    }
    // Clear the borrowed owner before unadvising. A shell-held late callback is inert.
    void Disconnect() {
        _owner = nullptr; _change = nullptr; _foreground = false;
        _threadEvents.Reset();
        ClearContext();
        _openEvents.Reset(); _conversionEvents.Reset();
        _threadDisabledEvents.Reset(); _threadEmptyEvents.Reset();
        Drop(_open); Drop(_conversion); Drop(_threadDisabled); Drop(_threadEmpty);
        if (_items && _added) { _added = false; _items->RemoveItem(static_cast<ITfLangBarItemButton*>(this)); }
        Drop(_items); Drop(_manager); Drop(_sink);
        _sinkCookie = TF_INVALID_COOKIE; _client = TF_CLIENTID_NULL;
    }
    void SetEnglish(bool english) {
        const bool changed = _english != english; _english = english;
        PublishMode();
        if (changed) Notify(TF_LBI_BTNALL);
    }
    void SetForeground(bool foreground) {
        _foreground = foreground;
        RefreshContext(); Notify(TF_LBI_STATUS);
    }
    void RefreshContext() {
        if (!_manager || _refreshing) return;
        _refreshing = true;
        ITfDocumentMgr* document = nullptr; ITfContext* context = nullptr;
        if (SUCCEEDED(_manager->GetFocus(&document)) && document) document->GetTop(&context);
        Drop(document);
        if (context != _context) {
            ClearContext(); _context = context; context = nullptr;
            if (_context) {
                ConnectCompartment(_context, GUID_COMPARTMENT_KEYBOARD_DISABLED, _contextDisabled, _contextDisabledEvents);
                ConnectCompartment(_context, GUID_COMPARTMENT_EMPTYCONTEXT, _contextEmpty, _contextEmptyEvents);
            }
        }
        Drop(context); _refreshing = false;
    }
    STDMETHODIMP GetInfo(TF_LANGBARITEMINFO* info) override {
        if (!info) return E_INVALIDARG;
        *info = {}; info->clsidService = CLSID_TextService; info->guidItem = GUID_LBI_INPUTMODE;
        info->dwStyle = TF_LBI_STYLE_BTN_BUTTON | TF_LBI_STYLE_TEXTCOLORICON;
        StringCchCopyW(info->szDescription, ARRAYSIZE(info->szDescription), L"Mnemosyne 中英切换");
        return S_OK;
    }
    STDMETHODIMP GetStatus(DWORD* status) override {
        if (!status) return E_INVALIDARG;
        RefreshContext();
        *status = (_hidden ? TF_LBI_STATUS_HIDDEN : 0) | (CanClick() ? 0 : TF_LBI_STATUS_DISABLED);
        return S_OK;
    }
    STDMETHODIMP Show(BOOL show) override { _hidden = !show; Notify(TF_LBI_STATUS); return S_OK; }
    STDMETHODIMP GetTooltipString(BSTR* text) override {
        if (!text) return E_INVALIDARG;
        RefreshContext();
        *text = SysAllocString(!CanClick() ? L"Mnemosyne：当前不可输入" :
            (_english ? L"Mnemosyne：英文模式，单击切换中文" : L"Mnemosyne：中文模式，单击切换英文"));
        return *text ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP GetText(BSTR* text) override {
        if (!text) return E_INVALIDARG;
        *text = SysAllocString(_english ? L"英" : L"中"); return *text ? S_OK : E_OUTOFMEMORY;
    }
    STDMETHODIMP GetIcon(HICON* icon) override {
        if (!icon) return E_INVALIDARG;
        *icon = CreateModeIcon(_english, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON));
        return *icon ? S_OK : E_FAIL;
    }
    STDMETHODIMP OnClick(TfLBIClick click, POINT, const RECT*) override {
        Hold hold(this);
        if (click != TF_LBI_CLK_LEFT) return S_OK;
        RefreshContext(); if (!CanClick()) return S_OK;
        ITfContext* context = _context; context->AddRef();
        const bool wanted = !_english;
        bool accepted = false;
        try { accepted = _change(_owner, wanted, context); } catch (...) {}
        context->Release();
        if (accepted && _owner) SetEnglish(wanted);
        return S_OK;
    }
    STDMETHODIMP InitMenu(ITfMenu*) override { return E_NOTIMPL; }
    STDMETHODIMP OnMenuSelect(UINT) override { return E_NOTIMPL; }
    STDMETHODIMP AdviseSink(REFIID iid, IUnknown* unknown, DWORD* cookie) override {
        if (!unknown || !cookie) return E_INVALIDARG;
        *cookie = TF_INVALID_COOKIE;
        if (iid != IID_ITfLangBarItemSink) return CONNECT_E_CANNOTCONNECT;
        if (_sink) return CONNECT_E_ADVISELIMIT;
        const HRESULT hr = unknown->QueryInterface(iid, reinterpret_cast<void**>(&_sink));
        if (FAILED(hr)) return hr;
        _sinkCookie = ++_nextCookie; if (_sinkCookie == TF_INVALID_COOKIE) _sinkCookie = ++_nextCookie;
        *cookie = _sinkCookie; return S_OK;
    }
    STDMETHODIMP UnadviseSink(DWORD cookie) override {
        if (!_sink || cookie != _sinkCookie) return CONNECT_E_NOCONNECTION;
        _sinkCookie = TF_INVALID_COOKIE; Drop(_sink); return S_OK;
    }
    STDMETHODIMP OnChange(REFGUID guid) override {
        Hold hold(this);
        if (!_owner || _writing) return S_OK;
        LONG value = 0;
        if (guid == GUID_COMPARTMENT_KEYBOARD_OPENCLOSE && Read(_open, value)) AcceptExternal(!value);
        else if (guid == GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION && Read(_conversion, value))
            AcceptExternal(!(value & TF_CONVERSIONMODE_NATIVE));
        else Notify(TF_LBI_STATUS | TF_LBI_TOOLTIP);
        return S_OK;
    }
    STDMETHODIMP OnInitDocumentMgr(ITfDocumentMgr*) override { return S_OK; }
    STDMETHODIMP OnUninitDocumentMgr(ITfDocumentMgr*) override { return FocusChanged(); }
    STDMETHODIMP OnSetFocus(ITfDocumentMgr*, ITfDocumentMgr*) override { return FocusChanged(); }
    STDMETHODIMP OnPushContext(ITfContext*) override { return FocusChanged(); }
    STDMETHODIMP OnPopContext(ITfContext*) override { return FocusChanged(); }

    // Genuine monochrome AND/XOR icon: shell supplies text colour on light/dark
    // taskbars. No baked background, font raster cache, or process DPI override.
    static HICON CreateModeIcon(bool english, int width, int height) {
        if (width < 8 || height < 8 || width > 128 || height > 128) return nullptr;
        HDC dc = CreateCompatibleDC(nullptr); if (!dc) return nullptr;
        HBITMAP mask = CreateBitmap(width, height * 2, 1, 1, nullptr);
        if (!mask) { DeleteDC(dc); return nullptr; }
        HGDIOBJ oldBitmap = SelectObject(dc, mask);
        RECT all{0, 0, width, height * 2}, andRect{0, 0, width, height};
        FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        FillRect(dc, &andRect, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        HFONT font = CreateFontW(-height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        HGDIOBJ oldFont = SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
        SetTextColor(dc, RGB(0, 0, 0)); SetBkMode(dc, TRANSPARENT);
        const int drawn = DrawTextW(dc, english ? L"英" : L"中", 1, &andRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, oldFont); SelectObject(dc, oldBitmap);
        ICONINFO info{}; info.fIcon = TRUE; info.hbmMask = mask;
        HICON icon = drawn ? CreateIconIndirect(&info) : nullptr;
        if (font) DeleteObject(font); DeleteObject(mask); DeleteDC(dc);
        return icon;
    }
private:
    struct Hold { InputModeIndicator* self; explicit Hold(InputModeIndicator* p) : self(p) { self->AddRef(); } ~Hold() { self->Release(); } };
    template<class T> static void Drop(T*& p) { T* old = p; p = nullptr; if (old) old->Release(); }
    struct Subscription {
        ITfSource* source = nullptr; DWORD cookie = TF_INVALID_COOKIE;
        void Connect(IUnknown* object, REFIID iid, IUnknown* sink) {
            Reset(); if (!object) return;
            if (SUCCEEDED(object->QueryInterface(IID_ITfSource, reinterpret_cast<void**>(&source))) && source) {
                if (FAILED(source->AdviseSink(iid, sink, &cookie))) { cookie = TF_INVALID_COOKIE; Drop(source); }
            }
        }
        void Reset() { ITfSource* old = source; const DWORD id = cookie; source = nullptr; cookie = TF_INVALID_COOKIE;
            if (old) { if (id != TF_INVALID_COOKIE) old->UnadviseSink(id); old->Release(); } }
    };
    void ConnectCompartment(IUnknown* owner, REFGUID guid, ITfCompartment*& value, Subscription& subscription) {
        ITfCompartmentMgr* compartments = nullptr;
        if (SUCCEEDED(owner->QueryInterface(IID_ITfCompartmentMgr, reinterpret_cast<void**>(&compartments))) && compartments) {
            compartments->GetCompartment(guid, &value); compartments->Release();
            if (value) subscription.Connect(value, IID_ITfCompartmentEventSink, static_cast<ITfCompartmentEventSink*>(this));
        }
    }
    static bool Read(ITfCompartment* compartment, LONG& value) {
        if (!compartment) return false;
        VARIANT v; VariantInit(&v); const HRESULT hr = compartment->GetValue(&v);
        const bool valid = SUCCEEDED(hr) && v.vt == VT_I4;
        if (valid) value = v.lVal;
        VariantClear(&v); return valid;
    }
    void Write(ITfCompartment* compartment, LONG value) {
        if (!compartment) return;
        LONG current = 0; if (Read(compartment, current) && current == value) return;
        VARIANT v; VariantInit(&v); v.vt = VT_I4; v.lVal = value;
        compartment->SetValue(_client, &v);
    }
    void PublishMode() {
        if (_writing || !_owner) return;
        _writing = true;
        LONG conversion = 0; Read(_conversion, conversion);
        Write(_open, _english ? 0 : 1);
        Write(_conversion, (conversion & ~TF_CONVERSIONMODE_NATIVE) | (_english ? 0 : TF_CONVERSIONMODE_NATIVE));
        _writing = false;
    }
    void AcceptExternal(bool english) {
        if (!_owner) return;
        RefreshContext();
        ITfContext* context = _context; if (context) context->AddRef();
        bool accepted = english == _english;
        if (!accepted) { try { accepted = _change(_owner, english, context); } catch (...) {} }
        if (context) context->Release();
        if (_owner) SetEnglish(accepted ? english : _english);
    }
    bool CanClick() const { return _owner && _change && _foreground && IMECanEdit(_context, _manager); }
    HRESULT FocusChanged() { Hold hold(this); RefreshContext(); Notify(TF_LBI_STATUS | TF_LBI_TOOLTIP); return S_OK; }
    void ClearContext() {
        _contextDisabledEvents.Reset(); _contextEmptyEvents.Reset();
        Drop(_contextDisabled); Drop(_contextEmpty); Drop(_context);
    }
    void Notify(DWORD flags) {
        // OnUpdate may synchronously unadvise or destroy the service.
        Hold hold(this); ITfLangBarItemSink* sink = _sink;
        if (sink) { sink->AddRef(); sink->OnUpdate(flags); sink->Release(); }
    }
    ~InputModeIndicator() { InterlockedDecrement(&g_cRefDll); }
    LONG _refs = 1;
    void* _owner = nullptr; ChangeMode _change = nullptr;
    bool _english = false, _foreground = true, _hidden = false, _added = false;
    bool _writing = false, _refreshing = false;
    TfClientId _client = TF_CLIENTID_NULL;
    ITfThreadMgr* _manager = nullptr; ITfLangBarItemMgr* _items = nullptr;
    ITfLangBarItemSink* _sink = nullptr;
    DWORD _sinkCookie = TF_INVALID_COOKIE, _nextCookie = 0;
    ITfContext* _context = nullptr;
    ITfCompartment* _open = nullptr; ITfCompartment* _conversion = nullptr;
    ITfCompartment* _threadDisabled = nullptr; ITfCompartment* _threadEmpty = nullptr;
    ITfCompartment* _contextDisabled = nullptr; ITfCompartment* _contextEmpty = nullptr;
    Subscription _threadEvents, _openEvents, _conversionEvents, _threadDisabledEvents, _threadEmptyEvents;
    Subscription _contextDisabledEvents, _contextEmptyEvents;
};

// Synthetic fixtures only. Never opens the installed user's logs or memory.
#include "../learning-privacy.h"
#include "../diagnostic-privacy.h"
#include "../CscLog.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

struct ScopeStub : ITfInputScope {
    ULONG refs = 1;
    HRESULT result = S_OK;
    std::vector<InputScope> scopes = {IS_DEFAULT};
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        *out = nullptr;
        if (id != IID_IUnknown && id != IID_ITfInputScope) return E_NOINTERFACE;
        *out = static_cast<ITfInputScope*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
    HRESULT STDMETHODCALLTYPE GetInputScopes(InputScope** out, UINT* count) override {
        *out = nullptr; *count = 0;
        if (FAILED(result)) return result;
        *count = static_cast<UINT>(scopes.size());
        if (!*count) return S_OK;
        *out = static_cast<InputScope*>(CoTaskMemAlloc(sizeof(InputScope) * scopes.size()));
        if (!*out) return E_OUTOFMEMORY;
        for (UINT i = 0; i < *count; ++i) (*out)[i] = scopes[i];
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPhrase(BSTR**, UINT*) override { assert(false); return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetRegularExpression(BSTR*) override { assert(false); return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetSRGS(BSTR*) override { assert(false); return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetXML(BSTR*) override { assert(false); return E_NOTIMPL; }
};

struct PropertyStub : ITfReadOnlyProperty {
    ULONG refs = 1;
    ScopeStub scope;
    HRESULT result = S_OK;
    VARTYPE type = VT_UNKNOWN;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
    HRESULT STDMETHODCALLTYPE GetType(GUID*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumRanges(TfEditCookie, IEnumTfRanges**, ITfRange*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetValue(TfEditCookie, ITfRange*, VARIANT* out) override {
        VariantInit(out);
        if (FAILED(result)) return result;
        out->vt = type;
        if (type == VT_UNKNOWN) { out->punkVal = &scope; scope.AddRef(); }
        else if (type == VT_I4) out->lVal = 123;
        return result;
    }
    HRESULT STDMETHODCALLTYPE GetContext(ITfContext**) override { return E_NOTIMPL; }
};

struct ContextStub : ITfContext {
    ULONG refs = 1;
    PropertyStub property;
    HRESULT statusResult = S_OK, propertyResult = S_OK;
    DWORD dynamicStatus = 0;
    unsigned requests = 0, selections = 0;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { return --refs; }
    HRESULT STDMETHODCALLTYPE RequestEditSession(TfClientId, ITfEditSession*, DWORD, HRESULT*) override { ++requests; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE InWriteSession(TfClientId, BOOL*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetSelection(TfEditCookie, ULONG, ULONG, TF_SELECTION*, ULONG* fetched) override { ++selections; *fetched = 0; return E_FAIL; }
    HRESULT STDMETHODCALLTYPE SetSelection(TfEditCookie, ULONG, const TF_SELECTION*) override { assert(false); return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetStart(TfEditCookie, ITfRange**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetEnd(TfEditCookie, ITfRange**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetActiveView(ITfContextView**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumViews(IEnumTfContextViews**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetStatus(TF_STATUS* out) override { *out = {}; out->dwDynamicFlags = dynamicStatus; return statusResult; }
    HRESULT STDMETHODCALLTYPE GetProperty(REFGUID, ITfProperty**) override { assert(false); return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetAppProperty(REFGUID id, ITfReadOnlyProperty** out) override {
        assert(id == imeprivacy::InputScopePropertyGuid()); *out = nullptr;
        if (propertyResult != S_OK) return propertyResult;
        *out = &property; property.AddRef(); return S_OK;
    }
    HRESULT STDMETHODCALLTYPE TrackProperties(const GUID**, ULONG, const GUID**, ULONG, ITfReadOnlyProperty**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumProperties(IEnumTfProperties**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDocumentMgr(ITfDocumentMgr**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE CreateRangeBackup(TfEditCookie, ITfRange*, ITfRangeBackup**) override { return E_NOTIMPL; }
};

int wmain()
{
    unsigned checks = 0;
    auto expect = [&checks](bool condition) { assert(condition); ++checks; };
    expect(!imeprivacy::ReadLearningPolicy(nullptr, 0).mayLearn);
    for (InputScope sensitive : {IS_PASSWORD, IS_PRIVATE, IS_NUMERIC_PASSWORD,
         IS_NUMERIC_PIN, IS_ALPHANUMERIC_PIN, IS_ALPHANUMERIC_PIN_SET,
         IS_LOGINNAME, IS_EMAIL_SMTPEMAILADDRESS, IS_PERSONALNAME_FULLNAME,
         IS_TELEPHONE_FULLTELEPHONENUMBER, IS_ADDRESS_STREET, IS_FILE_FULLFILEPATH}) {
        ContextStub context;
        context.property.scope.scopes = {IS_TEXT, sensitive};
        // The stub range is deliberately opaque; reading text/geometry would fail.
        auto range = reinterpret_cast<ITfRange*>(&context);
        expect(!imeprivacy::ReadLearningPolicy(&context, 123, range).mayLearn);
        expect(context.property.refs == 1 && context.property.scope.refs == 1);
        expect(context.requests == 0 && context.selections == 0);
    }
    for (InputScope ordinary : {IS_DEFAULT, IS_TEXT, IS_CHAT, IS_SEARCH,
                               IS_CHINESE_HALFWIDTH, IS_NATIVE_SCRIPT}) {
        ContextStub context; context.property.scope.scopes = {ordinary};
        expect(imeprivacy::ReadLearningPolicy(&context, 1, reinterpret_cast<ITfRange*>(&context)).mayLearn);
    }
    ContextStub context;
    auto range = reinterpret_cast<ITfRange*>(&context);
    context.property.type = VT_EMPTY;
    expect(imeprivacy::ReadLearningPolicy(&context, 1, range).mayLearn);
    context.property.type = VT_I4;
    expect(!imeprivacy::ReadLearningPolicy(&context, 1, range).mayLearn);
    context.property.type = VT_UNKNOWN;
    context.property.scope.result = E_FAIL;
    expect(!imeprivacy::ReadLearningPolicy(&context, 1, range).mayLearn);
    context.property.scope.result = S_OK;
    context.property.result = E_FAIL;
    expect(!imeprivacy::ReadLearningPolicy(&context, 1, range).mayLearn);
    context.property.result = S_OK;
    context.propertyResult = E_FAIL;
    expect(!imeprivacy::ReadLearningPolicy(&context, 1, range).mayLearn);
    context.propertyResult = S_FALSE;
    expect(imeprivacy::ReadLearningPolicy(&context, 1, range).mayLearn);
    context.propertyResult = S_OK;
    context.dynamicStatus = TS_SD_READONLY;
    expect(!imeprivacy::ReadLearningPolicy(&context, 1, range).mayLearn);
    context.dynamicStatus = 0;
    context.statusResult = E_FAIL;
    expect(!imeprivacy::ReadLearningPolicy(&context, 1, range).mayLearn);
    context.statusResult = S_OK;
    expect(!imeprivacy::ReadLearningPolicy(&context, 1).mayLearn);
    expect(context.requests == 0);
    expect(imeprivacy::EvaluateScopes(nullptr, 0).mayLearn);
    expect(!imeprivacy::EvaluateScopes(nullptr, 1).mayLearn);
    expect(!imeprivacy::EvaluateScopes(nullptr, 0, false).mayLearn);

    wchar_t executable[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, executable, MAX_PATH);
    std::wstring directory(executable);
    directory.resize(directory.find_last_of(L"\\/"));
    const std::wstring rawFile = directory + L"\\tip_csc.log";
    const std::wstring diagnosticFile = directory + L"\\tip_debug.log";
    DeleteFileW(rawFile.c_str()); // Owned synthetic test artifact directory only.
    DeleteFileW(diagnosticFile.c_str());
    std::string sequence = "old-token", tick = "old-tick";
    for (int i = 0; i < 500; ++i)
        expect(!csc::CommitSeq(directory, L"SYNTHETIC-PRIVATE-TEXT-合成样本", &sequence, &tick));
    expect(sequence.empty() && tick.empty());
    expect(GetFileAttributesW(rawFile.c_str()) == INVALID_FILE_ATTRIBUTES);

    SetEnvironmentVariableA("MNEMOSYNE_DIAGNOSTICS", nullptr);
    SetEnvironmentVariableA("TIP_DEBUG", "1");
    expect(!imeprivacy::DiagnosticsEnabled());
    imeprivacy::WriteDiagnosticMetadata(nullptr, true, "[learn] SYNTHETIC-PRIVATE-TEXT");
    expect(GetFileAttributesW(diagnosticFile.c_str()) == INVALID_FILE_ATTRIBUTES);
    SetEnvironmentVariableA("MNEMOSYNE_DIAGNOSTICS", "1");
    expect(!imeprivacy::DiagnosticsEnabled());
    expect(SUCCEEDED(imeprivacy::StartDiagnostics(300)));
    expect(imeprivacy::DiagnosticsEnabled());
    imeprivacy::WriteDiagnosticMetadata(nullptr, true, "[learn] SYNTHETIC-PRIVATE-TEXT py=%s text=%s");
    std::ifstream file(diagnosticFile.c_str(), std::ios::binary);
    std::string diagnostic((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    expect(diagnostic.find("event=learn") != std::string::npos);
    expect(diagnostic.find("SYNTHETIC") == std::string::npos);
    expect(diagnostic.find("text=") == std::string::npos);
    char event[32];
    expect(!imeprivacy::DiagnosticEventCode("[input content]", event, sizeof(event)));
    expect(!imeprivacy::DiagnosticEventCode("[unclosed", event, sizeof(event)));
    expect(!imeprivacy::DiagnosticEventCode("plain text", event, sizeof(event)));
    expect(imeprivacy::DiagnosticEventCode("[guard] arbitrary content", event, sizeof(event)));
    SetEnvironmentVariableA("MNEMOSYNE_DIAGNOSTICS", nullptr);
    SetEnvironmentVariableA("TIP_DEBUG", nullptr);
    expect(SUCCEEDED(imeprivacy::StopDiagnostics()));
    expect(!imeprivacy::DiagnosticsEnabled());
    std::printf("PASS %u synthetic privacy checks: scoped learning, fail-closed errors, no CSC/raw diagnostics\n", checks);
}

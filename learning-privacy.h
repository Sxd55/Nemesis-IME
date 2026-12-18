#pragma once
// Local learning gate. Read only InputScope metadata under an existing TSF edit
// lock; never read document text and never start an edit session from this helper.
#include <windows.h>
#include <msctf.h>
#include <InputScope.h>
#include <oleauto.h>

namespace imeprivacy {
// InputScope's property GUID is not supplied by all uuid.lib SDK variants.
// Keep the documented value local so the existing DLL link list stays valid.
inline const GUID& InputScopePropertyGuid() noexcept
{
    static const GUID value = {0x1713dd5a, 0x68e7, 0x4a5b,
                               {0x9a, 0xf6, 0x59, 0x2a, 0x59, 0x5c, 0x77, 0x8d}};
    return value;
}
struct LearningPolicy {
    bool mayLearn;
    const char* reason; // fixed diagnostic code, never document content
};

inline bool IsSensitiveScope(InputScope scope) noexcept
{
    switch (scope) {
    case IS_PASSWORD: case IS_PRIVATE: case IS_NUMERIC_PASSWORD:
    case IS_NUMERIC_PIN: case IS_ALPHANUMERIC_PIN: case IS_ALPHANUMERIC_PIN_SET:
    case IS_LOGINNAME: case IS_EMAIL_USERNAME: case IS_EMAIL_SMTPEMAILADDRESS:
    case IS_EMAILNAME_OR_ADDRESS: case IS_NAME_OR_PHONENUMBER:
    case IS_PERSONALNAME_FULLNAME: case IS_PERSONALNAME_PREFIX:
    case IS_PERSONALNAME_GIVENNAME: case IS_PERSONALNAME_MIDDLENAME:
    case IS_PERSONALNAME_SURNAME: case IS_PERSONALNAME_SUFFIX:
    case IS_ADDRESS_FULLPOSTALADDRESS: case IS_ADDRESS_POSTALCODE:
    case IS_ADDRESS_STREET: case IS_ADDRESS_STATEORPROVINCE:
    case IS_ADDRESS_CITY: case IS_ADDRESS_COUNTRYNAME: case IS_ADDRESS_COUNTRYSHORTNAME:
    case IS_TELEPHONE_FULLTELEPHONENUMBER: case IS_TELEPHONE_COUNTRYCODE:
    case IS_TELEPHONE_AREACODE: case IS_TELEPHONE_LOCALNUMBER:
    case IS_FILE_FULLFILEPATH: case IS_FILE_FILENAME:
        return true;
    default:
        return false;
    }
}

inline LearningPolicy EvaluateScopes(const InputScope* scopes, UINT count,
                                     bool querySucceeded = true) noexcept
{
    if (!querySucceeded || (count && !scopes) || count > 256)
        return {false, "scope-unavailable"};
    for (UINT i = 0; i < count; ++i)
        if (IsSensitiveScope(scopes[i])) return {false, "sensitive-scope"};
    return {true, "normal-scope"};
}

// Supply the actual insertion/composition range when available. A missing
// InputScope value is the usual default, whereas malformed/unreadable metadata
// disables learning for this commit only; it never prevents typing/commit.
inline LearningPolicy ReadLearningPolicy(ITfContext* context, TfEditCookie cookie,
                                         ITfRange* insertionRange = nullptr) noexcept
{
    if (!context) return {false, "no-context"};
    TF_STATUS status = {};
    if (FAILED(context->GetStatus(&status))) return {false, "status-unavailable"};
    if (status.dwDynamicFlags & TS_SD_READONLY) return {false, "readonly-context"};

    ITfRange* ownedRange = nullptr;
    ITfRange* range = insertionRange;
    if (!range) {
        TF_SELECTION selection = {};
        ULONG fetched = 0;
        HRESULT selectionHr = context->GetSelection(cookie, TF_DEFAULT_SELECTION, 1,
                                                     &selection, &fetched);
        if (FAILED(selectionHr) || fetched != 1 || !selection.range) {
            if (selection.range) selection.range->Release();
            return {false, "selection-unavailable"};
        }
        range = ownedRange = selection.range;
    }

    ITfReadOnlyProperty* property = nullptr;
    HRESULT hr = context->GetAppProperty(InputScopePropertyGuid(), &property);
    if (hr == S_FALSE) {
        if (property) property->Release();
        if (ownedRange) ownedRange->Release();
        return {true, "default-scope"};
    }
    if (FAILED(hr) || !property) {
        if (property) property->Release();
        if (ownedRange) ownedRange->Release();
        return {false, "scope-unavailable"};
    }
    VARIANT value;
    VariantInit(&value);
    hr = property->GetValue(cookie, range, &value);
    property->Release();
    if (ownedRange) ownedRange->Release();
    if (FAILED(hr)) { VariantClear(&value); return {false, "scope-unavailable"}; }
    if (value.vt == VT_EMPTY || value.vt == VT_NULL) {
        VariantClear(&value);
        return {true, "default-scope"};
    }
    ITfInputScope* inputScope = nullptr;
    if (value.vt == VT_UNKNOWN && value.punkVal)
        hr = value.punkVal->QueryInterface(IID_ITfInputScope,
                                           reinterpret_cast<void**>(&inputScope));
    else hr = E_NOINTERFACE;
    VariantClear(&value);
    if (FAILED(hr) || !inputScope) return {false, "scope-unavailable"};
    InputScope* scopes = nullptr;
    UINT count = 0;
    hr = inputScope->GetInputScopes(&scopes, &count);
    inputScope->Release();
    LearningPolicy policy = EvaluateScopes(scopes, count, SUCCEEDED(hr));
    CoTaskMemFree(scopes);
    return policy;
}
} // namespace imeprivacy

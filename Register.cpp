// Register.cpp - 注册 / 注销（regsvr32 调用）
// 注意：写 HKCR\CLSID 与 CTF 相关键需要管理员权限。
#include "Globals.h"
#include "TextService.h"
#include <stdio.h>

// ---------------- 注册表小工具 ----------------
static HRESULT _SetKeyValue(HKEY hRoot, LPCWSTR pszSubKey, LPCWSTR pszValueName, LPCWSTR pszData)
{
    HKEY hKey = nullptr;
    LONG lr = RegCreateKeyExW(hRoot, pszSubKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                              KEY_WRITE, nullptr, &hKey, nullptr);
    if (lr != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(lr);
    lr = RegSetValueExW(hKey, pszValueName, 0, REG_SZ, (const BYTE*)pszData,
                        (DWORD)((wcslen(pszData) + 1) * sizeof(WCHAR)));
    RegCloseKey(hKey);
    return (lr == ERROR_SUCCESS) ? S_OK : HRESULT_FROM_WIN32(lr);
}

// ---------------- COM 组件注册 ----------------
static HRESULT _RegisterComServer()
{
    WCHAR szPath[MAX_PATH] = { 0 };
    if (GetModuleFileNameW(g_hInst, szPath, MAX_PATH) == 0)
        return HRESULT_FROM_WIN32(GetLastError());

    WCHAR szCLSID[64] = { 0 };
    if (StringFromGUID2(CLSID_TextService, szCLSID, ARRAYSIZE(szCLSID)) == 0)
        return E_FAIL;

    WCHAR szSubKey[512] = { 0 };

    swprintf_s(szSubKey, ARRAYSIZE(szSubKey), L"CLSID\\%s", szCLSID);
    HRESULT hr = _SetKeyValue(HKEY_CLASSES_ROOT, szSubKey, nullptr, TIP_DESCRIPTION);
    if (FAILED(hr))
        return hr;

    swprintf_s(szSubKey, ARRAYSIZE(szSubKey), L"CLSID\\%s\\InprocServer32", szCLSID);
    hr = _SetKeyValue(HKEY_CLASSES_ROOT, szSubKey, nullptr, szPath);
    if (FAILED(hr))
        return hr;

    return _SetKeyValue(HKEY_CLASSES_ROOT, szSubKey, L"ThreadingModel", L"Apartment");
}

static void _UnregisterComServer()
{
    WCHAR szCLSID[64] = { 0 };
    if (StringFromGUID2(CLSID_TextService, szCLSID, ARRAYSIZE(szCLSID)) == 0)
        return;

    WCHAR szSubKey[512] = { 0 };
    swprintf_s(szSubKey, ARRAYSIZE(szSubKey), L"CLSID\\%s", szCLSID);
    RegDeleteTreeW(HKEY_CLASSES_ROOT, szSubKey);
}

// ---------------- TSF Profile 注册 ----------------
static HRESULT _RegisterProfile()
{
    // The approved brand is the first icon group (resource 101) embedded in
    // this DLL. AddLanguageProfile takes a zero-based icon index, not the
    // numeric resource identifier. A null filename gives Windows' generic
    // icon, even when the DLL itself already contains the brand resources.
    WCHAR szIconFile[MAX_PATH] = { 0 };
    const DWORD iconPathLength = GetModuleFileNameW(g_hInst, szIconFile, ARRAYSIZE(szIconFile));
    if (iconPathLength == 0)
        return HRESULT_FROM_WIN32(GetLastError());
    if (iconPathLength >= ARRAYSIZE(szIconFile))
        return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);

    ITfInputProcessorProfiles* pProfiles = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfiles, (void**)&pProfiles);
    if (FAILED(hr) || pProfiles == nullptr)
        return hr;

    hr = pProfiles->Register(CLSID_TextService);
    if (SUCCEEDED(hr))
    {
        hr = pProfiles->AddLanguageProfile(
            CLSID_TextService,
            TIP_LANGID,
            GUID_TEXTSERVICE_PROFILE,
            TIP_PROFILE_DESC,
            (ULONG)wcslen(TIP_PROFILE_DESC),
            szIconFile, iconPathLength, 0);
        if (SUCCEEDED(hr))
        {
            // 机器级默认启用（HKLM Enable=1）：即使安装器在管理员 UAC 令牌下运行，普通登录用户切换后也能直接激活
            pProfiles->EnableLanguageProfileByDefault(
                CLSID_TextService, TIP_LANGID, GUID_TEXTSERVICE_PROFILE, TRUE);
        }
    }
    pProfiles->Release();
    return hr;
}

static HRESULT _UnregisterProfile()
{
    ITfInputProcessorProfiles* pProfiles = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfiles, (void**)&pProfiles);
    if (FAILED(hr) || pProfiles == nullptr)
        return hr;

    pProfiles->RemoveLanguageProfile(CLSID_TextService, TIP_LANGID, GUID_TEXTSERVICE_PROFILE);
    pProfiles->Unregister(CLSID_TextService);
    pProfiles->Release();
    return S_OK;
}

// ---------------- TSF 类别注册 ----------------
static HRESULT _RegisterCategories()
{
    ITfCategoryMgr* pCat = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfCategoryMgr, (void**)&pCat);
    if (FAILED(hr) || pCat == nullptr)
        return hr;

    // 键盘 TIP（核心）
    hr = pCat->RegisterCategory(CLSID_TextService, GUID_TFCAT_TIP_KEYBOARD, CLSID_TextService);
    // 支持 UI 元素（最小骨架给上，便于出现在输入法列表）
    pCat->RegisterCategory(CLSID_TextService, GUID_TFCAT_TIPCAP_UIELEMENTENABLED, CLSID_TextService);
    // 兼容 Windows 10/11 现代/沉浸式应用（新版记事本、Edge、搜索、设置、Terminal、UWP 等）与安全桌面
    if (SUCCEEDED(hr)) hr = pCat->RegisterCategory(CLSID_TextService, GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT, CLSID_TextService);
    if (SUCCEEDED(hr)) hr = pCat->RegisterCategory(CLSID_TextService, GUID_TFCAT_TIPCAP_SECUREMODE, CLSID_TextService);
    if (SUCCEEDED(hr)) hr = pCat->RegisterCategory(CLSID_TextService, GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT, CLSID_TextService);
    if (SUCCEEDED(hr)) hr = pCat->RegisterCategory(CLSID_TextService, GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT, CLSID_TextService);
    pCat->Release();
    return hr;
}

static HRESULT _UnregisterCategories()
{
    ITfCategoryMgr* pCat = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfCategoryMgr, (void**)&pCat);
    if (FAILED(hr) || pCat == nullptr)
        return hr;

    pCat->UnregisterCategory(CLSID_TextService, GUID_TFCAT_TIP_KEYBOARD, CLSID_TextService);
    pCat->UnregisterCategory(CLSID_TextService, GUID_TFCAT_TIPCAP_UIELEMENTENABLED, CLSID_TextService);
    pCat->UnregisterCategory(CLSID_TextService, GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT, CLSID_TextService);
    pCat->UnregisterCategory(CLSID_TextService, GUID_TFCAT_TIPCAP_SECUREMODE, CLSID_TextService);
    pCat->UnregisterCategory(CLSID_TextService, GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT, CLSID_TextService);
    pCat->UnregisterCategory(CLSID_TextService, GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT, CLSID_TextService);
    pCat->Release();
    return S_OK;
}

// ---------------- 导出 ----------------
STDAPI DllRegisterServer()
{
    HRESULT hrInit = CoInitialize(nullptr);
    BOOL bNeedUninit = SUCCEEDED(hrInit);

    HRESULT hr = _RegisterComServer();
    if (SUCCEEDED(hr))
        hr = _RegisterProfile();
    if (SUCCEEDED(hr))
        hr = _RegisterCategories();

    if (bNeedUninit)
        CoUninitialize();
    return hr;
}

STDAPI DllUnregisterServer()
{
    HRESULT hrInit = CoInitialize(nullptr);
    BOOL bNeedUninit = SUCCEEDED(hrInit);

    _UnregisterCategories();
    _UnregisterProfile();
    _UnregisterComServer();

    if (bNeedUninit)
        CoUninitialize();
    return S_OK;
}

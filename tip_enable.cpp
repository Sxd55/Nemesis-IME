// tip_enable.cpp - TSF TIP 用户级启用/停用器（zh-CN 语言档案）
// 用法：tip_enable.exe [enable|disable]    （默认 enable）
// 说明：regsvr32 只写 HKLM 的 COM/CTF 注册；"被系统加载"还需要用户级 EnableLanguageProfile。
#include <windows.h>
#include <msctf.h>
#include <stdio.h>

static const CLSID kClsidTextService =
{ 0x3C914C65, 0xC118, 0x4EF8, { 0xB2, 0xD6, 0x1A, 0x1C, 0x62, 0x31, 0x24, 0x06 } };
static const GUID kGuidProfile =
{ 0x9F28DB9E, 0x83AB, 0x4B36, { 0x86, 0xC5, 0x89, 0xCC, 0x5C, 0x01, 0xF5, 0x8E } };
static const LANGID kLang = 0x0804;   // zh-CN

int wmain(int argc, wchar_t** argv)
{
    bool enable = true;
    if (argc > 1 && _wcsicmp(argv[1], L"disable") == 0) enable = false;

    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    wprintf(L"[enable] CoInitializeEx hr=0x%08X\n", (unsigned)hrCo);

    ITfInputProcessorProfiles* pProfiles = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfiles, (void**)&pProfiles);
    if (FAILED(hr) || pProfiles == nullptr) {
        wprintf(L"[enable] CoCreateInstance failed hr=0x%08X\n", (unsigned)hr);
        CoUninitialize();
        return 2;
    }

    hr = pProfiles->EnableLanguageProfile(kClsidTextService, kLang, kGuidProfile, enable ? TRUE : FALSE);
    wprintf(L"[enable] EnableLanguageProfile(%ls) hr=0x%08X\n", enable ? L"enable" : L"disable", (unsigned)hr);

    HRESULT hr2 = pProfiles->EnableLanguageProfileByDefault(kClsidTextService, kLang, kGuidProfile, enable ? TRUE : FALSE);
    wprintf(L"[enable] EnableLanguageProfileByDefault(%ls) hr=0x%08X\n", enable ? L"TRUE" : L"FALSE", (unsigned)hr2);

    pProfiles->Release();
    CoUninitialize();

    if (FAILED(hr)) return 1;
    wprintf(L"[enable] done.\n");
    return 0;
}

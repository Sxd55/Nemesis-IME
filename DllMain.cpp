// DllMain.cpp - DLL 入口 + 类工厂 + COM 标准导出 + 崩溃取证日志
#include "Globals.h"
#include "TextService.h"
#include <strsafe.h>
#include <shlobj.h>

HINSTANCE g_hInst = nullptr;
LONG g_cRefDll = 0;

// Metadata-only crash evidence. Never retain composition text, key sequences,
// register/stack contents or host-process memory dumps.
static volatile LONG g_fatalLogged = 0;

void TipCrumb(const char* /*fmt*/, ...)
{
    // Retired raw-format entry point, deliberately a no-op for all build modes.
}

static void CrashPath(wchar_t* out, DWORD cch, const wchar_t* name)
{
    GetModuleFileNameW(g_hInst, out, cch);
    wchar_t* p = out;
    for (wchar_t* q = out; *q; ++q) if (*q == L'\\' || *q == L'/') p = q + 1;
    StringCchCopyW(p, cch - (DWORD)(p - out), name);
}

static void LogLine(HANDLE h, const char* s)
{
    DWORD w = 0;
    WriteFile(h, s, (DWORD)lstrlenA(s), &w, nullptr);
}

// Crash metadata only: timestamp, PID, exception code and module-relative offset.
static void WriteCrashReport(EXCEPTION_POINTERS* ep)
{
    wchar_t logPath[MAX_PATH];
    CrashPath(logPath, MAX_PATH, L"tip_crash.log");
    HANDLE h = CreateFileW(logPath, GENERIC_WRITE, FILE_SHARE_READ,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        wchar_t localApp[MAX_PATH] = { 0 };
        if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localApp) == S_OK) {
            wchar_t dir[MAX_PATH] = { 0 };
            StringCchPrintfW(dir, MAX_PATH, L"%s\\MMfreeIME", localApp);
            CreateDirectoryW(dir, nullptr);
            StringCchPrintfW(logPath, MAX_PATH, L"%s\\tip_crash.log", dir);
            h = CreateFileW(logPath, GENERIC_WRITE, FILE_SHARE_READ,
                            nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        }
    }
    if (h == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER length = {}, offset = {};
    if (!GetFileSizeEx(h, &length)) { CloseHandle(h); return; }
    if (length.QuadPart > 128 * 1024) {
        SetFilePointerEx(h, offset, nullptr, FILE_BEGIN);
        SetEndOfFile(h);
    } else SetFilePointerEx(h, offset, nullptr, FILE_END);

    char line[512];
    SYSTEMTIME st;
    GetLocalTime(&st);
    StringCchPrintfA(line, sizeof(line),
                     "===== CRASH [%04d-%02d-%02d %02d:%02d:%02d.%03d] pid=%lu =====\r\n",
                     st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                     (unsigned long)GetCurrentProcessId());
    LogLine(h, line);

    EXCEPTION_RECORD* er = ep ? ep->ExceptionRecord : nullptr;
    void* fault = er ? er->ExceptionAddress : nullptr;
    StringCchPrintfA(line, sizeof(line), "exception=0x%08lX fault=%p\r\n",
                     er ? (unsigned long)er->ExceptionCode : 0UL, fault);
    LogLine(h, line);

    // 故障地址所属模块 + 模块内偏移（用 tip_x64.map 可直接定位到函数）
    if (fault) {
        HMODULE hm = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)fault, &hm);
        wchar_t modPath[MAX_PATH] = { 0 };
        if (hm) GetModuleFileNameW(hm, modPath, MAX_PATH);
        const wchar_t* moduleName = modPath;
        for (const wchar_t* p = modPath; *p; ++p)
            if (*p == L'\\' || *p == L'/') moduleName = p + 1;
        StringCchPrintfA(line, sizeof(line), "module=%ls base=%p offset=0x%llX\r\n",
                         moduleName, hm, hm ? (unsigned long long)((char*)fault - (char*)hm) : 0ULL);
        LogLine(h, line);
    }
    LogLine(h, "===== end =====\r\n");
    CloseHandle(h);
}

// 一线机会处理器：仅记录崩溃地址落在自身 DLL 映像内的致命异常，绝不拦截宿主进程自身异常
static LONG CALLBACK TipVectoredHandler(EXCEPTION_POINTERS* ep)
{
    if (!ep || !ep->ExceptionRecord || !g_hInst) return EXCEPTION_CONTINUE_SEARCH;
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    BOOL fatal = (code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_ILLEGAL_INSTRUCTION ||
                  code == EXCEPTION_INT_DIVIDE_BY_ZERO || code == EXCEPTION_STACK_OVERFLOW ||
                  code == EXCEPTION_IN_PAGE_ERROR || code == 0xC000041D /* CALLBACK_EXCEPTION */);
    if (!fatal) return EXCEPTION_CONTINUE_SEARCH;
    void* fault = ep->ExceptionRecord->ExceptionAddress;
    HMODULE hm = nullptr;
    if (!fault || !GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            (LPCWSTR)fault, &hm) || hm != g_hInst) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (InterlockedIncrement(&g_fatalLogged) <= 8) {
        WriteCrashReport(ep);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static PVOID g_vectoredCookie = nullptr;

void TipCrashInit()
{
    g_vectoredCookie = AddVectoredExceptionHandler(1, TipVectoredHandler);
    // Do not replace the embedding application's process-wide crash filter.
    // An unhandled filter into an unloaded TSF DLL would itself crash the host.
}

// ---------------- 类工厂 ----------------
class CClassFactory : public IClassFactory
{
public:
    CClassFactory() : _cRef(1) { InterlockedIncrement(&g_cRefDll); }

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj)
    {
        if (ppvObj == nullptr)
            return E_INVALIDARG;
        *ppvObj = nullptr;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IClassFactory))
        {
            *ppvObj = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() { return (ULONG)InterlockedIncrement(&_cRef); }
    STDMETHODIMP_(ULONG) Release()
    {
        LONG c = InterlockedDecrement(&_cRef);
        if (c == 0)
            delete this;
        return (ULONG)c;
    }

    // IClassFactory
    STDMETHODIMP CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppvObj)
    {
        if (ppvObj == nullptr)
            return E_INVALIDARG;
        *ppvObj = nullptr;
        if (pUnkOuter != nullptr)
            return CLASS_E_NOAGGREGATION;

        CTextService* pService = new (std::nothrow) CTextService();
        if (pService == nullptr)
            return E_OUTOFMEMORY;

        HRESULT hr = pService->QueryInterface(riid, ppvObj);
        pService->Release();
        return hr;
    }
    STDMETHODIMP LockServer(BOOL fLock)
    {
        if (fLock)
            InterlockedIncrement(&g_cRefDll);
        else
            InterlockedDecrement(&g_cRefDll);
        return S_OK;
    }

private:
    ~CClassFactory() { InterlockedDecrement(&g_cRefDll); }
    LONG _cRef;
};

// ---------------- DLL 入口 ----------------
BOOL WINAPI DllMain(HINSTANCE hInst, DWORD dwReason, LPVOID /*lpReserved*/)
{
    if (dwReason == DLL_PROCESS_ATTACH)
    {
        g_hInst = hInst;
        DisableThreadLibraryCalls(hInst);
        TipCrashInit();
    }
    if(dwReason == DLL_PROCESS_DETACH && g_vectoredCookie){
        RemoveVectoredExceptionHandler(g_vectoredCookie);
        g_vectoredCookie=nullptr;
    }
    return TRUE;
}

// ---------------- 标准导出 ----------------
STDAPI DllCanUnloadNow()
{
    return (g_cRefDll == 0) ? S_OK : S_FALSE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppvObj)
{
    if (ppvObj == nullptr)
        return E_INVALIDARG;
    *ppvObj = nullptr;

    if (!IsEqualCLSID(rclsid, CLSID_TextService))
        return CLASS_E_CLASSNOTAVAILABLE;

    CClassFactory* pFactory = new (std::nothrow) CClassFactory();
    if (pFactory == nullptr)
        return E_OUTOFMEMORY;

    HRESULT hr = pFactory->QueryInterface(riid, ppvObj);
    pFactory->Release();
    return hr;
}

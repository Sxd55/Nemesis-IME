// DllMain.cpp - DLL 入口 + 类工厂 + COM 标准导出 + 崩溃取证日志
#include "Globals.h"
#include "TextService.h"
#include <stdarg.h>
#include <strsafe.h>
#include <dbghelp.h>

// dbghelp 动态加载用的函数指针类型（不依赖 SDK 头的 MINIDUMPWRITEDUMP 导出）
typedef BOOL (WINAPI *PFN_MINIDUMP_WRITE_DUMP)(HANDLE hProcess, DWORD ProcessId, HANDLE hFile,
                                               int DumpType, void* ExceptionParam,
                                               void* UserStreamParam, void* CallbackParam);

HINSTANCE g_hInst = nullptr;
LONG g_cRefDll = 0;

// ==================== 崩溃取证（breadcrumb + 异常落盘 + dump） ====================
// 面包屑环形缓冲：记录最近的关键动作（按键/出候选/上屏），进程崩溃时随崩溃报告一起落盘，
// 用来回答"闪退前用户打到了哪一步"。全程无堆分配、无 CRT stdio，崩溃路径上绝对安全。
#define CRUMB_MAX 48
#define CRUMB_LEN 220
static char g_crumbs[CRUMB_MAX][CRUMB_LEN];
static volatile LONG g_crumbIdx = 0;
static volatile LONG g_fatalLogged = 0;

void TipCrumb(const char* fmt, ...)
{
    char buf[CRUMB_LEN];
    va_list ap;
    va_start(ap, fmt);
    HRESULT hr = StringCchVPrintfA(buf, CRUMB_LEN, fmt, ap);
    va_end(ap);
    if (FAILED(hr)) buf[0] = 0;
    LONG i = InterlockedIncrement(&g_crumbIdx) - 1;
    StringCchCopyA(g_crumbs[i % CRUMB_MAX], CRUMB_LEN, buf);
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

// 把异常现场 + 面包屑写进 tip_crash.log（纯 Win32，不依赖 CRT）
static void WriteCrashReport(EXCEPTION_POINTERS* ep)
{
    wchar_t logPath[MAX_PATH];
    CrashPath(logPath, MAX_PATH, L"tip_crash.log");
    HANDLE h = CreateFileW(logPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;

    char line[512];
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t procPath[MAX_PATH] = { 0 };
    GetModuleFileNameW(nullptr, procPath, MAX_PATH);
    StringCchPrintfA(line, sizeof(line),
                     "===== CRASH [%04d-%02d-%02d %02d:%02d:%02d.%03d] pid=%lu proc=%ls =====\r\n",
                     st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                     (unsigned long)GetCurrentProcessId(), procPath);
    LogLine(h, line);

    EXCEPTION_RECORD* er = ep ? ep->ExceptionRecord : nullptr;
    CONTEXT* ctx = ep ? ep->ContextRecord : nullptr;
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
        StringCchPrintfA(line, sizeof(line), "module=%ls base=%p offset=0x%llX\r\n",
                         modPath, hm, hm ? (unsigned long long)((char*)fault - (char*)hm) : 0ULL);
        LogLine(h, line);
    }
    if (ctx) {
        StringCchPrintfA(line, sizeof(line),
                         "Rip=%p Rsp=%p Rbp=%p Rax=%p Rcx=%p Rdx=%p R8=%p R9=%p\r\n",
                         (void*)ctx->Rip, (void*)ctx->Rsp, (void*)ctx->Rbp, (void*)ctx->Rax,
                         (void*)ctx->Rcx, (void*)ctx->Rdx, (void*)ctx->R8, (void*)ctx->R9);
        LogLine(h, line);
    }

    // 面包屑：闪退前的最后动作（倒序，最新在前）
    LogLine(h, "-- breadcrumbs (newest first) --\r\n");
    LONG idx = g_crumbIdx;
    for (LONG k = 0; k < CRUMB_MAX; ++k) {
        LONG i = idx - 1 - k;
        if (i < 0) break;
        StringCchPrintfA(line, sizeof(line), "  %02d| %s\r\n", (int)(i % CRUMB_MAX), g_crumbs[i % CRUMB_MAX]);
        LogLine(h, line);
    }
    LogLine(h, "===== end =====\r\n");
    CloseHandle(h);
}

// 进程级兜底 dump：用 dbghelp 动态加载，不改链接依赖
static void WriteMiniDump(EXCEPTION_POINTERS* ep)
{
    wchar_t dumpPath[MAX_PATH];
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t name[64];
    StringCchPrintfW(name, 64, L"tip_crash_%04d%02d%02d_%02d%02d%02d_%03lu.dmp",
                     st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                     (unsigned long)GetCurrentProcessId());
    CrashPath(dumpPath, MAX_PATH, name);

    HMODULE hDbg = LoadLibraryW(L"dbghelp.dll");
    if (!hDbg) return;
    PFN_MINIDUMP_WRITE_DUMP pDump = (PFN_MINIDUMP_WRITE_DUMP)GetProcAddress(hDbg, "MiniDumpWriteDump");
    if (!pDump) { FreeLibrary(hDbg); return; }

    HANDLE hFile = CreateFileW(dumpPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) { FreeLibrary(hDbg); return; }

    MINIDUMP_EXCEPTION_INFORMATION mei;
    mei.ThreadId = GetCurrentThreadId();
    mei.ExceptionPointers = ep;
    mei.ClientPointers = FALSE;
    pDump(GetCurrentProcess(), GetCurrentProcessId(), hFile, MiniDumpNormal, &mei, nullptr, nullptr);
    CloseHandle(hFile);
    FreeLibrary(hDbg);
}

// 一线机会处理器：只记致命码（宿主自己吞掉的也会留痕），限量防刷屏
static LONG CALLBACK TipVectoredHandler(EXCEPTION_POINTERS* ep)
{
    if (ep && ep->ExceptionRecord) {
        DWORD code = ep->ExceptionRecord->ExceptionCode;
        BOOL fatal = (code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_ILLEGAL_INSTRUCTION ||
                      code == EXCEPTION_INT_DIVIDE_BY_ZERO || code == EXCEPTION_STACK_OVERFLOW ||
                      code == EXCEPTION_IN_PAGE_ERROR || code == 0xC000041D /* CALLBACK_EXCEPTION */);
        if (fatal && InterlockedIncrement(&g_fatalLogged) <= 8) {
            WriteCrashReport(ep);   // 一线机会也落盘：即使后续被宿主修复，现场仍在
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static LPTOP_LEVEL_EXCEPTION_FILTER g_prevFilter = nullptr;

static LONG WINAPI TipUnhandledFilter(EXCEPTION_POINTERS* ep)
{
    WriteCrashReport(ep);
    WriteMiniDump(ep);
    if (g_prevFilter) return g_prevFilter(ep);   // 不破坏宿主自己的崩溃上报
    return EXCEPTION_CONTINUE_SEARCH;
}

void TipCrashInit()
{
    AddVectoredExceptionHandler(1, TipVectoredHandler);
    g_prevFilter = SetUnhandledExceptionFilter(TipUnhandledFilter);
    wchar_t logPath[MAX_PATH];
    CrashPath(logPath, MAX_PATH, L"tip_crash.log");
    HANDLE h = CreateFileW(logPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        SYSTEMTIME st;
        GetLocalTime(&st);
        char line[160];
        StringCchPrintfA(line, sizeof(line), "[crash-guard] installed %02d:%02d:%02d pid=%lu\r\n",
                         st.wHour, st.wMinute, st.wSecond, (unsigned long)GetCurrentProcessId());
        LogLine(h, line);
        CloseHandle(h);
    }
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

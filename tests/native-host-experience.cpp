// Production host protocol and DPI policy; no installed host or user files.
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shlobj.h>
#include <filesystem>
#include <cstdio>
#include <string>
#include <stdexcept>
static std::wstring testRoot;
static HRESULT TestFolder(HWND,int,HANDLE,DWORD,LPWSTR out) {
    return wcscpy_s(out,MAX_PATH,testRoot.c_str()) == 0 ? S_OK : E_FAIL;
}
static HRESULT WINAPI TestMonitorDpi(HMONITOR,int,UINT* x,UINT* y) { *x=*y=192;return S_OK; }
static FARPROC WINAPI TestProc(HMODULE mod,LPCSTR name) {
    if (name && HIWORD(name) && strcmp(name,"GetDpiForMonitor")==0)
        return reinterpret_cast<FARPROC>(TestMonitorDpi);
    return GetProcAddress(mod,name);
}
#define SHGetFolderPathW TestFolder
#define GetProcAddress TestProc
#define wWinMain UnusedHostEntryPoint
#ifdef TEST_BASELINE
#include "../artifacts/experience-20261021/MMfreeWebUI-before.cpp"
#else
#include "../MMfreeWebUI.cpp"
#endif
#undef wWinMain
#undef GetProcAddress
#undef SHGetFolderPathW
static int checks=0,failed=0;
static void Check(bool ok,const char* label) { ++checks;failed+=!ok;printf("%s %s\n",ok?"PASS":"FAIL",label); }
static LRESULT Show(const std::wstring& payload) {
    COPYDATASTRUCT d{1,DWORD((payload.size()+1)*sizeof(wchar_t)),const_cast<wchar_t*>(payload.c_str())};
    return WndProc(g_hwnd,WM_COPYDATA,0,reinterpret_cast<LPARAM>(&d));
}
int wmain() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    testRoot=std::filesystem::absolute(L"artifacts/experience-20261021/isolated-host").wstring();
    std::filesystem::create_directories(testRoot+L"/MMfreeIME");
    HWND before=GetForegroundWindow();
    g_hwnd=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",L"isolated",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    Check(g_hwnd!=nullptr,"isolated hidden host created");
    const std::wstring json=L"{\"items\":[\"A|B|C\"],\"session\":1}";
    Check(Show(L"100|500|"+json)==TRUE && g_pendingState==json,"literal pipes in JSON keep entire state");
    Check(Show(L"100|500|420|80|"+json)==TRUE && g_pendingState==json,"legacy dimensions and JSON literal pipes");
    Check(Show(L"-1900|-200|{\"items\":[\"候选\"],\"caretTop\":-230}")==TRUE && g_caretTop==-230,"negative screen coordinates and explicit caret top");
    const POINT caret={100,500};const auto monitor=MonitorFromPoint(caret,MONITOR_DEFAULTTONEAREST);
#ifndef TEST_BASELINE
    g_monitorDpi.clear();
    float scale=GetTargetDpiScale(monitor);
    DWORD users=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
    bool stable=true;
    for(int i=0;i<500;++i) stable=stable && GetTargetDpiScale(monitor)==scale;
    Check(stable,"500 cached target queries stable");
    for(int i=0;i<30;++i) {g_monitorDpi.clear();GetTargetDpiScale(monitor);}
    Check(GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS)==users,"30 DPI probe recreations do not leak USER handles");
    Check(GetForegroundWindow()==before && !IsWindowVisible(g_hwnd),"DPI probe stays invisible and does not activate");
    int monitorCount=0;
    EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR m,HDC,LPRECT,LPARAM arg)->BOOL {
        ++*reinterpret_cast<int*>(arg);MONITORINFO info={sizeof(info)};GetMonitorInfoW(m,&info);
        printf("observed monitor: work=(%ld,%ld)-(%ld,%ld), scale=%.2f\n",info.rcWork.left,info.rcWork.top,info.rcWork.right,info.rcWork.bottom,GetTargetDpiScale(m));
        return TRUE;
    },reinterpret_cast<LPARAM>(&monitorCount));
    printf("observed monitor count=%d; synthetic 200 percent case is not physical cross-screen verification\n",monitorCount);
    g_monitorDpi[monitor]=2.f; // Synthetic destination at 200%, hidden HWND at actual DPI.
#endif
    Check(Show(L"100|500|{\"items\":[\"候选\"]}")==TRUE && g_caretTop==452,"legacy caret fallback uses destination 200 percent DPI");
#ifndef TEST_BASELINE
    WndProc(g_hwnd,WM_SETTINGCHANGE,0,0);
    Check(g_monitorDpi.empty(),"settings change invalidates destination DPI cache");
    // Resize a hidden isolated HWND; never contact or show the installed host.
    g_candidateRoute.Hide(0);
    MONITORINFO info={sizeof(info)};GetMonitorInfoW(monitor,&info);
    g_caretX=info.rcWork.right-1;g_caretY=info.rcWork.bottom-10;g_caretTop=g_caretY-30;
    OnWebMessageReceived(L"{\"action\":\"resize\",\"width\":500,\"height\":600,\"contentOffsetX\":120,\"contentOffsetY\":120,\"visibleLeft\":24,\"visibleTop\":120,\"visibleRight\":476,\"visibleBottom\":576}");
    Check(g_hasVisibleBounds&&g_visibleBoundsCss.left==24&&g_visibleBoundsCss.right==476&&g_visibleBoundsCss.bottom==576,
          "DOM asymmetric candidate/menu union is retained");
    RECT position={};GetWindowRect(g_hwnd,&position);const float targetScale=GetTargetDpiScale(monitor);
    Check(position.left+(int)std::floor(24*targetScale)>=info.rcWork.left &&
          position.left+(int)std::ceil(476*targetScale)<=info.rcWork.right &&
          position.top+(int)std::ceil(576*targetScale)<=g_caretTop-(int)std::ceil(4*targetScale),
          "host uses union bounds at bottom-right without showing or activating");
    OnWebMessageReceived(L"{\"action\":\"resize\",\"width\":500,\"height\":600,\"contentOffsetX\":24,\"contentOffsetY\":24}");
    Check(!g_hasVisibleBounds,"legacy resize clears prior explicit union bounds");
    OnWebMessageReceived(L"{\"action\":\"resize\",\"width\":500,\"height\":600,\"visibleLeft\":24,\"visibleTop\":24,\"visibleRight\":501,\"visibleBottom\":576}");
    Check(!g_hasVisibleBounds&&!IsWindowVisible(g_hwnd)&&GetForegroundWindow()==before,
          "out-of-host union is rejected; isolated window stays hidden");
#endif
    DestroyWindow(g_hwnd);g_hwnd=nullptr;
    printf("host experience: %d checks, %d failed\n",checks,failed);
    return failed?1:0;
}

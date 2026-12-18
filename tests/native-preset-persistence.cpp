#define UNICODE
#define _UNICODE
#include <windows.h>
#include <string>
#include <cstdio>
int wmain(){SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);HWND h=FindWindowW(L"MMfreeWebUICandClass",nullptr);if(!h)return 2;HWND focus=GetForegroundWindow();auto send=[&](int id,int page){std::wstring payload=L"360|360|{\"style\":"+std::to_wstring(id)+L",\"fontSize\":18,\"items\":[\"你好\",\"拟好\",\"输入法\",\"候选\"],\"cur\":1,\"pages\":3,\"page\":"+std::to_wstring(page)+L"}";COPYDATASTRUCT c={1,(DWORD)((payload.size()+1)*2),(void*)payload.c_str()};SendMessageW(h,WM_COPYDATA,0,(LPARAM)&c);Sleep(200);RECT r;GetWindowRect(h,&r);return r;};RECT expected=send(25,0);int fails=0;for(int i=0;i<10;i++){expected=send(25,i%3);RECT r=send(i%2?0:17,i%3);bool ok=r.right-r.left==expected.right-expected.left&&r.bottom-r.top==expected.bottom-expected.top&&GetForegroundWindow()==focus;wprintf(L"stale TSF update %d: %s (%ldx%ld)\n",i,ok?L"PASS":L"FAIL",r.right-r.left,r.bottom-r.top);fails+=!ok;}COPYDATASTRUCT c={2,0,nullptr};SendMessageW(h,WM_COPYDATA,0,(LPARAM)&c);return fails?1:0;}

#define UNICODE
#define _UNICODE
#include <windows.h>
#include <string>
#include <cstdio>
static void update(HWND hwnd,int page){
 std::wstring json=L"{\"items\":[\"悟\",\"兀\",\"勿\",\"呜\",\"午\",\"虎\",\"伍\"],\"cur\":0,\"style\":17,\"dark\":false,\"fontSize\":18,\"page\":"+std::to_wstring(page)+L",\"pages\":9}";
 std::wstring payload=L"360|360|"+json;COPYDATASTRUCT data={1,(DWORD)((payload.size()+1)*sizeof(wchar_t)),(void*)payload.c_str()};SendMessageW(hwnd,WM_COPYDATA,0,(LPARAM)&data);
}
int wmain(){SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);HWND hwnd=FindWindowW(L"MMfreeWebUICandClass",nullptr);if(!hwnd)return 2;HWND focus=GetForegroundWindow();update(hwnd,0);Sleep(500);RECT initial;GetWindowRect(hwnd,&initial);int fails=0;for(int i=1;i<=5;i++){update(hwnd,i);Sleep(180);RECT r;GetWindowRect(hwnd,&r);bool ok=r.right-r.left>=initial.right-initial.left&&r.bottom-r.top==initial.bottom-initial.top&&GetForegroundWindow()==focus;wprintf(L"page %d: %s width %ld minimum %ld; height %ld expected %ld\n",i,ok?L"PASS":L"FAIL",r.right-r.left,initial.right-initial.left,r.bottom-r.top,initial.bottom-initial.top);if(!ok)fails++;}COPYDATASTRUCT hide={2,0,nullptr};SendMessageW(hwnd,WM_COPYDATA,0,(LPARAM)&hide);return fails?1:0;}

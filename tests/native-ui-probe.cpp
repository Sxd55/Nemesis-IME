#define UNICODE
#define _UNICODE
#include <windows.h>
#include <gdiplus.h>
#include <string>
#include <cstdio>
#pragma comment(lib,"gdiplus.lib")
static void send(HWND hwnd,int id,bool empty=false){std::wstring json=L"{\"items\":"+std::wstring(empty?L"[]":L"[\"你好\",\"拟好\",\"输入法测试\",\"第四项\",\"第五项\"]")+L",\"comp\":\"ni hao\",\"cur\":1,\"style\":"+std::to_wstring(id)+L",\"dark\":true,\"fontSize\":18,\"page\":0,\"pages\":3}";std::wstring data=L"360|360|"+json;COPYDATASTRUCT cds={1,(DWORD)((data.size()+1)*sizeof(wchar_t)),(void*)data.c_str()};SendMessageW(hwnd,WM_COPYDATA,0,(LPARAM)&cds);}
int wmain(int argc,wchar_t**argv){SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);if(argc<2)return 2;HWND hwnd=FindWindowW(L"MMfreeWebUICandClass",nullptr);if(!hwnd){wprintf(L"Host not found\n");return 3;}HWND foreground=GetForegroundWindow();int failed=0;for(int id=0;id<26;id++){send(hwnd,id);Sleep(180);RECT r;GetWindowRect(hwnd,&r);bool ok=IsWindowVisible(hwnd)&&r.right-r.left>100&&r.bottom-r.top>60&&(GetWindowLongPtr(hwnd,GWL_EXSTYLE)&WS_EX_NOACTIVATE)&&GetForegroundWindow()==foreground;wprintf(L"preset %d: %s, HWND=%ldx%ld at %ld,%ld, foreground=%s\n",id,ok?L"PASS":L"FAIL",r.right-r.left,r.bottom-r.top,r.left,r.top,GetForegroundWindow()==foreground?L"kept":L"changed");if(!ok)failed++;}
int captureStyle=argc>2?_wtoi(argv[2]):20;send(hwnd,captureStyle);Sleep(300);RECT r;GetWindowRect(hwnd,&r);int w=r.right-r.left,h=r.bottom-r.top;HDC screen=GetDC(nullptr),mem=CreateCompatibleDC(screen);HBITMAP bmp=CreateCompatibleBitmap(screen,w,h);HGDIOBJ prev=SelectObject(mem,bmp);BitBlt(mem,0,0,w,h,screen,r.left,r.top,SRCCOPY|CAPTUREBLT);Gdiplus::GdiplusStartupInput si;ULONG_PTR token;Gdiplus::GdiplusStartup(&token,&si,nullptr);{Gdiplus::Bitmap image(bmp,nullptr);CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};image.Save(argv[1],&png,nullptr);}Gdiplus::GdiplusShutdown(token);SelectObject(mem,prev);DeleteObject(bmp);DeleteDC(mem);ReleaseDC(nullptr,screen);
send(hwnd,20,true);Sleep(200);if(IsWindowVisible(hwnd)){failed++;wprintf(L"empty: FAIL\n");}else wprintf(L"empty: PASS\n");return failed?1:0;}

// Render only into memory: no installation, real settings, editor or visible window.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <filesystem>
#include <cassert>
#include <iostream>
static std::wstring syntheticDirectory;
static HRESULT FixtureFolder(HWND,int,HANDLE,DWORD,LPWSTR output){return wcscpy_s(output,MAX_PATH,syntheticDirectory.c_str())?E_FAIL:S_OK;}
#define SHGetFolderPathW FixtureFolder
#define wWinMain UnusedSettingsEntry
#include "../MMfreeSetup.cpp"
#undef wWinMain
#undef SHGetFolderPathW
int wmain(){
 const auto directory=std::filesystem::current_path()/L"artifacts"/L"settings-memory";
 std::filesystem::create_directories(directory); syntheticDirectory=directory.wstring();
 g_dataDir=syntheticDirectory;g_iniPath=syntheticDirectory+L"\\config-synthetic.ini";
 g_curTab=TAB_SETTINGS;g_cfg.theme=1;
 ULONG_PTR gdip;Gdiplus::GdiplusStartupInput startup;assert(Gdiplus::GdiplusStartup(&gdip,&startup,nullptr)==0);
 const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
 for(float scale:{1.0f,1.5f}){
  g_scale=scale;RecreateFonts();g_scrollY=0;g_maxScrollY=0;
  HDC screen=GetDC(nullptr), dc=CreateCompatibleDC(screen);
  HBITMAP image=CreateCompatibleBitmap(screen,S(800),S(1000));HGDIOBJ before=SelectObject(dc,image);
  RenderUI(nullptr,dc,S(800),S(1000));RenderUI(nullptr,dc,S(800),S(1000));
  bool smart=false,import=false,clear=false,diagnostic=false;
  for(const auto& item:g_items){
   assert(item.action!=ACT_CHK_ASSOC&&item.action!=ACT_CHK_FUZZY_ENABLE);
   assert(item.action<ACT_BTN_FUZZY_REC||item.action>ACT_FUZZY_RL);
   smart|=item.action==ACT_CHK_SMART_PUNCT;import|=item.action==ACT_BTN_IMPORT_WORDS;clear|=item.action==ACT_BTN_CLEAR_WORDS;
   diagnostic|=item.action==ACT_BTN_LIMITED_DIAGNOSTICS;
  }
  assert(smart&&import&&clear&&diagnostic&&g_cfg.smartPunct);
  {Gdiplus::Bitmap bitmap(image,nullptr);assert(bitmap.Save((directory/(scale==1.0f?L"settings-100.png":L"settings-150.png")).c_str(),&png,nullptr)==0);}
  SelectObject(dc,before);DeleteObject(image);DeleteDC(dc);ReleaseDC(nullptr,screen);
 }
 assert(!imeprivacy::GetDiagnosticsStatus().active);
 assert(SUCCEEDED(imeprivacy::StartDiagnostics(300)));
 assert(imesettings::DiagnosticLabel().find(L"剩余")!=std::wstring::npos);
 assert(SUCCEEDED(imeprivacy::StopDiagnostics()));
 assert(imesettings::DiagnosticLabel().find(L"默认关闭")!=std::wstring::npos);
 Gdiplus::GdiplusShutdown(gdip);
 std::cout<<"PASS native settings 100/150% in-memory renders: removed options absent, punctuation and memory actions retained.\n";
}

// Render the native production icon generator offscreen. No desktop capture.
#include "../InputModeIndicator.h"
#include <gdiplus.h>
#include <cstdio>
HINSTANCE g_hInst=nullptr;LONG g_cRefDll=0;
const CLSID CLSID_TextService={0x3c914c65,0xc118,0x4ef8,{0xb2,0xd6,0x1a,0x1c,0x62,0x31,0x24,0x06}};
int wmain(int argc,wchar_t**argv){
 if(argc!=2)return 2;
 Gdiplus::GdiplusStartupInput input;ULONG_PTR token=0;
 if(Gdiplus::GdiplusStartup(&token,&input,nullptr)!=Gdiplus::Ok)return 1;
 int result=0;
 {
  Gdiplus::Bitmap sheet(560,170,PixelFormat32bppARGB);Gdiplus::Graphics graphics(&sheet);
  graphics.Clear(Gdiplus::Color(255,230,238,243));
  Gdiplus::Font font(L"Segoe UI",12,Gdiplus::FontStyleRegular,Gdiplus::UnitPixel);
  Gdiplus::SolidBrush ink(Gdiplus::Color(255,30,35,40));
  graphics.DrawString(L"Native HICON render — controlled offscreen proof",-1,&font,Gdiplus::PointF(18,12),&ink);
  int column=0;
  for(int size:{16,20,24,32,48}){
   wchar_t label[40];swprintf_s(label,L"%d px",size);const int x=26+column++*106;
   graphics.DrawString(label,-1,&font,Gdiplus::PointF((float)x,40),&ink);
   for(bool english:{false,true}){
    HICON icon=InputModeIndicator::CreateModeIcon(english,size,size);if(!icon){result=1;continue;}
    HDC dc=graphics.GetHDC();DrawIconEx(dc,x,english?112:60,icon,size,size,0,nullptr,DI_NORMAL);graphics.ReleaseHDC(dc);DestroyIcon(icon);
   }
  }
  const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
  if(sheet.Save(argv[1],&png,nullptr)!=Gdiplus::Ok)result=1;
 }
 Gdiplus::GdiplusShutdown(token);return result;
}

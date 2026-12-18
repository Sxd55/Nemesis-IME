// Approved Glass Surface: local in-memory backdrop, only while active/visible.
#include <wincrypt.h>
#pragma comment(lib,"crypt32.lib")
static constexpr UINT_PTR kGlassTimer=54327;
static bool g_glassCapture=false,g_glassBusy=false,g_glassBatteryMode=false;
static ULONGLONG g_glassSentAt=0;
static unsigned long long g_glassHash=0;
static int g_glassWidth=0,g_glassHeight=0,g_glassX=0,g_glassY=0;
// 电池供电检测（C1）：ACLineStatus==0 表示正在使用电池，停止桌面采样降级为静态玻璃
static bool IsGlassOnBattery(){
 SYSTEM_POWER_STATUS sps{};
 return GetSystemPowerStatus(&sps)&&sps.ACLineStatus==0;
}
static void SetGlassCapture(bool enable){
 if(enable==g_glassCapture)return;
 if(enable&&!SetWindowDisplayAffinity(g_hwnd,0x11)){LogBoot("Glass capture exclusion unavailable");return;}
 g_glassCapture=enable;g_glassBusy=false;g_glassBatteryMode=false;g_glassHash=0;g_glassWidth=0;
 if(enable)SetTimer(g_hwnd,kGlassTimer,33,nullptr);
 else{KillTimer(g_hwnd,kGlassTimer);SetWindowDisplayAffinity(g_hwnd,0);}
}
static void CaptureGlassBackdrop(){
 if(!g_glassCapture||!g_webview||!IsWindowVisible(g_hwnd)||IsIconic(g_hwnd))return;
 const bool onBattery=IsGlassOnBattery();
 if(onBattery){
  if(!g_glassBatteryMode){
   g_glassBatteryMode=true;g_glassBusy=false;g_glassHash=0;
   g_webview->PostWebMessageAsJson(L"{\"type\":\"glass-power\",\"battery\":true}");
  }
  return;
 }
 if(g_glassBatteryMode){
  g_glassBatteryMode=false;g_glassHash=0;
  g_webview->PostWebMessageAsJson(L"{\"type\":\"glass-power\",\"battery\":false}");
 }
 if(g_glassBusy){if(GetTickCount64()-g_glassSentAt<1500)return;g_glassBusy=false;g_glassWidth=0;}
 RECT rect{};GetClientRect(g_hwnd,&rect);POINT origin{};ClientToScreen(g_hwnd,&origin);
 int width=rect.right,height=rect.bottom;if(width<=0||height<=0||width>2000||height>1000)return;
 HDC screen=GetDC(nullptr),memory=CreateCompatibleDC(screen);void* pixels=nullptr;
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
 HBITMAP bitmap=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
 if(!bitmap||!memory){if(bitmap)DeleteObject(bitmap);if(memory)DeleteDC(memory);ReleaseDC(nullptr,screen);return;}
 HGDIOBJ old=SelectObject(memory,bitmap);
 BOOL copied=BitBlt(memory,0,0,width,height,screen,origin.x,origin.y,SRCCOPY|CAPTUREBLT);GdiFlush();
 const DWORD pixelBytes=width*height*4,headerBytes=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER);
 std::vector<BYTE> bytes(headerBytes+pixelBytes);
 BITMAPFILEHEADER file{};file.bfType=0x4d42;file.bfSize=static_cast<DWORD>(bytes.size());file.bfOffBits=headerBytes;
 unsigned long long hash=1469598103934665603ULL;
 double lumaSum=0.0;DWORD lumaSamples=0;
 const auto raw=static_cast<const BYTE*>(pixels);
 for(DWORD i=0;i<pixelBytes;i+=4){
  hash^=raw[i]|(unsigned(raw[i+1])<<8)|(unsigned(raw[i+2])<<16);hash*=1099511628211ULL;
  if((i&12)==0){lumaSum+=0.0722*raw[i]+0.7152*raw[i+1]+0.2126*raw[i+2];++lumaSamples;} // BGRA -> BT.709 亮度
 }
 const int avgLuma=lumaSamples?static_cast<int>(lumaSum/(lumaSamples*255.0)*100.0):0;
 const bool same=hash==g_glassHash&&width==g_glassWidth&&height==g_glassHeight&&origin.x==g_glassX&&origin.y==g_glassY;
 memcpy(bytes.data(),&file,sizeof(file));memcpy(bytes.data()+sizeof(file),&info.bmiHeader,sizeof(info.bmiHeader));memcpy(bytes.data()+headerBytes,pixels,pixelBytes);
 SelectObject(memory,old);DeleteObject(bitmap);DeleteDC(memory);ReleaseDC(nullptr,screen);
 if(!copied||same)return;
 DWORD length=0;CryptBinaryToStringW(bytes.data(),static_cast<DWORD>(bytes.size()),CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,nullptr,&length);
 std::wstring b64(length,L'\0');if(!CryptBinaryToStringW(bytes.data(),static_cast<DWORD>(bytes.size()),CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF,&b64[0],&length))return;
 b64.resize(length);while(!b64.empty()&&b64.back()==0)b64.pop_back();
 g_glassBusy=true;g_glassSentAt=GetTickCount64();
 std::wstring json=L"{\"type\":\"desktop-frame\",\"luma\":"+std::to_wstring(avgLuma)+L",\"url\":\"data:image/bmp;base64,"+b64+L"\"}";
 if(FAILED(g_webview->PostWebMessageAsJson(json.c_str())))g_glassBusy=false;
 else{g_glassHash=hash;g_glassWidth=width;g_glassHeight=height;g_glassX=origin.x;g_glassY=origin.y;}
}


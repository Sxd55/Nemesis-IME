#define NOMINMAX
#include <windows.h>
#include <initguid.h>
#include <msime.h>
#include <fstream>
#include <string>
#include <cstdio>
static std::string Utf8(const std::wstring& value){int n=WideCharToMultiByte(CP_UTF8,0,value.data(),(int)value.size(),nullptr,0,nullptr,nullptr);std::string out(n,0);if(n)WideCharToMultiByte(CP_UTF8,0,value.data(),(int)value.size(),out.data(),n,nullptr,nullptr);return out;}
int wmain(int argc,wchar_t** argv){
 if(argc!=2)return 2;CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);CLSID clsid{};IFELanguage* language=nullptr;
 HRESULT hr=CLSIDFromProgID(L"MSIME.China",&clsid);
 if(SUCCEEDED(hr))hr=CoCreateInstance(clsid,nullptr,CLSCTX_INPROC_SERVER,IID_IFELanguage,(void**)&language);
 printf("CREATE 0x%08x\n",(unsigned)hr);if(FAILED(hr)||!language)return 3;
 hr=language->Open();DWORD caps=0;language->GetConversionModeCaps(&caps);printf("OPEN 0x%08x CAPS 0x%08x\n",(unsigned)hr,(unsigned)caps);fflush(stdout);
 std::ifstream file(argv[1]);std::string input;
 for(;std::getline(file,input);){
  std::wstring raw(input.begin(),input.end());
  BSTR source=SysAllocStringLen(raw.data(),(UINT)raw.size()),converted=nullptr;
  HRESULT conv=language->GetConversion(source,1,(LONG)raw.size(),&converted);
  printf("GETCONVERSION input=%s hr=0x%08x output=%s\n",input.c_str(),(unsigned)conv,converted?Utf8(std::wstring(converted,SysStringLen(converted))).c_str():"");
  if(converted)SysFreeString(converted);SysFreeString(source);
  const DWORD modes[]={0,FELANG_CMODE_PINYIN,FELANG_CMODE_PINYIN|FELANG_CMODE_PLAURALCLAUSE,FELANG_CMODE_PINYIN|FELANG_CMODE_AUTOMATIC,FELANG_CMODE_PINYIN|FELANG_CMODE_CONVERSATION};
  for(DWORD mode:modes){
   MORRSLT* result=nullptr;hr=language->GetJMorphResult(FELANG_REQ_CONV,mode,(int)raw.size(),raw.c_str(),nullptr,&result);
   std::wstring output;if(result&&result->pwchOutput&&result->cchOutput)output.assign(result->pwchOutput,result->cchOutput);
   printf("input=%s mode=0x%08x hr=0x%08x output=%s\n",input.c_str(),(unsigned)mode,(unsigned)hr,Utf8(output).c_str());fflush(stdout);if(result)CoTaskMemFree(result);
  }
 }
 language->Close();language->Release();CoUninitialize();return 0;
}

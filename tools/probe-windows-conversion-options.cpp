// Synthetic service calls only. Does not activate input profiles, send keys,
// submit learning, open documents, or read project personal-memory tables.
#define NOMINMAX
#include <windows.h>
#include <imm.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Text.h>
#include <fstream>
#include <string>
#include <vector>
#include <cstdio>
#include <chrono>
static std::string Utf8(const std::wstring& value){int n=WideCharToMultiByte(CP_UTF8,0,value.data(),(int)value.size(),nullptr,0,nullptr,nullptr);std::string out(n,0);if(n)WideCharToMultiByte(CP_UTF8,0,value.data(),(int)value.size(),out.data(),n,nullptr,nullptr);return out;}
static std::string Json(const std::string& value){std::string out="\"";for(unsigned char c:value){if(c=='"'||c=='\\')out+='\\';if(c>=32)out+=(char)c;}return out+'"';}
int wmain(int argc,wchar_t** argv){
 if(argc!=2)return 2;winrt::init_apartment(winrt::apartment_type::multi_threaded);
 using namespace winrt::Windows::Data::Text;
 TextConversionGenerator conversion(L"zh-Hans");TextPredictionGenerator prediction(L"zh-Hans");
 std::ifstream file(argv[1]);std::string input;
 HIMC local=ImmCreateContext();
 for(;std::getline(file,input);){
  for(int mode=0;mode<7;++mode){
   HRESULT hr=S_OK;std::vector<std::wstring> words;auto start=std::chrono::steady_clock::now();
   try {
    winrt::Windows::Foundation::Collections::IVectorView<winrt::hstring> values{nullptr};
    if(mode==0)values=conversion.GetCandidatesAsync(winrt::to_hstring(input)).get();
    else if(mode<=4)values=conversion.GetCandidatesAsync(winrt::to_hstring(input),mode==1?7:mode==2?105:mode==3?512:1024).get();
    else if(mode==5)values=prediction.GetCandidatesAsync(winrt::to_hstring(input),105).get();
    else values=prediction.GetCandidatesAsync(winrt::to_hstring(input),105,TextPredictionOptions::Predictions|TextPredictionOptions::Corrections,winrt::single_threaded_vector<winrt::hstring>()).get();
    for(auto& value:values)words.emplace_back(value);
   }catch(const winrt::hresult_error& error){hr=error.code();}
   printf("{\"input\":%s,\"mode\":%d,\"language\":%s,\"status\":\"0x%08x\",\"ms\":%.4f,\"words\":[",Json(input).c_str(),mode,Json(Utf8(std::wstring(mode<5?conversion.ResolvedLanguage():prediction.ResolvedLanguage()))).c_str(),(unsigned)hr,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
   bool comma=false;for(auto& word:words){if(comma)printf(",");comma=true;printf("%s",Json(Utf8(word)).c_str());}puts("]}");fflush(stdout);
  }
  const int layoutCount=GetKeyboardLayoutList(0,nullptr);std::vector<HKL> layouts(layoutCount);
  GetKeyboardLayoutList(layoutCount,layouts.data());const std::wstring wide(input.begin(),input.end());
  for(HKL layout:layouts){if(LOWORD((ULONG_PTR)layout)!=0x0804)continue;
   DWORD required=ImmGetConversionListW(layout,local,wide.c_str(),nullptr,0,GCL_CONVERSION);
   printf("{\"input\":%s,\"mode\":7,\"required_bytes\":%lu,\"error\":%lu}\n",Json(input).c_str(),required,GetLastError());fflush(stdout);
  }
 }
 if(local)ImmDestroyContext(local);
 return 0;
}

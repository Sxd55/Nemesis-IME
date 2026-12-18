// Query public TSF functions without activating/changing any language profile,
// feeding UI keystrokes, or calling SetResult/learning APIs.
#define NOMINMAX
#include <windows.h>
#include <msctf.h>
#include <ctffunc.h>
#include <fstream>
#include <string>
#include <cstdio>
static std::string Utf8(const std::wstring& value){int n=WideCharToMultiByte(CP_UTF8,0,value.data(),(int)value.size(),nullptr,0,nullptr,nullptr);std::string out(n,0);if(n)WideCharToMultiByte(CP_UTF8,0,value.data(),(int)value.size(),out.data(),n,nullptr,nullptr);return out;}
int wmain(int argc,wchar_t** argv){
 if(argc!=2&&argc!=3)return 2;CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);CLSID clsid{};
 CLSIDFromString(L"{81D4E9C9-1D3B-41BC-9E6C-4B40BF79E35E}",&clsid);
 ITfThreadMgrEx* manager=nullptr;ITfTextInputProcessorEx* processor=nullptr;TfClientId client=TF_CLIENTID_NULL;
 ITfFunctionProvider* provider=nullptr;HRESULT hr=E_FAIL;
 if(argc==3){
  hr=CoCreateInstance(CLSID_TF_ThreadMgr,nullptr,CLSCTX_INPROC_SERVER,IID_ITfThreadMgrEx,(void**)&manager);
  printf("CREATE private thread manager 0x%08x\n",(unsigned)hr);fflush(stdout);
  if(SUCCEEDED(hr))hr=manager->ActivateEx(&client,TF_TMAE_NOACTIVATETIP|TF_TMAE_UIELEMENTENABLEDONLY);
  printf("ACTIVATE private manager 0x%08x\n",(unsigned)hr);fflush(stdout);
  if(SUCCEEDED(hr))hr=CoCreateInstance(clsid,nullptr,CLSCTX_LOCAL_SERVER,IID_ITfTextInputProcessorEx,(void**)&processor);
  printf("CREATE processor 0x%08x\n",(unsigned)hr);fflush(stdout);
  if(SUCCEEDED(hr))hr=processor->ActivateEx(manager,client,TF_TMAE_UIELEMENTENABLEDONLY);
  printf("ACTIVATE processor without profile change 0x%08x\n",(unsigned)hr);fflush(stdout);
  if(SUCCEEDED(hr))hr=manager->GetFunctionProvider(clsid,&provider);
 }else hr=CoCreateInstance(clsid,nullptr,CLSCTX_LOCAL_SERVER,IID_ITfFunctionProvider,(void**)&provider);
 printf("CREATE provider 0x%08x\n",(unsigned)hr);fflush(stdout);if(FAILED(hr)||!provider){if(processor){processor->Deactivate();processor->Release();}if(manager){manager->Deactivate();manager->Release();}CoUninitialize();return 3;}
 ITfFnSearchCandidateProvider* search=nullptr;
 hr=provider->GetFunction(GUID_NULL,__uuidof(ITfFnSearchCandidateProvider),(IUnknown**)&search);
 printf("GET search 0x%08x\n",(unsigned)hr);fflush(stdout);
 ITfFnGetLinguisticAlternates* alternates=nullptr;
 HRESULT alt=provider->GetFunction(GUID_NULL,__uuidof(ITfFnGetLinguisticAlternates),(IUnknown**)&alternates);
 printf("GET alternates 0x%08x\n",(unsigned)alt);fflush(stdout);if(alternates)alternates->Release();
 if(search){
  std::ifstream file(argv[1]);std::string input;
  for(;std::getline(file,input);){
   const std::wstring raw(input.begin(),input.end());BSTR query=SysAllocStringLen(raw.data(),(UINT)raw.size());
   BSTR app=SysAllocString(L"MnemosyneSyntheticProbe");ITfCandidateList* list=nullptr;
   hr=search->GetSearchCandidates(query,app,&list);ULONG count=0;if(list)list->GetCandidateNum(&count);
   printf("input=%s hr=0x%08x count=%u",input.c_str(),(unsigned)hr,(unsigned)count);
   for(ULONG i=0;i<count&&i<7;++i){ITfCandidateString* item=nullptr;if(SUCCEEDED(list->GetCandidate(i,&item))&&item){BSTR word=nullptr;if(SUCCEEDED(item->GetString(&word))&&word){printf(" | %s",Utf8(std::wstring(word,SysStringLen(word))).c_str());SysFreeString(word);}item->Release();}}
   puts("");fflush(stdout);if(list)list->Release();SysFreeString(query);SysFreeString(app);
  }search->Release();
 }
 provider->Release();if(processor){processor->Deactivate();processor->Release();}if(manager){manager->Deactivate();manager->Release();}CoUninitialize();return 0;
}

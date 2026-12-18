// Public TSF search on this short-lived, windowless thread only. No profile
// registry flags, FORPROCESS/FORSESSION, key messages or SetResult calls.
#define NOMINMAX
#include <windows.h>
#include <msctf.h>
#include <ctffunc.h>
#include <vector>
#include <string>
#include <fstream>
#include <cstdio>
static std::string Utf8(const std::wstring& value){int n=WideCharToMultiByte(CP_UTF8,0,value.data(),(int)value.size(),nullptr,0,nullptr,nullptr);std::string out(n,0);if(n)WideCharToMultiByte(CP_UTF8,0,value.data(),(int)value.size(),out.data(),n,nullptr,nullptr);return out;}
int wmain(int argc,wchar_t** argv){
 if(argc!=2)return 2;CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 const HKL original=GetKeyboardLayout(0);int count=GetKeyboardLayoutList(0,nullptr);std::vector<HKL> layouts(count);GetKeyboardLayoutList(count,layouts.data());
 for(HKL layout:layouts)if(LOWORD((ULONG_PTR)layout)==0x0804){ActivateKeyboardLayout(layout,0);break;}
 printf("THREAD language 0x%04x\n",LOWORD((ULONG_PTR)GetKeyboardLayout(0)));fflush(stdout);
 CLSID service{};GUID profile{};CLSIDFromString(L"{81D4E9C9-1D3B-41BC-9E6C-4B40BF79E35E}",&service);CLSIDFromString(L"{FA550B04-5AD7-411F-A5AC-CA038EC515D7}",&profile);
 ITfThreadMgrEx* manager=nullptr;ITfInputProcessorProfileMgr* profiles=nullptr;TfClientId client=TF_CLIENTID_NULL;ITfFunctionProvider* provider=nullptr;
 HRESULT hr=CoCreateInstance(CLSID_TF_ThreadMgr,nullptr,CLSCTX_INPROC_SERVER,IID_ITfThreadMgrEx,(void**)&manager);printf("CREATE manager 0x%08x\n",(unsigned)hr);
 if(SUCCEEDED(hr))hr=manager->ActivateEx(&client,TF_TMAE_UIELEMENTENABLEDONLY);printf("ACTIVATE manager 0x%08x\n",(unsigned)hr);fflush(stdout);
 if(SUCCEEDED(hr))hr=CoCreateInstance(CLSID_TF_InputProcessorProfiles,nullptr,CLSCTX_INPROC_SERVER,IID_ITfInputProcessorProfileMgr,(void**)&profiles);printf("CREATE profiles 0x%08x\n",(unsigned)hr);
 if(SUCCEEDED(hr))hr=profiles->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR,0x0804,service,profile,nullptr,0);printf("ACTIVATE thread profile 0x%08x\n",(unsigned)hr);fflush(stdout);
 ITfDocumentMgr* document=nullptr;ITfContext* context=nullptr;TfEditCookie edit=TF_INVALID_COOKIE;
 if(SUCCEEDED(hr))hr=manager->CreateDocumentMgr(&document);printf("CREATE private document 0x%08x\n",(unsigned)hr);
 if(SUCCEEDED(hr))hr=document->CreateContext(client,0,nullptr,&context,&edit);printf("CREATE empty context 0x%08x\n",(unsigned)hr);
 if(SUCCEEDED(hr))hr=document->Push(context);printf("PUSH context 0x%08x\n",(unsigned)hr);
 if(SUCCEEDED(hr))hr=manager->SetFocus(document);printf("SET TSF document focus 0x%08x\n",(unsigned)hr);fflush(stdout);
 if(SUCCEEDED(hr)){
  const ULONGLONG until=GetTickCount64()+3000;
  do{MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}hr=manager->GetFunctionProvider(service,&provider);if(SUCCEEDED(hr))break;MsgWaitForMultipleObjects(0,nullptr,FALSE,20,QS_ALLINPUT);}while(GetTickCount64()<until);
 }
 printf("GET provider 0x%08x\n",(unsigned)hr);fflush(stdout);
 if(provider){
  ITfFnSearchCandidateProvider* search=nullptr;hr=provider->GetFunction(GUID_NULL,__uuidof(ITfFnSearchCandidateProvider),(IUnknown**)&search);printf("GET search 0x%08x\n",(unsigned)hr);fflush(stdout);
  if(search){std::ifstream file(argv[1]);std::string input;for(;std::getline(file,input);){std::wstring raw(input.begin(),input.end());BSTR query=SysAllocStringLen(raw.data(),(UINT)raw.size()),app=SysAllocString(L"");ITfCandidateList* candidates=nullptr;hr=search->GetSearchCandidates(query,app,&candidates);ULONG n=0;if(candidates)candidates->GetCandidateNum(&n);printf("input=%s hr=0x%08x count=%u",input.c_str(),(unsigned)hr,(unsigned)n);for(ULONG i=0;i<n&&i<7;++i){ITfCandidateString* item=nullptr;if(SUCCEEDED(candidates->GetCandidate(i,&item))&&item){BSTR text=nullptr;if(SUCCEEDED(item->GetString(&text))&&text){printf(" | %s",Utf8(std::wstring(text,SysStringLen(text))).c_str());SysFreeString(text);}item->Release();}}puts("");fflush(stdout);if(candidates)candidates->Release();SysFreeString(query);SysFreeString(app);}search->Release();}
  provider->Release();
 }
 if(manager&&document)manager->SetFocus(nullptr);if(document)document->Pop(TF_POPF_ALL);if(context)context->Release();if(document)document->Release();
 if(profiles)profiles->Release();if(manager){manager->Deactivate();manager->Release();}if(original)ActivateKeyboardLayout(original,0);CoUninitialize();return 0;
}

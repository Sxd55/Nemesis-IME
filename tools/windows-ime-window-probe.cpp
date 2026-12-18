// Dedicated blank Win32 edit surface for physical-key IME observation.
// No SendInput, global profile changes, SetResult, or personal-file access.
#define NOMINMAX
#include <windows.h>
#include <msctf.h>
#include <imm.h>
#include <string>
#include <vector>
#include <cstdio>
#include <share.h>
static HWND edit=nullptr,status=nullptr;static ITfThreadMgr* manager=nullptr;
static ITfInputProcessorProfileMgr* profiles=nullptr;static TfClientId clientId=0;
static FILE* logFile=nullptr;static unsigned page=0;static std::wstring previous;
static GUID service{},profile{};static HFONT font=nullptr;
static std::string Utf8(const std::wstring& s){int n=WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr);std::string r(n,0);if(n)WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),r.data(),n,nullptr,nullptr);return r;}
static std::string Json(const std::wstring& s){std::string r="\"";for(unsigned char c:Utf8(s)){if(c=='"'||c=='\\')r+='\\';if(c>=32)r+=(char)c;}return r+'"';}
static void Snapshot(){
 if(!edit||!logFile)return;TF_INPUTPROCESSORPROFILE active{};HRESULT hr=profiles?profiles->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD,&active):E_FAIL;
 const bool microsoft=SUCCEEDED(hr)&&active.clsid==service&&active.guidProfile==profile;
 wchar_t mode[240]{};swprintf_s(mode,L"Blank test %u | Microsoft Pinyin active: %s | F6: new blank test",page,microsoft?L"YES":L"NO");SetWindowTextW(status,mode);
 std::wstring composition;std::vector<std::wstring> candidates;HIMC context=ImmGetContext(edit);
 if(context){LONG bytes=ImmGetCompositionStringW(context,GCS_COMPSTR,nullptr,0);if(bytes>0&&bytes<4096){composition.resize(bytes/2);ImmGetCompositionStringW(context,GCS_COMPSTR,composition.data(),bytes);}
  DWORD size=ImmGetCandidateListW(context,0,nullptr,0);if(size>=sizeof(CANDIDATELIST)&&size<1024*1024){std::vector<BYTE> storage(size);auto* list=(CANDIDATELIST*)storage.data();if(ImmGetCandidateListW(context,0,list,size)==size){for(DWORD i=0;i<list->dwCount&&i<30;++i){DWORD at=list->dwOffset[i];if(at<size&&at%2==0){auto* word=(const wchar_t*)(storage.data()+at);size_t maximum=(size-at)/2;size_t length=0;while(length<maximum&&word[length])++length;if(length<maximum)candidates.emplace_back(word,length);}}}}ImmReleaseContext(edit,context);}
 int n=GetWindowTextLengthW(edit);std::wstring text(n+1,0);GetWindowTextW(edit,text.data(),n+1);text.resize(n);
 wchar_t activeId[40]{};StringFromGUID2(active.clsid,activeId,40);
 std::string row="{\"page\":"+std::to_string(page)+",\"microsoft_active\":"+(microsoft?"true":"false")+",\"active_clsid\":"+Json(activeId)+",\"text\":"+Json(text)+",\"composition\":"+Json(composition)+",\"candidates\":[";
 bool comma=false;for(auto& word:candidates){if(comma)row+=',';comma=true;row+=Json(word);}row+="]}";
 std::wstring key(row.begin(),row.end());if(key!=previous){previous=key;fprintf(logFile,"%s\n",row.c_str());fflush(logFile);}
}
static void ActivateMicrosoft(){if(edit)SetFocus(edit);HRESULT hr=profiles->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR,0x0804,service,profile,nullptr,0);fprintf(logFile,"{\"event\":\"activate-after-focus\",\"status\":\"0x%08x\"}\n",(unsigned)hr);fflush(logFile);Snapshot();}
static void NewBlank(HWND window){
 Snapshot();if(edit)ShowWindow(edit,SW_HIDE);++page;
 edit=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_VISIBLE|WS_CHILD|WS_TABSTOP|ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL,18,70,780,210,window,(HMENU)(INT_PTR)(100+page),GetModuleHandleW(nullptr),nullptr);
 SendMessageW(edit,WM_SETFONT,(WPARAM)font,TRUE);SetFocus(edit);
 if(manager){ITfCompartmentMgr* compartments=nullptr;if(SUCCEEDED(manager->QueryInterface(IID_ITfCompartmentMgr,(void**)&compartments))){for(const GUID* id:{&GUID_COMPARTMENT_KEYBOARD_OPENCLOSE,&GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION}){ITfCompartment* value=nullptr;if(SUCCEEDED(compartments->GetCompartment(*id,&value))){VARIANT enabled{};enabled.vt=VT_I4;enabled.lVal=1;value->SetValue(clientId,&enabled);value->Release();}}compartments->Release();}}
 HIMC context=ImmGetContext(edit);if(context){ImmSetOpenStatus(context,TRUE);ImmSetConversionStatus(context,IME_CMODE_NATIVE,IME_SMODE_NONE);ImmReleaseContext(edit,context);}Snapshot();
}
static LRESULT CALLBACK WindowProc(HWND window,UINT message,WPARAM wParam,LPARAM lParam){switch(message){case WM_COMMAND:if(LOWORD(wParam)==2)NewBlank(window);if(LOWORD(wParam)==3)ActivateMicrosoft();break;case WM_SETFOCUS:if(edit)SetFocus(edit);break;case WM_TIMER:Snapshot();break;case WM_CLOSE:DestroyWindow(window);return 0;case WM_DESTROY:PostQuitMessage(0);return 0;}return DefWindowProcW(window,message,wParam,lParam);}
int wmain(int argc,wchar_t** argv){
 if(argc!=2)return 2;logFile=_wfsopen(argv[1],L"wb",_SH_DENYNO);if(!logFile)return 3;
 if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 4;
 CLSIDFromString(L"{81D4E9C9-1D3B-41BC-9E6C-4B40BF79E35E}",&service);CLSIDFromString(L"{FA550B04-5AD7-411F-A5AC-CA038EC515D7}",&profile);
 HRESULT hr=CoCreateInstance(CLSID_TF_ThreadMgr,nullptr,CLSCTX_INPROC_SERVER,IID_ITfThreadMgr,(void**)&manager);if(SUCCEEDED(hr))hr=manager->Activate(&clientId);
 if(SUCCEEDED(hr))hr=CoCreateInstance(CLSID_TF_InputProcessorProfiles,nullptr,CLSCTX_INPROC_SERVER,IID_ITfInputProcessorProfileMgr,(void**)&profiles);
 if(SUCCEEDED(hr))hr=profiles->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR,0x0804,service,profile,nullptr,0);
 fprintf(logFile,"{\"event\":\"initialize\",\"status\":\"0x%08x\",\"thread\":%lu,\"profile_scope\":\"calling-thread-only\",\"send_input_calls\":0}\n",(unsigned)hr,GetCurrentThreadId());fflush(logFile);if(FAILED(hr))return 5;
 auto instance=GetModuleHandleW(nullptr);WNDCLASSW klass{};klass.hInstance=instance;klass.lpszClassName=L"MnemosyneMicrosoftImeProbe";klass.lpfnWndProc=WindowProc;klass.hCursor=LoadCursor(nullptr,IDC_ARROW);klass.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);RegisterClassW(&klass);
 font=CreateFontW(-23,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,0,DEFAULT_PITCH,L"Microsoft YaHei UI");
 HWND window=CreateWindowExW(0,klass.lpszClassName,L"Microsoft IME - isolated candidate accuracy probe",WS_OVERLAPPEDWINDOW,180,160,840,360,nullptr,nullptr,instance,nullptr);
 status=CreateWindowW(L"STATIC",L"Preparing blank test",WS_CHILD|WS_VISIBLE,18,12,780,24,window,nullptr,instance,nullptr);
 CreateWindowW(L"BUTTON",L"New blank test (F6)",WS_CHILD|WS_VISIBLE|WS_TABSTOP,18,40,190,25,window,(HMENU)2,instance,nullptr);
 CreateWindowW(L"BUTTON",L"Activate Microsoft Pinyin (F5)",WS_CHILD|WS_VISIBLE|WS_TABSTOP,230,40,260,25,window,(HMENU)3,instance,nullptr);
 NewBlank(window);SetTimer(window,1,100,nullptr);ShowWindow(window,SW_SHOWNOACTIVATE);
 MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){if(msg.message==WM_KEYDOWN&&msg.wParam==VK_F6){NewBlank(window);continue;}if(msg.message==WM_KEYDOWN&&msg.wParam==VK_F5){ActivateMicrosoft();continue;}TranslateMessage(&msg);DispatchMessageW(&msg);}
 Snapshot();profiles->Release();manager->Deactivate();manager->Release();DeleteObject(font);CoUninitialize();fclose(logFile);return 0;
}

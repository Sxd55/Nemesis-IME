// Exercise the packaged DLL through its COM ABI in an owned NOACTIVATETIP host.
// The caller supplies an isolated copy under artifacts, never the installed DLL.
#include <windows.h>
#include <msctf.h>
#include <ctfutb.h>
#include <ctffunc.h>
#include <oleauto.h>
#include <cassert>
#include <cstdio>
using Factory=HRESULT(STDAPICALLTYPE*)(REFCLSID,REFIID,void**);
int wmain(int argc,wchar_t**argv){
 if(argc!=2||!wcsstr(argv[1],L"dll-fixture"))return 2;
 CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 // An invisible, owned warm-up sentinel keeps Activate from launching a helper.
 WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=DefWindowProcW;wc.lpszClassName=L"MMfreeWebUICandClass";
 RegisterClassW(&wc);HWND sentinel=CreateWindowW(wc.lpszClassName,L"Isolated native probe",0,0,0,0,0,nullptr,nullptr,wc.hInstance,nullptr);assert(sentinel);
 const CLSID id={0x3c914c65,0xc118,0x4ef8,{0xb2,0xd6,0x1a,0x1c,0x62,0x31,0x24,0x06}};
 for(int cycle=0;cycle<3;++cycle){
  HMODULE dll=LoadLibraryW(argv[1]);assert(dll);
  auto factoryFn=reinterpret_cast<Factory>(GetProcAddress(dll,"DllGetClassObject"));assert(factoryFn);
  IClassFactory* factory=nullptr;assert(SUCCEEDED(factoryFn(id,IID_IClassFactory,reinterpret_cast<void**>(&factory))));
  ITfTextInputProcessorEx* tip=nullptr;assert(SUCCEEDED(factory->CreateInstance(nullptr,IID_ITfTextInputProcessorEx,reinterpret_cast<void**>(&tip))));factory->Release();
  ITfThreadMgrEx* manager=nullptr;assert(SUCCEEDED(CoCreateInstance(CLSID_TF_ThreadMgr,nullptr,CLSCTX_INPROC_SERVER,IID_ITfThreadMgrEx,reinterpret_cast<void**>(&manager))));
  TfClientId client=0;assert(SUCCEEDED(manager->ActivateEx(&client,TF_TMAE_NOACTIVATETIP)));
  assert(SUCCEEDED(tip->ActivateEx(manager,client,0)));
  ITfLangBarItemMgr* items=nullptr;assert(SUCCEEDED(manager->QueryInterface(IID_ITfLangBarItemMgr,reinterpret_cast<void**>(&items))));
  ITfLangBarItem* item=nullptr;assert(SUCCEEDED(items->GetItem(GUID_LBI_INPUTMODE,&item))&&item);
  ITfLangBarItemButton* button=nullptr;assert(SUCCEEDED(item->QueryInterface(IID_ITfLangBarItemButton,reinterpret_cast<void**>(&button))));item->Release();
  TF_LANGBARITEMINFO info{};assert(SUCCEEDED(button->GetInfo(&info))&&info.guidItem==GUID_LBI_INPUTMODE&&info.clsidService==id);
  ITfDocumentMgr* document=nullptr;ITfContext* context=nullptr;TfEditCookie cookie=0;
  assert(SUCCEEDED(manager->CreateDocumentMgr(&document)));
  assert(SUCCEEDED(document->CreateContext(client,0,nullptr,&context,&cookie)));
  assert(SUCCEEDED(document->Push(context)));assert(SUCCEEDED(manager->SetFocus(document)));
  ITfKeyEventSink* keys=nullptr;assert(SUCCEEDED(tip->QueryInterface(IID_ITfKeyEventSink,reinterpret_cast<void**>(&keys))));keys->OnSetFocus(TRUE);
  ITfCompartmentMgr* compartments=nullptr;ITfCompartment* open=nullptr;
  assert(SUCCEEDED(manager->QueryInterface(IID_ITfCompartmentMgr,reinterpret_cast<void**>(&compartments))));
  assert(SUCCEEDED(compartments->GetCompartment(GUID_COMPARTMENT_KEYBOARD_OPENCLOSE,&open)));
  VARIANT value{};value.vt=VT_I4;value.lVal=1;assert(SUCCEEDED(open->SetValue(client,&value)));
  BSTR text=nullptr;assert(SUCCEEDED(button->GetText(&text))&&wcscmp(text,L"中")==0);SysFreeString(text);
  assert(SUCCEEDED(button->OnClick(TF_LBI_CLK_LEFT,{},nullptr)));
  assert(SUCCEEDED(button->GetText(&text))&&wcscmp(text,L"英")==0);SysFreeString(text);
  BOOL eaten=TRUE;assert(SUCCEEDED(keys->OnTestKeyDown(context,'A',0,&eaten))&&!eaten);
  assert(SUCCEEDED(open->GetValue(&value))&&value.vt==VT_I4&&value.lVal==0);VariantClear(&value);
  value.vt=VT_I4;value.lVal=1;assert(SUCCEEDED(open->SetValue(client,&value)));
  assert(SUCCEEDED(keys->OnTestKeyDown(context,'A',0,&eaten))&&eaten);
  HICON icon=nullptr;assert(SUCCEEDED(button->GetIcon(&icon))&&icon);DestroyIcon(icon);
  open->Release();compartments->Release();keys->Release();
  assert(SUCCEEDED(tip->Deactivate()));DWORD status=0;assert(SUCCEEDED(button->GetStatus(&status))&&(status&TF_LBI_STATUS_DISABLED));button->Release();
  item=nullptr;assert(items->GetItem(GUID_LBI_INPUTMODE,&item)==S_FALSE&&!item);items->Release();
  tip->Release();manager->SetFocus(nullptr);document->Pop(TF_POPF_ALL);context->Release();document->Release();manager->Deactivate();manager->Release();
  auto unload=reinterpret_cast<HRESULT(STDAPICALLTYPE*)()>(GetProcAddress(dll,"DllCanUnloadNow"));assert(unload&&unload()==S_OK);FreeLibrary(dll);
  printf("PASS released DLL native activation, mode, key routing, detach and unload cycle %d\n",cycle+1);
 }
 DestroyWindow(sentinel);UnregisterClassW(wc.lpszClassName,wc.hInstance);CoUninitialize();
 puts("PASS 3 packaged DLL native activation cycles; no profile switch, no user text");return 0;
}

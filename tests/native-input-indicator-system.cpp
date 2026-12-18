// Real Windows TSF, in an isolated thread manager that never activates a TIP or
// changes the user's selected profile/focus. No text service DLL/user learning I/O.
#include "../InputModeIndicator.h"
#include <cstdio>
HINSTANCE g_hInst=nullptr;LONG g_cRefDll=0;
const CLSID CLSID_TextService={0x3c914c65,0xc118,0x4ef8,{0xb2,0xd6,0x1a,0x1c,0x62,0x31,0x24,0x06}};
static int checks=0,failed=0;
static bool Check(bool ok,const char* label){++checks;if(!ok)++failed;printf("%s %s\n",ok?"PASS":"FAIL",label);return ok;}
static LONG Read(IUnknown* object,REFGUID id){
 ITfCompartmentMgr* manager=nullptr;ITfCompartment* compartment=nullptr;LONG result=-1;VARIANT value{};
 if(SUCCEEDED(object->QueryInterface(IID_ITfCompartmentMgr,reinterpret_cast<void**>(&manager)))&&manager){
  if(SUCCEEDED(manager->GetCompartment(id,&compartment))&&compartment){
   if(SUCCEEDED(compartment->GetValue(&value))&&value.vt==VT_I4)result=value.lVal;
   VariantClear(&value);compartment->Release();
  }manager->Release();
 }return result;
}
static HRESULT Write(IUnknown* object,REFGUID id,LONG number,TfClientId client){
 ITfCompartmentMgr* manager=nullptr;ITfCompartment* compartment=nullptr;
 HRESULT hr=object->QueryInterface(IID_ITfCompartmentMgr,reinterpret_cast<void**>(&manager));
 if(SUCCEEDED(hr)&&manager){hr=manager->GetCompartment(id,&compartment);if(SUCCEEDED(hr)&&compartment){VARIANT value{};value.vt=VT_I4;value.lVal=number;hr=compartment->SetValue(client,&value);compartment->Release();}manager->Release();}return hr;
}
int wmain(){
 if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 1;
 ITfThreadMgrEx* manager=nullptr;TfClientId client=0;
 HRESULT hr=CoCreateInstance(CLSID_TF_ThreadMgr,nullptr,CLSCTX_INPROC_SERVER,IID_ITfThreadMgrEx,reinterpret_cast<void**>(&manager));
 if(!Check(SUCCEEDED(hr)&&manager,"real Windows TSF thread manager created")){CoUninitialize();return 1;}
 hr=manager->ActivateEx(&client,TF_TMAE_NOACTIVATETIP);
 if(!Check(SUCCEEDED(hr),"thread manager activates with NOACTIVATETIP")){manager->Release();CoUninitialize();return 1;}
 bool english=false;
 auto* item=new InputModeIndicator(&english,[](void* p,bool next,ITfContext*){*static_cast<bool*>(p)=next;return true;},false);
 hr=item->Attach(manager,client);Check(SUCCEEDED(hr),"Windows accepts native GUID_LBI_INPUTMODE item");
 ITfLangBarItemMgr* items=nullptr;manager->QueryInterface(IID_ITfLangBarItemMgr,reinterpret_cast<void**>(&items));
 ITfLangBarItem* found=nullptr;hr=items?items->GetItem(GUID_LBI_INPUTMODE,&found):E_NOINTERFACE;
 Check(SUCCEEDED(hr)&&found,"item can be retrieved from actual Windows language bar manager");if(found)found->Release();
 item->SetEnglish(true);Check(Read(manager,GUID_COMPARTMENT_KEYBOARD_OPENCLOSE)==0,"real open/close compartment receives English");
 Check((Read(manager,GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION)&TF_CONVERSIONMODE_NATIVE)==0,"real conversion compartment receives English");
 english=true;hr=Write(manager,GUID_COMPARTMENT_KEYBOARD_OPENCLOSE,1,client);Check(SUCCEEDED(hr)&&!english,"Windows compartment notification reaches owner callback");
 BSTR text=nullptr;item->GetText(&text);Check(text&&wcscmp(text,L"中")==0,"real notification updates Chinese indicator text");SysFreeString(text);
 HICON icon=nullptr;Check(SUCCEEDED(item->GetIcon(&icon))&&icon,"native button returns valid HICON");if(icon)DestroyIcon(icon);
 DWORD status=0;item->GetStatus(&status);Check(status&TF_LBI_STATUS_DISABLED,"no editor context yields disabled native item");
 ITfDocumentMgr* document=nullptr;ITfContext* context=nullptr;TfEditCookie cookie=0;
 hr=manager->CreateDocumentMgr(&document);
 if(SUCCEEDED(hr)&&document)hr=document->CreateContext(client,0,nullptr,&context,&cookie);
 Check(SUCCEEDED(hr)&&context,"real isolated context constructed");
 if(context){
  document->Push(context);manager->SetFocus(document);
  hr=Write(context,GUID_COMPARTMENT_KEYBOARD_DISABLED,1,client);item->GetStatus(&status);
  printf("CONTEXT_DISABLED hr=%08X status=%08X value=%ld\n",(unsigned)hr,(unsigned)status,Read(context,GUID_COMPARTMENT_KEYBOARD_DISABLED));
  Check(SUCCEEDED(hr)&&(status&TF_LBI_STATUS_DISABLED),"real context disabled compartment is respected");
  HRESULT clearHr=Write(context,GUID_COMPARTMENT_KEYBOARD_DISABLED,0,client);
  HRESULT emptyHr=Write(context,GUID_COMPARTMENT_EMPTYCONTEXT,1,client);item->GetStatus(&status);
  Check(SUCCEEDED(clearHr)&&SUCCEEDED(emptyHr)&&Read(context,GUID_COMPARTMENT_EMPTYCONTEXT)==1&&(status&TF_LBI_STATUS_DISABLED),"real empty-context compartment is respected");
  manager->SetFocus(nullptr);document->Pop(TF_POPF_ALL);context->Release();
 }
 if(document)document->Release();
 item->Disconnect();item->Release();found=nullptr;hr=items?items->GetItem(GUID_LBI_INPUTMODE,&found):E_NOINTERFACE;
 printf("REMOVED_ITEM hr=%08X found=%p\n",(unsigned)hr,found);
 Check(hr==S_FALSE&&!found,"native item removed on disconnect (Windows S_FALSE)");if(found)found->Release();
 if(items)items->Release();manager->Deactivate();manager->Release();
 Check(g_cRefDll==0,"no live indicator DLL references");
 CoUninitialize();printf("%d/%d real TSF input indicator checks passed\n",checks-failed,checks);return failed?1:0;
}

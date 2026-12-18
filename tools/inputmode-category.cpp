// Scoped TSF capability registration for the existing Mnemosyne CLSID only.
// --query is read-only. --apply adds two categories, without resetting profiles,
// icon paths, language order, default input method, or application focus.
#include <windows.h>
#include <msctf.h>
#include <cstdio>
#include <vector>
static const CLSID service={0x3c914c65,0xc118,0x4ef8,{0xb2,0xd6,0x1a,0x1c,0x62,0x31,0x24,0x06}};
static std::vector<GUID> Categories(ITfCategoryMgr* manager){
 std::vector<GUID> values;IEnumGUID* rows=nullptr;
 HRESULT hr=manager->EnumCategoriesInItem(service,&rows);
 if(FAILED(hr)||!rows){fwprintf(stderr,L"Cannot enumerate categories: %08X\n",(unsigned)hr);return values;}
 GUID id;ULONG got=0;while(rows->Next(1,&id,&got)==S_OK&&got)values.push_back(id);rows->Release();return values;
}
static bool Contains(const std::vector<GUID>& values,REFGUID id){for(const auto& value:values)if(value==id)return true;return false;}
static void Print(const std::vector<GUID>& values){
 wprintf(L"[");for(size_t i=0;i<values.size();++i){WCHAR id[40]={};StringFromGUID2(values[i],id,40);wprintf(L"%s\"%s\"",i?L",":L"",id);}wprintf(L"]");
}
int wmain(int argc,wchar_t** argv){
 if(argc!=2||(wcscmp(argv[1],L"--query")&&wcscmp(argv[1],L"--apply")))return 2;
 const bool apply=!wcscmp(argv[1],L"--apply");
 if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 1;
 ITfCategoryMgr* manager=nullptr;
 HRESULT hr=CoCreateInstance(CLSID_TF_CategoryMgr,nullptr,CLSCTX_INPROC_SERVER,IID_ITfCategoryMgr,reinterpret_cast<void**>(&manager));
 if(FAILED(hr)||!manager){fwprintf(stderr,L"Category manager: %08X\n",(unsigned)hr);CoUninitialize();return 1;}
 const auto before=Categories(manager);std::vector<GUID> added;
 // Refuse to manufacture an uninstalled TIP from just a category entry.
 if(!Contains(before,GUID_TFCAT_TIP_KEYBOARD)){fwprintf(stderr,L"Existing keyboard TIP registration is missing\n");manager->Release();CoUninitialize();return 1;}
 if(apply)for(auto id:{GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT,GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT}){
   if(Contains(before,id))continue;
   hr=manager->RegisterCategory(service,id,service);if(FAILED(hr))break;added.push_back(id);
 }
 if(FAILED(hr))for(auto id:added)manager->UnregisterCategory(service,id,service);
 const auto after=Categories(manager);
 bool unchanged=true;for(auto id:before)if(!Contains(after,id))unchanged=false;
 const bool tray=Contains(after,GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT),mode=Contains(after,GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT);
 wprintf(L"{\"apply\":%s,\"hresult\":\"%08X\",\"before\":",apply?L"true":L"false",(unsigned)hr);Print(before);
 // Windows caches category enumeration within this process. A successful write
 // must be verified by a new --query process, never by this cached enumeration.
 wprintf(L",\"after\":");Print(after);wprintf(L",\"previousCategoriesRetained\":%s,\"systemTraySupport\":%s,\"inputModeCompartment\":%s,\"verificationRequiresFreshProcess\":%s,\"profileOrDefaultChanged\":false}\n",unchanged?L"true":L"false",tray?L"true":L"false",mode?L"true":L"false",apply?L"true":L"false");
 manager->Release();CoUninitialize();return FAILED(hr)||!unchanged?1:0;
}

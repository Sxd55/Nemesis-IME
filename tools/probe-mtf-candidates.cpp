// Standalone protocol experiment, not a production backend. Synthetic inputs
// only; does not call feedback, profile, document, UI or learning APIs.
#define NOMINMAX
#include <windows.h>
#include <oleauto.h>
#include <array>
#include <vector>
#include <string>
#include <fstream>
#include <cstdio>
#include <cstring>
#include <chrono>
template<size_t N> struct Fields {
 alignas(8) std::array<unsigned char,N> bytes{};
 template<class T> void Put(size_t at,T value){if(at+sizeof(value)>N)std::abort();memcpy(bytes.data()+at,&value,sizeof(value));}
 template<class T> T Get(size_t at)const{T value{};if(at+sizeof(value)>N)std::abort();memcpy(&value,bytes.data()+at,sizeof(value));return value;}
};
template<size_t Slot,class... A> HRESULT Call(IUnknown* object,A...args){using Function=HRESULT(STDMETHODCALLTYPE*)(IUnknown*,A...);return ((Function)(*(void***)object)[Slot])(object,args...);}
static GUID Guid(const wchar_t* value){GUID result{};if(FAILED(CLSIDFromString(value,&result)))std::abort();return result;}
static std::string Utf8(const std::wstring& value){int n=WideCharToMultiByte(CP_UTF8,0,value.data(),(int)value.size(),nullptr,0,nullptr,nullptr);std::string out(n,0);if(n)WideCharToMultiByte(CP_UTF8,0,value.data(),(int)value.size(),out.data(),n,nullptr,nullptr);return out;}
static std::string Json(const std::string& value){std::string out="\"";for(unsigned char c:value){if(c=='"'||c=='\\')out+='\\';if(c>=32)out+=(char)c;else{char escaped[8]{};sprintf_s(escaped,"\\u%04x",c);out+=escaped;}}return out+'"';}
static void Append(std::vector<BYTE>& out,const void* data,size_t count){auto* bytes=(const BYTE*)data;out.insert(out.end(),bytes,bytes+count);}
static std::vector<BYTE> Encode(const std::wstring& text,bool detailed){
 std::vector<BYTE> out;uint64_t size=text.size();Append(out,&size,detailed?8:4);Append(out,text.data(),text.size()*sizeof(wchar_t));
 if(detailed){const DWORD zero=0,one=1;for(size_t i=0;i<text.size();++i)Append(out,&zero,4);for(size_t i=0;i<text.size();++i)Append(out,i?&zero:&one,4);}
 return out;
}
int wmain(int argc,wchar_t** argv){
 if(argc<2||argc>3)return 2;HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);if(FAILED(hr))return 3;
 const int onlyMode=argc==3?_wtoi(argv[2]):-1;
 const GUID clsid=Guid(L"{B2445657-090D-11E4-AEDA-B4B52FE06611}"),iid=Guid(L"{F7445657-FC22-11E3-A6AD-B4B52FE06611}");
 const GUID hardware=Guid(L"{804C72D2-B3A3-4F96-A568-EB8775EB4B97}"),candidateIid=Guid(L"{C4445657-6908-45EB-A6B9-2F1EA4B2A03A}");
 // ChsEM ProcessorContext::GetCurrentInputMethodGuid, ID 1, returns this
 // GUID_ChsImePinyin. It is distinct from the WinRT hardware-layout mapping.
 const GUID pinyinInputType=Guid(L"{6035EA3F-3752-4739-B313-75B9FFC4B245}");
 // ChsEM explicitly passes this byte in its alternate conversion request.
 const GUID conversionBagKey=Guid(L"{07A24CDC-436E-4FA4-BF68-B0A6F89317B4}");
 const GUID bagClass=Guid(L"{26445657-50E1-4C9F-8378-FF028FD26816}"),bagIid=Guid(L"{47445657-8D68-4B3B-B716-B0DEBDD9B3F5}"),bagKey=Guid(L"{A78270F4-01B4-472C-9CEA-762D1CB294F6}");
 const GUID winrtBagKey=Guid(L"{1FA4D37B-C13C-41FB-AE75-0901AAEFD07C}");
 const GUID conversionSource=Guid(L"{65FA40BD-3ED5-4631-BA9F-68DF9A7D9AE6}"),pinyinSource=Guid(L"{32314BC0-BE41-42EA-89B5-2CE53085E22D}");
 const GUID imeClass=Guid(L"{898F8BC2-C6E3-4CD7-B04A-72E5B490B4C6}"),advancedSource=Guid(L"{5593941A-F61C-49C3-85F1-D00EBF0D4EB2}"),lexiconSource=Guid(L"{AEB2BF55-0B96-456C-A57F-B742ACD4775B}");
 std::ifstream file(argv[1]);std::string input;
 for(;std::getline(file,input);){if(input.empty()||input.size()>256)continue;std::wstring raw(input.begin(),input.end());
  for(unsigned mode=0;mode<26;++mode){
   if(onlyMode>=0&&mode!=(unsigned)onlyMode)continue;
   const bool detailed=(mode&1)!=0,graph=mode>=8&&mode<12;const DWORD queryType=mode<2?2:0x1002,contextType=mode<4?0x10002:0x40004;
   IUnknown* client=nullptr;hr=CoCreateInstance(mode>=14?imeClass:clsid,nullptr,CLSCTX_INPROC_SERVER,iid,(void**)&client);
   HRESULT setup=hr;std::vector<std::wstring> words;std::vector<std::string> metadata;ULONG count=0;const auto start=std::chrono::steady_clock::now();
   if(client){
    if(mode>=14)setup=Call<3>(client,1);
    USHORT activated=0;if(!graph&&SUCCEEDED(setup))setup=Call<7>(client,mode<4?&conversionSource:&pinyinSource,(ULONG)100,&activated);
    if(mode>=12&&SUCCEEDED(setup))setup=Call<7>(client,&advancedSource,(ULONG)100,&activated);
    // The third native source is a lexicon updater with network-related code.
    // It is deliberately not activated by this local conversion experiment.
    IUnknown* bag=nullptr;HRESULT bagHr=CoCreateInstance(bagClass,nullptr,CLSCTX_INPROC_SERVER,bagIid,(void**)&bag);
    const DWORD zero=0;const BYTE enabled=1;if(SUCCEEDED(bagHr)&&bag)bagHr=mode<4?Call<3>(bag,&winrtBagKey,&enabled,(ULONG)1):Call<3>(bag,&bagKey,(const BYTE*)&zero,(ULONG)sizeof(zero));
    // PDB type records confirm +8 is DWORD input scopes, +36 is inputType GUID.
    // The WinRT base context does not set inputType; the hardware IME does.
    const DWORD scope=0;
    BSTR layout=graph?SysAllocString(L"C:\\Windows\\System32\\zh-cn\\ChsComponentLayouts.dgml"):nullptr;
    Fields<80> context;context.Put<DWORD>(0,(mode<4?0xb:0xf)|(SUCCEEDED(bagHr)?0x10:0)|(graph?0x20:0));context.Put<WORD>(4,0x0804);context.Put(8,&scope);context.Put<DWORD>(16,1);if(mode>=4)context.Put<GUID>(36,mode>=20?pinyinInputType:hardware);context.Put<DWORD>(52,contextType);context.Put(56,SUCCEEDED(bagHr)?bag:nullptr);context.Put(64,layout);
    if(SUCCEEDED(setup))setup=Call<6>(client,context.bytes.data());if(bag)bag->Release();if(layout)SysFreeString(layout);
    if(SUCCEEDED(setup)){
     // +40 is the DGML path name, not the input spelling. With explicit source
     // activation WinRT leaves it empty; input is exclusively the encoded bytes.
     BSTR path=graph?SysAllocString(mode<10?L"ChsTicPrediction":L"PinyinMainDS_TIP"):nullptr;
     IUnknown* conversionBag=nullptr;
     if(mode>=22){setup=CoCreateInstance(bagClass,nullptr,CLSCTX_INPROC_SERVER,bagIid,(void**)&conversionBag);if(SUCCEEDED(setup))setup=Call<3>(conversionBag,&conversionBagKey,&enabled,(ULONG)1);}
     const ULONG limit=mode>=24?1200:105;
     Fields<56> query;query.Put<DWORD>(0,0xb|0x40|(graph?0x4000:0)|(conversionBag?0x2000:0));query.Put<DWORD>(4,queryType);query.Put<DWORD>(8,limit);query.Put<DWORD>(12,3);query.Put<DWORD>(16,3000);query.Put(32,conversionBag);query.Put(40,path);
     if(mode==18||mode==19){for(size_t n=1;n<raw.size();++n){const auto prefix=Encode(raw.substr(0,n),detailed);IUnknown* partial=nullptr;HRESULT partialHr=Call<17>(client,1,prefix.data(),(ULONG)prefix.size(),query.bytes.data(),&partial);if(partial)partial->Release();if(FAILED(partialHr)){setup=partialHr;break;}}}
     const auto encoded=Encode(raw,detailed);IUnknown* list=nullptr;
     hr=SUCCEEDED(setup)?Call<17>(client,mode>=16?1:0,encoded.data(),(ULONG)encoded.size(),query.bytes.data(),&list):setup;
     if(list){HRESULT sizeHr=Call<3>(list,&count);if(FAILED(sizeHr))hr=sizeHr;
      for(ULONG i=0;SUCCEEDED(hr)&&i<count&&i<limit;++i){IUnknown* item=nullptr;HRESULT itemHr=Call<4>(list,i,&item);
       if(SUCCEEDED(itemHr)&&item){IUnknown* candidate=nullptr;itemHr=item->QueryInterface(candidateIid,(void**)&candidate);
        if(candidate){Fields<72> prop;prop.Put<DWORD>(0,0x83);itemHr=Call<5>(candidate,prop.bytes.data());if(SUCCEEDED(itemHr)){const wchar_t* text=prop.Get<const wchar_t*>(16);if(text)words.emplace_back(text);
          if(mode>=20){const wchar_t* reading=prop.Get<const wchar_t*>(8);ULONG pieces=0;HRESULT primitiveHr=Call<7>(candidate,&pieces);std::string detail="{\"display\":"+Json(Utf8(text?text:L""))+",\"reading\":"+Json(Utf8(reading?reading:L""))+",\"primitive_status\":\"";char hex[16]{};sprintf_s(hex,"0x%08x",(unsigned)primitiveHr);detail+=hex;detail+="\",\"primitives\":[";
           if(SUCCEEDED(primitiveHr)&&pieces<=256){for(ULONG part=0;part<pieces;++part){IUnknown* primitive=nullptr;primitiveHr=Call<8>(candidate,part,&primitive);if(FAILED(primitiveHr)||!primitive)break;Fields<56> value;value.Put<DWORD>(0,3);primitiveHr=Call<5>(primitive,value.bytes.data());if(SUCCEEDED(primitiveHr)){const wchar_t* pr=value.Get<const wchar_t*>(8);const wchar_t* pd=value.Get<const wchar_t*>(16);if(part)detail+=',';detail+="{\"reading\":"+Json(Utf8(pr?pr:L""))+",\"display\":"+Json(Utf8(pd?pd:L""))+"}";}primitive->Release();if(FAILED(primitiveHr))break;}}
           detail+="],\"custom_hex\":\"";const auto* custom=prop.Get<const BYTE*>(48);const ULONG customBytes=prop.Get<ULONG>(56);if(custom&&customBytes<=8192){static const char digits[]="0123456789abcdef";for(ULONG b=0;b<customBytes;++b){detail+=digits[custom[b]>>4];detail+=digits[custom[b]&15];}}detail+="\",\"custom_bytes\":"+std::to_string(customBytes)+"}";metadata.push_back(std::move(detail));}
         }candidate->Release();}item->Release();}
       if(FAILED(itemHr)){hr=itemHr;break;}
      }list->Release();
     }if(conversionBag)conversionBag->Release();if(path)SysFreeString(path);
    }else hr=setup;
    client->Release();
   }
   printf("{\"input\":%s,\"mode\":%u,\"setup\":\"0x%08x\",\"status\":\"0x%08x\",\"query_type\":%u,\"context_type\":%u,\"source\":\"%s\",\"input_type\":\"%s\",\"conversion_property\":%s,\"input_flag\":%u,\"incremental_prefixes\":%s,\"detailed_encoding\":%s,\"count\":%lu,\"ms\":%.4f,\"words\":[",Json(input).c_str(),mode,(unsigned)setup,(unsigned)hr,queryType,contextType,mode>=12?"pinyin+advanced":graph?(mode<10?"ChsTicPrediction":"PinyinMainDS_TIP"):mode<4?"conversion":"pinyin",mode>=20?"GUID_ChsImePinyin":mode>=4?"hardware-layout":"none",mode>=22?"true":"false",mode>=16?1:0,(mode==18||mode==19)?"true":"false",detailed?"true":"false",count,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
   bool comma=false;for(auto& word:words){if(comma)printf(",");comma=true;printf("%s",Json(Utf8(word)).c_str());}printf("],\"metadata\":[");comma=false;for(const auto& detail:metadata){if(comma)printf(",");comma=true;printf("%s",detail.c_str());}puts("]}");fflush(stdout);
  }
 }
 CoUninitialize();return 0;
}

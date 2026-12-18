#pragma once
// Version-guarded, read-only desktop conversion entry. The interface layout comes
// from the matching Microsoft PDB and ChsEM call sites, not callable RVAs. This
// private ABI is admitted only for the exact inspected Windows DLL bytes. A
// changed/unsupported build uses the existing public WinRT conversion entry.
#include <windows.h>
#include <bcrypt.h>
#include <winrt/base.h>
#include <array>
#include <cstring>
#include <string>
#include <vector>
#include "WindowsCandidateData.h"
#pragma comment(lib, "bcrypt.lib")

namespace winpinyin::desktop {
template<size_t N> struct Fields {
    alignas(8) std::array<unsigned char,N> bytes{};
    template<class T> void Put(size_t at,T value) {
        if(at+sizeof(value)>N)winrt::throw_hresult(E_INVALIDARG);
        memcpy(bytes.data()+at,&value,sizeof(value));
    }
    template<class T> T Get(size_t at) const {
        if(at+sizeof(T)>N)winrt::throw_hresult(E_INVALIDARG);
        T value{};memcpy(&value,bytes.data()+at,sizeof(value));return value;
    }
};
template<size_t Slot,class... A> HRESULT Call(IUnknown* object,A... args) {
    using Method=HRESULT(STDMETHODCALLTYPE*)(IUnknown*,A...);
    return reinterpret_cast<Method>((*reinterpret_cast<void***>(object))[Slot])(object,args...);
}
inline GUID Guid(const wchar_t* text) {GUID value{};winrt::check_hresult(CLSIDFromString(text,&value));return value;}

inline bool FileHashMatches(const std::wstring& path,const char* expected) {
    HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
                           nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(file==INVALID_HANDLE_VALUE)return false;
    BCRYPT_ALG_HANDLE algorithm=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
    std::array<unsigned char,32> digest{};std::array<unsigned char,65536> buffer{};
    bool okay=BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0;
    if(okay)okay=BCryptCreateHash(algorithm,&hash,nullptr,0,nullptr,0,0)>=0;
    for(;okay;) {DWORD count=0;if(!ReadFile(file,buffer.data(),(DWORD)buffer.size(),&count,nullptr)){okay=false;break;}
        if(!count)break;okay=BCryptHashData(hash,buffer.data(),count,0)>=0;}
    if(okay)okay=BCryptFinishHash(hash,digest.data(),(ULONG)digest.size(),0)>=0;
    if(hash)BCryptDestroyHash(hash);if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);CloseHandle(file);
    if(!okay)return false;
    static constexpr char hex[]="0123456789abcdef";
    for(size_t i=0;i<digest.size();++i)if(expected[2*i]!=hex[digest[i]>>4]||expected[2*i+1]!=hex[digest[i]&15])return false;
    return expected[64]=='\0';
}
inline bool InspectedBuild() {
    wchar_t directory[MAX_PATH]{};const UINT length=GetSystemDirectoryW(directory,MAX_PATH);
    if(!length||length>=MAX_PATH)return false;const std::wstring root=std::wstring(directory)+L"\\";
    struct Identity {const wchar_t* path;const char* sha;};
    static constexpr Identity identities[]={
        {L"mtf.dll","59719a4f59c902f09ef7083ca237da93d72f340648f0a4fb1fd206cd2e932ddb"},
        {L"InputMethod\\CHS\\ChsEM.dll","582ebcc4a2292f65f9b015d87088af32e599d811439f7c57a35d7b818b1b2f18"},
        {L"InputMethod\\CHS\\ChsPinyinDS.dll","9c339330fd989784ae0b9809f9f587fcfbff0833532c3b2d0c7878c373b95f60"},
        {L"InputMethod\\CHS\\ChsAdvancedDS.dll","26a9a655614aecc1a8a6ca51cac8f514a41a6adfb59a0b3087f46ff12ab52815"},
    };
    for(const auto& row:identities)if(!FileHashMatches(root+row.path,row.sha))return false;
    return true;
}

class Converter {
    bool tried_=false;
    winrt::com_ptr<IUnknown> client_;
    GUID candidate_=Guid(L"{C4445657-6908-45EB-A6B9-2F1EA4B2A03A}");
    bool Initialize() {
        if(tried_)return !!client_;tried_=true;
        if(!InspectedBuild())return false;
        const auto clsid=Guid(L"{898F8BC2-C6E3-4CD7-B04A-72E5B490B4C6}");
        const auto iid=Guid(L"{F7445657-FC22-11E3-A6AD-B4B52FE06611}");
        winrt::com_ptr<IUnknown> client;
        if(FAILED(CoCreateInstance(clsid,nullptr,CLSCTX_INPROC_SERVER,iid,client.put_void())))return false;
        if(FAILED(Call<3>(client.get(),(BOOL)TRUE)))return false;
        // Local conversion sources only. The native lexicon-download source and
        // cloud proxy are deliberately absent. No feedback/history APIs exist
        // in this adapter's call surface.
        const auto pinyin=Guid(L"{32314BC0-BE41-42EA-89B5-2CE53085E22D}");
        const auto advanced=Guid(L"{5593941A-F61C-49C3-85F1-D00EBF0D4EB2}");
        USHORT source=0;
        if(FAILED(Call<7>(client.get(),&pinyin,(ULONG)1,&source))||
           FAILED(Call<7>(client.get(),&advanced,(ULONG)1,&source)))return false;
        const auto bagClass=Guid(L"{26445657-50E1-4C9F-8378-FF028FD26816}");
        const auto bagIid=Guid(L"{47445657-8D68-4B3B-B716-B0DEBDD9B3F5}");
        const auto contextKey=Guid(L"{A78270F4-01B4-472C-9CEA-762D1CB294F6}");
        const auto inputType=Guid(L"{6035EA3F-3752-4739-B313-75B9FFC4B245}");
        winrt::com_ptr<IUnknown> bag;
        if(FAILED(CoCreateInstance(bagClass,nullptr,CLSCTX_INPROC_SERVER,bagIid,bag.put_void())))return false;
        const DWORD zero=0;
        if(FAILED(Call<3>(bag.get(),&contextKey,reinterpret_cast<const BYTE*>(&zero),(ULONG)sizeof(zero))))return false;
        Fields<80> context;
        context.Put<DWORD>(0,0x1f);context.Put<WORD>(4,0x0804);context.Put(8,&zero);context.Put<DWORD>(16,1);
        context.Put(36,inputType);context.Put<DWORD>(52,0x40004);context.Put(56,bag.get());
        if(FAILED(Call<6>(client.get(),context.bytes.data())))return false;
        client_=std::move(client);return true;
    }
public:
    struct Row {std::wstring display;CandidateData data;bool decoded=false;};
    HRESULT Query(const std::string& raw,std::vector<Row>& words,unsigned& count) {
        words.clear();count=0;
        if(raw.empty()||raw.size()>256)return E_INVALIDARG;
        // This native entry counts spaces differently in its consumed prefix.
        // Space-separated diagnostic inputs retain the public provider path.
        for(char c:raw)if((c<'a'||c>'z')&&c!='\'')return E_INVALIDARG;
        if(!Initialize())return E_NOINTERFACE;
        const DWORD length=(DWORD)raw.size();std::vector<BYTE> encoded(sizeof(length)+length*sizeof(wchar_t));
        memcpy(encoded.data(),&length,sizeof(length));
        for(size_t i=0;i<raw.size();++i){const wchar_t c=(wchar_t)raw[i];memcpy(encoded.data()+sizeof(length)+i*sizeof(c),&c,sizeof(c));}
        Fields<56> query;query.Put<DWORD>(0,0x4b);query.Put<DWORD>(4,0x1002);
        query.Put<DWORD>(8,105);query.Put<DWORD>(12,3);query.Put<DWORD>(16,250);
        winrt::com_ptr<IUnknown> list;
        HRESULT hr=Call<17>(client_.get(),(BOOL)TRUE,encoded.data(),(ULONG)encoded.size(),query.bytes.data(),list.put());
        if(SUCCEEDED(hr)&&list) {
            ULONG size=0;hr=Call<3>(list.get(),&size);count=size;
            if(size>1200)hr=E_UNEXPECTED;
            for(ULONG i=0;SUCCEEDED(hr)&&i<size&&i<105;++i) {
                winrt::com_ptr<IUnknown> item,candidate;hr=Call<4>(list.get(),i,item.put());
                if(FAILED(hr)||!item){hr=FAILED(hr)?hr:E_UNEXPECTED;break;}
                hr=item->QueryInterface(candidate_,candidate.put_void());if(FAILED(hr))break;
                Fields<72> property;property.Put<DWORD>(0,0x83);
                hr=Call<5>(candidate.get(),property.bytes.data());if(FAILED(hr))break;
                const wchar_t* text=property.Get<const wchar_t*>(16);
                if(!text){hr=E_UNEXPECTED;break;}
                const size_t length=wcsnlen_s(text,1025);
                if(!length||length>1024){hr=E_UNEXPECTED;break;}
                // GetPropertyReference is borrowed. Copy while its COM owner is
                // alive, and never free its strings or retain pointers in cache.
                Row row;row.display.assign(text,length);
                const auto payload=property.Get<const BYTE*>(48);
                const auto size=property.Get<DWORD>(56);
                row.decoded=CandidatePayload(payload,size).Decode(row.data)&&row.data.original==raw;
                words.push_back(std::move(row));
            }
        } else if(SUCCEEDED(hr))hr=E_UNEXPECTED;
        if(FAILED(hr)){words.clear();client_=nullptr;} // Public fallback on this worker from now on.
        return hr;
    }
};
}

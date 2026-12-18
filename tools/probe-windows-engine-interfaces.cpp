// Synthetic, read-only capability probe. Never activates/switches a TIP and never calls SetResult.
#include <windows.h>
#include <msctf.h>
#include <ctffunc.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Text.h>
#include <cstdio>
#include <string>

static void Hr(const char* name, HRESULT hr) { printf("%s 0x%08x\n",name,(unsigned)hr); }
int main() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    try {
        winrt::Windows::Data::Text::TextReverseConversionGenerator reverse(L"zh-Hans");
        printf("reverse resolved=%s missing=%d\n",winrt::to_string(reverse.ResolvedLanguage()).c_str(),reverse.LanguageAvailableButNotInstalled());
        for(const auto* input:{L"你好",L"我是中国人",L"西安",L"先",L"输入法",L"重庆银行"}) {
            try { auto result=reverse.ConvertBackAsync(input).get();printf("reverse %s -> %s\n",winrt::to_string(input).c_str(),winrt::to_string(result).c_str()); }
            catch(const winrt::hresult_error&e){Hr("reverse query",e.code());}
        }
    } catch(const winrt::hresult_error&e){Hr("reverse activation",e.code());}
    CLSID clsid{}; CLSIDFromString(L"{81D4E9C9-1D3B-41BC-9E6C-4B40BF79E35E}",&clsid);
    IUnknown* tip=nullptr; HRESULT hr=CoCreateInstance(clsid,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&tip));Hr("TIP create without activation",hr);
    if(tip) {
        ITfFunctionProvider* provider=nullptr; hr=tip->QueryInterface(IID_PPV_ARGS(&provider));Hr("TIP function provider",hr);
        if(provider) {
            ITfFnSearchCandidateProvider* search=nullptr;
            hr=provider->GetFunction(GUID_NULL,__uuidof(ITfFnSearchCandidateProvider),(IUnknown**)&search);Hr("search function",hr);
            if(search) {
                BSTR query=SysAllocString(L"woshizhongguoren"),app=SysAllocString(L"");ITfCandidateList*list=nullptr;
                hr=search->GetSearchCandidates(query,app,&list);Hr("search query",hr);
                if(list){ULONG count=0;list->GetCandidateNum(&count);printf("search count=%lu\n",count);
                    for(ULONG i=0;i<count&&i<10;i++){ITfCandidateString*row=nullptr;if(SUCCEEDED(list->GetCandidate(i,&row))&&row){BSTR text=nullptr;if(SUCCEEDED(row->GetString(&text))){printf("search %lu %s\n",i,winrt::to_string(text).c_str());SysFreeString(text);}row->Release();}}list->Release();}
                SysFreeString(query);SysFreeString(app);search->Release();
            }
            provider->Release();
        }
        tip->Release();
    }
    return 0;
}

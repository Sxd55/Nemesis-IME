// Read-only Windows dictionary check. No Add/Ignore/AutoCorrect/history APIs.
#include <windows.h>
#include <spellcheck.h>
#include <cstdio>
#include <initializer_list>
int main(){
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ISpellCheckerFactory* factory=nullptr;auto hr=CoCreateInstance(__uuidof(SpellCheckerFactory),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory));
    printf("factory=0x%08x\n",(unsigned)hr);if(!factory)return 1;
    BOOL supported=FALSE;factory->IsSupported(L"en-US",&supported);printf("en-US supported=%d\n",supported);
    ISpellChecker* checker=nullptr;hr=factory->CreateSpellChecker(L"en-US",&checker);printf("create=0x%08x\n",(unsigned)hr);
    if(checker){LPWSTR provider=nullptr;if(SUCCEEDED(checker->get_Id(&provider))&&provider){printf("provider=%ls\n",provider);CoTaskMemFree(provider);}
        for(const auto* word:{L"browser",L"clipboard",L"desktop",L"backup",L"network",L"hello",L"nihao",L"can",L"shanghai",L"asdfghjkl"}){
        IEnumSpellingError* errors=nullptr;hr=checker->Check(word,&errors);bool correct=false;
        if(SUCCEEDED(hr)&&errors){ISpellingError* first=nullptr;hr=errors->Next(&first);correct=hr==S_FALSE&&first==nullptr;if(first)first->Release();errors->Release();}
        printf("%ls correct=%d status=0x%08x\n",word,correct,(unsigned)hr);
    }checker->Release();}
    factory->Release();CoUninitialize();return 0;
}

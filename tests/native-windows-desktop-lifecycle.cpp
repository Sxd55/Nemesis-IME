#include "../WindowsPinyin.h"
#include "../WindowsDesktopPinyin.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
static unsigned checks=0;
static void Check(bool ok,const char* name){if(!ok){printf("FAIL %s\n",name);std::abort();}++checks;}
int main(){
    Check(winpinyin::desktop::InspectedBuild(),"private ABI matches the exact inspected local Windows DLLs");
    // Each owner destroys its last MTA. No STA is kept alive to mask stale
    // activation-factory caching, the regression found by TSF fixture churn.
    for(unsigned i=0;i<30;++i){
        winpinyin::Converter owner;
        auto result=owner.Query("nihao");
        Check(SUCCEEDED(result.status)&&!result.candidates.empty()&&result.candidates[0].text==L"你好","new owner converts after previous MTA teardown");
#if defined(MNEMOSYNE_WINDOWS_PUBLIC_ONLY)
        Check(!result.desktopUsed,"public-only control never uses the private entry");
#else
        Check(result.desktopUsed,"supported build uses the inspected native conversion entry");
#endif
        result=owner.Query("ni hao");
        Check(SUCCEEDED(result.status)&&!result.desktopUsed&&!result.candidates.empty()&&result.candidates[0].text==L"你好"&&result.candidates[0].remaining.empty(),"space-separated input falls back to public conversion without partial consumption");
        result=owner.Query("ni'hao");
        const auto found=std::find_if(result.candidates.begin(),result.candidates.end(),[](const auto& row){return row.text==L"你";});
        Check(SUCCEEDED(result.status)&&found!=result.candidates.end()&&found->remaining=="'hao","native prefix consumption keeps exact explicit separator");
    }
    printf("PASS %u native/public lifecycle checks over 30 owners\n",checks);return 0;
}

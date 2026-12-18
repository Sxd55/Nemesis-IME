// Behavioral contract for the replacement backend. Real Windows API, synthetic
// inputs, isolated personal preferences. No installed TIP/host/window activation.
#include "../WindowsPinyin.h"
#include "../PersonalMemory.h"
#include <cassert>
#include <filesystem>
#include <cstdio>
#include <thread>
#include <chrono>

static int checks=0;
static void Check(bool value,const char* name){if(!value){printf("FAIL %s\n",name);std::abort();}++checks;printf("PASS %s\n",name);}
static void Boundary(const char* raw,const wchar_t* text,size_t consumed,const char* remaining){
    winpinyin::Candidate result;
    Check(winpinyin::Align(raw,text,result)&&result.consumed==consumed&&result.remaining==remaining&&
        std::string(raw).substr(result.consumed)==result.remaining,"selected text preserves exact unconsumed raw bytes");
}
static size_t Index(const std::vector<winpinyin::Candidate>& rows,const std::wstring& text){
    for(size_t i=0;i<rows.size();++i)if(rows[i].text==text)return i;return SIZE_MAX;
}
int wmain(){
    Boundary("nihao",L"你",2,"hao");Boundary("ni'hao",L"你",2,"'hao");
    Boundary("ni'hao",L"你好",6,"");Boundary("xi'an",L"西",2,"'an");
    Boundary("xian",L"先",4,"");Boundary("xian",L"西安",4,"");
    Boundary("xian",L"西",2,"an");Boundary("xiang",L"西",2,"ang");
    Boundary("woshizgr",L"我是中国人",8,"");Boundary("jttqhh",L"今天天气",4,"hh");
    Boundary("shurufazhendehenhaoyong",L"输入法",7,"zhendehenhaoyong");
    Boundary("zhon",L"中",4,"");Boundary("lue",L"略",3,"");
    Boundary("'hao",L"好",4,"");Boundary("nihao'",L"你好",6,"");
    Boundary("yihuir",L"一会儿",6,"");Boundary("jintianwanr",L"今天玩儿",11,"");
    winpinyin::Candidate invalid;
    Check(!winpinyin::Align("nihao",L"苹果",invalid),"unrelated candidate is never assigned full-input consumption");
    Check(!winpinyin::Align("nihao",L"🙂",invalid),"unverifiable output cannot silently consume input");
    Check(!winpinyin::Align("ni\thao",L"你好",invalid),"control characters rejected");
    Check(!winpinyin::Align(std::string(257,'n'),L"你",invalid),"input work is bounded");
    Check(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)),"test caller is TSF-style STA");
    {
        winpinyin::Converter cached;
        auto firstPageOnly=cached.Query("shurufazhendehenhaoyong",7);
        auto full=cached.Query("shurufazhendehenhaoyong",105);
        Check(SUCCEEDED(firstPageOnly.status)&&!firstPageOnly.cacheHit&&SUCCEEDED(full.status)&&full.cacheHit&&full.providerMs==0,
              "editing reuse avoids another Windows call, even after a small-page request");
        Check(full.candidates.size()>firstPageOnly.candidates.size(),"small-page cache retains later pages for selection");
        bool same=true;
        for(size_t i=0;i<firstPageOnly.candidates.size();++i) {
            const auto& a=firstPageOnly.candidates[i];const auto& b=full.candidates[i];
            same=same&&a.text==b.text&&a.pinyin==b.pinyin&&a.remaining==b.remaining&&
                a.consumed==b.consumed&&a.systemIndex==b.systemIndex&&a.source==b.source;
        }
        Check(same,"cache retains candidate order, exact consumption, pronunciation and provenance");
        auto base=cached.Query("shi");
        auto repeat=cached.Query("shi");
        Check(repeat.cacheHit,"repeat reading uses only the base-candidate cache");
        py::PersonalMemory choices;
        auto receipt=choices.LearnWordWithReceipt("shi",L"诗",true);
        choices.ApplyExplicitChoice(repeat.candidates);
        Check(repeat.candidates.front().text==L"诗","new explicit preference applies immediately to cached base candidates");
        Check(choices.UndoWordReceipt(receipt),"cached base does not own a personal learning receipt");
        auto undone=cached.Query("shi");choices.ApplyExplicitChoice(undone.candidates);
        Check(undone.cacheHit&&undone.candidates.front().text==base.candidates.front().text,
              "undo immediately restores system ordering without waiting for cache expiry");
        Check(FAILED(cached.Query("").status),"cache cannot satisfy an invalid empty request");
        cached.ClearCache();
        auto cleared=cached.Query("shi");
        Check(SUCCEEDED(cleared.status)&&!cleared.cacheHit,"explicit invalidation forces a fresh Windows conversion");
        std::this_thread::sleep_for(std::chrono::milliseconds(2050));
        auto expired=cached.Query("shi");
        Check(SUCCEEDED(expired.status)&&!expired.cacheHit,"old base candidate lists expire instead of hiding system changes indefinitely");
        winpinyin::Converter separate;
        auto isolated=separate.Query("shi");
        Check(SUCCEEDED(isolated.status)&&!isolated.cacheHit,"converter owners never share a process-global raw-input cache");
    }
    LONG references=0;
    {
        winpinyin::Converter converter(&references);
        Check(FAILED(converter.Query("").status),"empty query rejected without starting worker");
        Check(!references,"empty query holds no module lease");
        auto result=converter.Query("shurufazhendehenhaoyong");
        Check(SUCCEEDED(result.status)&&!result.candidates.empty()&&result.candidates[0].text==L"输入法真的很好用","Windows converts a full sentence from STA caller");
        Check(references==1,"in-flight MTA lifetime retains DLL");
        Check(result.candidates[0].remaining.empty(),"full sentence consumes whole reading");
        const auto part=Index(result.candidates,L"输入法");
        Check(part!=SIZE_MAX&&result.candidates[part].remaining=="zhendehenhaoyong","actual Windows prefix keeps sentence suffix");
        for(size_t i=1;i<result.candidates.size();++i) {
            const auto& a=result.candidates[i-1];const auto& b=result.candidates[i];
            Check((a.remaining.empty()||!b.remaining.empty())&&
                (a.remaining.empty()!=b.remaining.empty()||a.systemIndex<b.systemIndex),"complete input precedes prefixes; Windows order within each group is stable");
        }
        auto leading=converter.Query("'hao");
        Check(SUCCEEDED(leading.status)&&!leading.candidates.empty()&&leading.candidates[0].text==L"好"&&leading.candidates[0].remaining.empty(),"retained leading separator works on next conversion");
        auto mixed=converter.Query("woshizgr");
        Check(SUCCEEDED(mixed.status)&&mixed.candidates[0].text==L"我是中国人","Windows handles mixed full and abbreviated pinyin");
        auto initials=converter.Query("jttqhh");
        Check(SUCCEEDED(initials.status)&&initials.candidates[0].text==L"今天天气很好","Windows handles sentence initials");
        auto phrase=converter.Query("bjdx");
        Check(SUCCEEDED(phrase.status)&&phrase.candidates[0].text==L"北京大学","complete abbreviation beats an unrelated short prefix");
        auto firstPage=converter.Query("bjdx",7);bool sameFirstPage=firstPage.candidates.size()==7;
        for(size_t i=0;i<firstPage.candidates.size();++i)sameFirstPage=sameFirstPage&&firstPage.candidates[i].text==phrase.candidates[i].text;
        Check(sameFirstPage,"small and full candidate requests have identical first page");
        auto english=converter.Query("hello");
        Check(SUCCEEDED(english.status)&&english.candidates[0].text==L"hello"&&english.candidates[0].source==winpinyin::Candidate::Source::WindowsSpelling,"Windows dictionary recognizes English without the old English lexicon");
        auto chinese=converter.Query("shanghai");
        Check(SUCCEEDED(chinese.status)&&chinese.candidates[0].text==L"上海","an English dictionary entry cannot displace exact full pinyin");
        auto oneSyllable=converter.Query("can");
        Check(SUCCEEDED(oneSyllable.status)&&oneSyllable.candidates[0].text!=L"can","English collision preserves Chinese single-syllable input");
        converter.Query(std::string(200,'a'),105,0); // Invalidate, regardless of race outcome.
        auto latest=converter.Query("hao");
        Check(SUCCEEDED(latest.status)&&latest.candidates[0].text==L"好","timed-out older query cannot overwrite later input");
        auto base=converter.Query("shi");const size_t before=Index(base.candidates,L"诗");
        Check(before>0&&before!=SIZE_MAX,"synthetic non-default memory target exists");
        py::PersonalMemory memory;
        for(unsigned i=0;i<30;++i)memory.LearnWordWithReceipt("shi",L"时",false);
        auto weak=base.candidates;memory.ApplyExplicitChoice(weak);
        Check(weak[0].text==base.candidates[0].text,"default weak evidence never overrides Windows base order");
        auto receipt=memory.LearnWordWithReceipt("shi",L"诗",true);
        auto learned=base.candidates;memory.ApplyExplicitChoice(learned);
        Check(receipt.Valid()&&learned[0].text==L"诗","explicit choice promotes an actual Windows candidate");
        auto expected=base.candidates;expected.erase(expected.begin()+before);
        Check(learned.size()==base.candidates.size(),"learning creates no invented base candidate");
        bool stable=true;for(size_t i=0;i<expected.size();++i)stable=stable&&learned[i+1].text==expected[i].text;
        Check(stable,"remaining Windows candidates retain their relative order");
        Check(memory.UndoWordReceipt(receipt),"receipt retracts only own confirmed preference");
        auto undone=base.candidates;memory.ApplyExplicitChoice(undone);
        Check(undone[0].text==base.candidates[0].text,"undo restores Windows default");
        Check(Index(undone,L"诗")==before,"undo restores exact original target rank");
        const auto directory=std::filesystem::absolute(std::filesystem::path("artifacts/windows-engine-20261021/memory-tests")/py::memory::UniqueId());
        std::filesystem::create_directories(directory);const auto path=(directory/"words.tsv").u8string();
        py::PersonalMemory writer,peer;Check(writer.LoadUserWords(path)&&peer.LoadUserWords(path),"two isolated app owners load preferences");
        const auto own=writer.LearnWordWithReceipt("shi",L"诗",true);Check(writer.SaveUserWords(path),"first app saves choice");
        peer.LearnWordWithReceipt("shi",L"诗",true);Check(peer.SaveUserWords(path)&&writer.LoadUserWords(path),"second app merges own contribution");
        Check(writer.UndoWordReceipt(own)&&writer.SaveUserWords(path)&&peer.LoadUserWords(path),"first app undoes without deleting peer contribution");
        auto shared=base.candidates;peer.ApplyExplicitChoice(shared);Check(shared[0].text==L"诗","peer contribution survives first app undo");
        py::memory::Store manager(2);Check(manager.Load(path),"memory manager reads new preference storage");
        std::vector<py::memory::Entry> entries;
        Check(py::memory::ReadEntries(path,2,entries)&&!entries.empty(),"manager obtains an optimistic revision");
        const auto revision=entries[0].revision;
        Check(manager.ForgetFile(path,{"shi",py::MemoryUtf8(L"诗")},revision),"forget invalidates the selected reading");
        Check(peer.LoadUserWords(path),"peer reloads forgotten generation");
        auto forgotten=base.candidates;peer.ApplyExplicitChoice(forgotten);Check(forgotten[0].text==base.candidates[0].text,"forget restores Windows default across owners");
        Check(Index(forgotten,L"诗")==before,"forget restores exact original target rank");
        printf("MEMORY_RANK {\"text\":\"poem\",\"before\":%zu,\"explicit_choice\":%zu,\"undo\":%zu,\"peer_survives_own_undo\":%zu,\"forget\":%zu}\n",before+1,Index(learned,L"诗")+1,Index(undone,L"诗")+1,Index(shared,L"诗")+1,Index(forgotten,L"诗")+1);
        auto sentence=converter.Query("shurufazhendehenhaoyong");
        py::PersonalMemory shortMemory;shortMemory.LearnWordWithReceipt("shu ru fa",L"输入法",true);
        shortMemory.ApplyExplicitChoice(sentence.candidates);
        Check(sentence.candidates[0].text==L"输入法真的很好用","remembered short word cannot hijack a full sentence");
        py::PersonalMemory compounds;compounds.LearnWordWithReceipt("wo ni hao",L"我你好",true);
        std::vector<winpinyin::Candidate> custom;
        compounds.AddExplicitPhrases("wonihao",custom,105);
        Check(custom.size()==1&&custom[0].text==L"我你好"&&custom[0].remaining.empty(),"explicitly constructed personal phrase survives new base engine");
        std::vector<winpinyin::Candidate> wrongReading;
        compounds.AddExplicitPhrases("wohao",wrongReading,105);
        Check(wrongReading.empty(),"personal phrase cannot erase a mismatching reading");
    }
    Check(!references,"worker joins before module lease released");
    CoUninitialize();printf("PASS %d Windows backend checks\n",checks);return 0;
}

#include "WindowsPinyin.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Text.h>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string_view>
#include <thread>
#include <limits>
#include <list>
#include <spellcheck.h>
#include <future>
#include <atomic>
#include "PinyinEngine.h"
#include "Lexicon.h"
#if !defined(MNEMOSYNE_WINDOWS_PUBLIC_ONLY) && defined(_WIN64)
#include "WindowsDesktopPinyin.h"
#endif

namespace winpinyin {
namespace {
struct ReadingEntry { uint32_t codepoint; const char* readings; };
#include "WindowsReadingData.inc"

std::string_view Readings(uint32_t cp) {
    const auto end = std::end(kWindowsReadings);
    const auto found = std::lower_bound(std::begin(kWindowsReadings),end,cp,
        [](const ReadingEntry& row,uint32_t value){ return row.codepoint < value; });
    return found != end && found->codepoint == cp ? found->readings : "";
}
bool Separator(char c) { return c == '\'' || c == ' '; }
struct Path { int cost=1000000; std::string pinyin; };
struct EnglishSpelling {
    bool tried=false;
    winrt::com_ptr<ISpellChecker> checker;
    bool IsWord(const std::string& raw) {
        if(raw.size()<2||raw.size()>64)return false;
        for(char c:raw)if(c<'a'||c>'z')return false;
        if(!tried) {
            tried=true;winrt::com_ptr<ISpellCheckerFactory> factory;
            if(SUCCEEDED(CoCreateInstance(__uuidof(SpellCheckerFactory),nullptr,CLSCTX_INPROC_SERVER,
                __uuidof(ISpellCheckerFactory),factory.put_void()))) {
                BOOL supported=FALSE;
                if(SUCCEEDED(factory->IsSupported(L"en-US",&supported))&&supported)
                    factory->CreateSpellChecker(L"en-US",checker.put());
            }
        }
        if(!checker)return false;
        const std::wstring word(raw.begin(),raw.end());winrt::com_ptr<IEnumSpellingError> errors;
        if(FAILED(checker->Check(word.c_str(),errors.put()))||!errors)return false;
        winrt::com_ptr<ISpellingError> first;
        return errors->Next(first.put())==S_FALSE&&!first;
    }
};

// 词库定位：优先本模块（tip_x64.dll / 测试 exe）所在目录，其次当前工作目录。
// 返回 UTF-8 路径；找不到返回空串（本地引擎保持关闭，纯 Windows 路径不受影响）。
std::string Utf8(const std::wstring& text) {
    if(text.empty())return {};
    const int size=WideCharToMultiByte(CP_UTF8,0,text.c_str(),(int)text.size(),nullptr,0,nullptr,nullptr);
    if(size<=0)return {};
    std::string out((size_t)size,'\0');
    WideCharToMultiByte(CP_UTF8,0,text.c_str(),(int)text.size(),out.data(),size,nullptr,nullptr);
    return out;
}
const int kModuleAnchor=0;
std::string LocateLexiconPath() {
    HMODULE self=nullptr;
    if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&kModuleAnchor),&self)&&self) {
        wchar_t buffer[MAX_PATH]{};
        const DWORD length=GetModuleFileNameW(self,buffer,MAX_PATH);
        if(length&&length<MAX_PATH) {
            std::wstring path(buffer,length);
            const auto slash=path.find_last_of(L"\\/");
            if(slash!=std::wstring::npos) {
                path.resize(slash+1);path+=L"tip_lex.dat";
                if(GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES)return Utf8(path);
            }
        }
    }
    wchar_t current[MAX_PATH]{};
    const DWORD length=GetCurrentDirectoryW(MAX_PATH,current);
    if(length&&length<MAX_PATH) {
        std::wstring path(current,length);
        if(!path.empty()&&path.back()!=L'\\')path+=L'\\';
        path+=L"tip_lex.dat";
        if(GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES)return Utf8(path);
    }
    return {};
}

// 本地离线引擎（Route B+ 的本地半边）。在独立加载线程上完成词库校验与映射，
// 之后只由 MTA 工作线程使用；不读写任何个人学习表。
struct LocalEngine {
    std::unique_ptr<py::Engine> engine;
    std::unique_ptr<py::Lexicon> lexicon;
    std::atomic<bool> loaded{false};
    std::shared_future<void> ready;
    void Load() {
        try {
            const auto path=LocateLexiconPath();
            if(path.empty())return;
            auto lex=std::make_unique<py::Lexicon>();
            if(!lex->Load(path))return;
            engine=std::make_unique<py::Engine>();lexicon=std::move(lex);
            loaded.store(true,std::memory_order_release);
        } catch(...) {engine.reset();lexicon.reset();}
    }
    bool Wait(std::chrono::milliseconds budget) {
        if(loaded.load(std::memory_order_acquire))return true;
        if(!ready.valid())return false;
        if(budget.count()>0)ready.wait_for(budget);
        return loaded.load(std::memory_order_acquire);
    }
    std::vector<std::wstring> Texts(const std::string& reading,int limit) {
        if(!loaded.load(std::memory_order_acquire)||reading.empty())return {};
        try { return py::CollectCandidatesEx(*engine,*lexicon,reading,limit); }
        catch(...) { return {}; }
    }
};

bool HasUpper(const std::string& raw) {
    for(char c:raw)if(c>='A'&&c<='Z')return true;
    return false;
}
// 中英混输切分：大写字母开启一个英文片段，片段延续到隔音符/空格或末尾；
// 其余小写部分按拼音转换。例：dakaiVSCode -> [dakai][VSCode]，yongGit'guanli -> [yong][Git][guanli]。
struct MixedPiece { bool english=false; std::string text; };
std::vector<MixedPiece> SplitMixed(const std::string& raw) {
    std::vector<MixedPiece> pieces;
    size_t i=0;
    while(i<raw.size()) {
        if(Separator(raw[i])){++i;continue;}
        MixedPiece piece;
        if(raw[i]>='A'&&raw[i]<='Z') {
            piece.english=true;
            while(i<raw.size()&&!Separator(raw[i]))piece.text+=raw[i++];
        } else {
            while(i<raw.size()&&!Separator(raw[i])&&!(raw[i]>='A'&&raw[i]<='Z'))piece.text+=raw[i++];
        }
        if(!piece.text.empty())pieces.push_back(std::move(piece));
    }
    return pieces;
}
}

bool Align(const std::string& raw, const std::wstring& text, Candidate& out) {
    out.pinyin.clear();out.remaining.clear();out.consumed=0;
    if(raw.empty()||raw.size()>256||text.empty()||text.size()>256)return false;
    for(char c:raw)if((c<'a'||c>'z')&&!Separator(c))return false;
    std::vector<Path> paths(raw.size()+1),next(raw.size()+1);paths[0].cost=0;
    for(size_t ci=0;ci<text.size();++ci) {
        uint32_t cp=(uint32_t)text[ci];
        if(cp>=0xd800&&cp<=0xdbff&&ci+1<text.size()) {
            const uint32_t low=(uint32_t)text[++ci];if(low<0xdc00||low>0xdfff)return false;
            cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);
        }
        auto readings=Readings(cp);if(readings.empty())return false;
        std::fill(next.begin(),next.end(),Path{});
        for(size_t start=0;start<raw.size();++start) {
            if(paths[start].cost>=1000000)continue;
            size_t at=start;while(at<raw.size()&&Separator(raw[at]))++at;
            if(at==raw.size())continue;
            size_t tokenEnd=at;while(tokenEnd<raw.size()&&!Separator(raw[tokenEnd]))++tokenEnd;
            for(size_t begin=0;begin<readings.size();) {
                size_t end=readings.find(' ',begin);if(end==std::string_view::npos)end=readings.size();
                auto syllable=readings.substr(begin,end-begin);begin=end+1;
                const auto match=[&](std::string_view written,size_t count,int penalty) {
                    if(count==0||at+count>tokenEnd||raw.compare(at,count,written.data(),count))return;
                    auto& target=next[at+count];const int cost=paths[start].cost+penalty;
                    if(cost<target.cost) { target.cost=cost;target.pinyin=paths[start].pinyin;
                        if(!target.pinyin.empty())target.pinyin+=' ';target.pinyin+=syllable; }
                };
                match(syllable,syllable.size(),0);
                if((cp==0x513f||cp==0x5152)&&ci+1==text.size())match("r",1,0);
                if(syllable=="lve")match("lue",3,0);
                if(syllable=="nve")match("nue",3,0);
                // zh/ch/sh and one-letter shorthand; no invented word score.
                size_t initial=syllable.size()>1&&syllable[1]=='h'&&
                    (syllable[0]=='z'||syllable[0]=='c'||syllable[0]=='s')?2:1;
                if(syllable.size()>initial)match(syllable,initial,8);
                if(initial==2)match(syllable,1,9);
                // The final syllable may be incomplete while the user types.
                // It must reach the actual end, never eat an unrelated suffix.
                if(tokenEnd==raw.size()&&ci+1==text.size()) {
                    size_t count=raw.size()-at;
                    if(count>initial&&count<syllable.size())match(syllable,count,4);
                }
            }
        }
        paths.swap(next);
    }
    size_t best=0;int cost=1000000;
    for(size_t at=1;at<paths.size();++at) {
        if(paths[at].cost<cost||(paths[at].cost==cost&&at>best)) {best=at;cost=paths[at].cost;}
    }
    if(!best||cost>=1000000)return false;
    size_t end=best;while(end<raw.size()&&Separator(raw[end]))++end;
    // Preserve separators belonging to a remaining segment. Trailing separators
    // alone are consumed; otherwise remaining is an exact raw substring.
    out.consumed=end==raw.size()?end:best;
    out.pinyin=paths[best].pinyin;out.remaining=raw.substr(out.consumed);
    return true;
}

struct Converter::State {
    using Clock=std::chrono::steady_clock;
    struct Cached { std::string raw;Result result;Clock::time_point expires;size_t bytes=0; };
    static constexpr size_t kCacheEntries=64,kCacheBytes=2*1024*1024;
    std::mutex mutex;std::condition_variable changed;
    bool stop=false,pending=false;uint64_t sequence=0,finished=0;
    std::string raw;Result result;
    std::list<Cached> cache;size_t cacheBytes=0;uint64_t cacheGeneration=0;
    std::thread worker;LONG* references=nullptr;
    explicit State(LONG* refs):references(refs) {}
    void PruneCache() { // mutex held; payload plus container/string capacity counted.
        const auto now=Clock::now();
        for(auto it=cache.begin();it!=cache.end();) {
            if(it->expires<=now){cacheBytes-=it->bytes;it=cache.erase(it);}else ++it;
        }
    }
    void StoreCache(const std::string& input,const Result& output) {
        if(FAILED(output.status))return;
        PruneCache();
        for(auto it=cache.begin();it!=cache.end();++it)if(it->raw==input) {
            cacheBytes-=it->bytes;cache.erase(it);break;
        }
        Cached row{input,output,Clock::now()+std::chrono::seconds(2)};
        row.bytes=sizeof(Cached)+2*sizeof(void*)+row.raw.capacity()+1+
            row.result.candidates.capacity()*sizeof(Candidate);
        for(const auto& item:row.result.candidates)row.bytes+=(item.text.capacity()+1)*sizeof(wchar_t)+
            item.pinyin.capacity()+1+item.remaining.capacity()+1;
        if(row.bytes>kCacheBytes)return;
        while(!cache.empty()&&(cache.size()>=kCacheEntries||cacheBytes+row.bytes>kCacheBytes)) {
            cacheBytes-=cache.back().bytes;cache.pop_back();
        }
        cacheBytes+=row.bytes;cache.push_front(std::move(row));
    }
    // Route B+：Windows 转换优先，本地离线引擎补位与补全。
    //   ① 受支持的桌面版本走原生桌面转换；否则走公开 TextConversionGenerator。
    //   ② 公开接口失败（如隔离桌面 CoreUI 0x87B20809）后冷却 30 秒，期间不再重试，
    //      按键只付本地引擎的毫秒级开销。
    //   ③ Windows 成功时，其完整候选顺序保持不变；本地引擎最多补 4 个 Windows 缺失的整串候选，
    //      放在 Windows 完整候选之后、前缀候选之前，永不抢首选。
    //   ④ 所有本地候选都必须通过 Align 读音校验，保证消费边界与剩余拼音精确。
    void Run() {
        LocalEngine local;
        std::thread loader;
        try {
            std::packaged_task<void()> task([&local]{local.Load();});
            local.ready=task.get_future().share();
            loader=std::thread(std::move(task));
        } catch(...) {local.ready=std::shared_future<void>();}
        struct Joiner { std::thread& t; ~Joiner(){ if(t.joinable())t.join(); } } joiner{loader};
        try {
            struct Apartment {
                Apartment(){winrt::init_apartment(winrt::apartment_type::multi_threaded);}
                ~Apartment(){winrt::uninit_apartment();}
            } apartment;
            // Own the factory on this worker. The convenience constructor's
            // process-wide agile cache can outlive the last MTA and retain a
            // stale server pointer after successive TIP contexts are released.
            winrt::Windows::Data::Text::TextConversionGenerator generator{nullptr};
            bool available=false;
            HRESULT unavailableStatus=HRESULT_FROM_WIN32(ERROR_RESOURCE_LANG_NOT_FOUND);
            try {
                auto factory=winrt::get_activation_factory<winrt::Windows::Data::Text::ITextConversionGeneratorFactory>(
                    L"Windows.Data.Text.TextConversionGenerator");
                generator=factory.Create(L"zh-Hans");
                available=generator.ResolvedLanguage()==L"zh-Hans"&&!generator.LanguageAvailableButNotInstalled();
            } catch(const winrt::hresult_error& error) {unavailableStatus=error.code();available=false;}
#if defined(MNEMOSYNE_TEST_FORCE_LOCAL)
            // 仅测试构建：模拟隔离桌面 CoreUI 不可用（0x87B20809），验证本地补位路径。
            available=false;unavailableStatus=(HRESULT)0x87B20809L;
#endif
#if !defined(MNEMOSYNE_WINDOWS_PUBLIC_ONLY) && defined(_WIN64)
            desktop::Converter desktop;
#endif
            EnglishSpelling english;
            Clock::time_point cooldownUntil{};HRESULT cooldownStatus=S_OK;
            // 单段转换：只产生中文候选（不含英文拼写），返回 Windows 是否成功与本地是否就绪。
            auto convert=[&](const std::string& input,Result& output,bool& windowsOk,bool& localReady) {
                windowsOk=false;localReady=false;
                const auto start=Clock::now();
                const size_t first=input.find_first_not_of("' ");
                const auto reading=first==std::string::npos?std::string():input.substr(first);
                // One fixed provider budget: asking for a smaller visible
                // page must not change which complete conversions lead it.
                std::vector<std::wstring> texts;HRESULT windowsStatus=S_OK;
#if !defined(MNEMOSYNE_WINDOWS_PUBLIC_ONLY) && defined(_WIN64)
                std::vector<desktop::Converter::Row> nativeRows;
                unsigned nativeCount=0;HRESULT nativeStatus=E_FAIL;
                try {
#if defined(MNEMOSYNE_TEST_FORCE_LOCAL)
                    nativeStatus=E_NOINTERFACE;
#else
                    nativeStatus=desktop.Query(reading,nativeRows,nativeCount);
#endif
                }
                catch(...) { nativeStatus=E_FAIL;nativeRows.clear(); }
                const bool nativeUsed=SUCCEEDED(nativeStatus);
                if(nativeUsed) {
                    output.desktopUsed=true;windowsOk=true;
                    output.systemCount=nativeCount;
                    for(const auto& row:nativeRows)texts.push_back(row.decoded?row.data.text:row.display);
                }
                if(!nativeUsed)
#endif
                {
                    if(!available)windowsStatus=unavailableStatus;
                    else if(Clock::now()<cooldownUntil)windowsStatus=cooldownStatus;
                    else try {
                        auto rows=generator.GetCandidatesAsync(winrt::to_hstring(reading),105).get();
                        output.systemCount=rows.Size();for(const auto& row:rows)texts.emplace_back(row);
                        windowsOk=true;
                    } catch(const winrt::hresult_error& error) {
                        windowsStatus=error.code();cooldownStatus=windowsStatus;
                        cooldownUntil=Clock::now()+std::chrono::seconds(30);
                    } catch(...) {
                        windowsStatus=E_FAIL;cooldownStatus=windowsStatus;
                        cooldownUntil=Clock::now()+std::chrono::seconds(30);
                    }
                }
                output.windowsStatus=windowsStatus;
                unsigned index=0;
                for(const auto& row:texts) {
                    Candidate candidate;candidate.text=row;candidate.systemIndex=index++;
                    bool aligned=false;
#if !defined(MNEMOSYNE_WINDOWS_PUBLIC_ONLY) && defined(_WIN64)
                    if(nativeUsed&&nativeRows[candidate.systemIndex].decoded) {
                        const auto& data=nativeRows[candidate.systemIndex].data;
                        size_t used=0;
                        if(desktop::CandidateBoundary(input,data,used)) {
                            candidate.consumed=used;candidate.remaining=input.substr(used);
                            candidate.pinyin=data.pinyin;aligned=true;
                        }
                    }
#endif
                    if(aligned||Align(input,candidate.text,candidate))output.candidates.push_back(std::move(candidate));
                    else ++output.unalignedCount;
                }
                // This public API serves search suggestions and interleaves
                // short prefixes with whole-input conversions. Typing must
                // prefer candidates that account for the whole composition.
                std::stable_partition(output.candidates.begin(),output.candidates.end(),
                    [](const Candidate& row){return row.remaining.empty();});
                output.providerMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
                // 本地引擎：Windows 失败时最多等待词库加载 250ms；Windows 成功时不等待。
                localReady=local.Wait(std::chrono::milliseconds(windowsOk?0:250));
                if(!localReady)return;
                const auto exists=[&](const std::wstring& text){
                    return std::any_of(output.candidates.begin(),output.candidates.end(),[&](const Candidate& row){return row.text==text;});
                };
                const auto localTexts=local.Texts(reading,windowsOk?24:105);
                if(windowsOk) {
                    std::vector<Candidate> extra;
                    for(size_t i=0;i<localTexts.size()&&extra.size()<4;++i) {
                        if(exists(localTexts[i]))continue;
                        Candidate candidate;candidate.source=Candidate::Source::LocalHybrid;
                        candidate.text=localTexts[i];candidate.systemIndex=1000+(unsigned)i;
                        if(Align(input,candidate.text,candidate)&&candidate.remaining.empty())extra.push_back(std::move(candidate));
                    }
                    const auto boundary=std::find_if(output.candidates.begin(),output.candidates.end(),
                        [](const Candidate& row){return !row.remaining.empty();});
                    output.candidates.insert(boundary,std::make_move_iterator(extra.begin()),std::make_move_iterator(extra.end()));
                } else {
                    output.hybridFallback=true;
                    for(size_t i=0;i<localTexts.size()&&output.candidates.size()<105;++i) {
                        if(exists(localTexts[i]))continue;
                        Candidate candidate;candidate.source=Candidate::Source::LocalHybrid;
                        candidate.text=localTexts[i];candidate.systemIndex=(unsigned)i;
                        if(Align(input,candidate.text,candidate))output.candidates.push_back(std::move(candidate));
                    }
                    std::stable_partition(output.candidates.begin(),output.candidates.end(),
                        [](const Candidate& row){return row.remaining.empty();});
                }
            };
            for(;;) {
                std::unique_lock<std::mutex> lock(mutex);
                changed.wait(lock,[&]{return stop||pending;});if(stop)break;
                const auto id=sequence;const auto generation=cacheGeneration;const auto input=raw;pending=false;lock.unlock();
                Result output;
                try {
                    if(HasUpper(input)) {
                        // 中英混输：拼音片段取整串首选，英文片段原样保留大小写。
                        const auto start=Clock::now();
                        std::wstring composite,literal;bool converted=false;
                        for(const auto& piece:SplitMixed(input)) {
                            std::wstring plain(piece.text.begin(),piece.text.end());
                            literal+=plain;
                            if(piece.english){composite+=plain;continue;}
                            Result part;bool windowsOk=false,localReady=false;
                            convert(piece.text,part,windowsOk,localReady);
                            output.desktopUsed=output.desktopUsed||part.desktopUsed;
                            output.hybridFallback=output.hybridFallback||part.hybridFallback;
                            if(FAILED(part.windowsStatus))output.windowsStatus=part.windowsStatus;
                            const auto best=std::find_if(part.candidates.begin(),part.candidates.end(),
                                [](const Candidate& row){return row.remaining.empty();});
                            if(best!=part.candidates.end()){composite+=best->text;converted=true;}
                            else composite+=plain;
                        }
                        if(converted&&composite!=literal) {
                            Candidate mixed;mixed.source=Candidate::Source::MixedInput;mixed.text=composite;
                            mixed.consumed=input.size();mixed.systemIndex=0;
                            output.candidates.push_back(std::move(mixed));
                        }
                        if(!literal.empty()) {
                            Candidate plain;plain.source=Candidate::Source::MixedInput;plain.text=literal;
                            plain.consumed=input.size();plain.systemIndex=1;
                            output.candidates.push_back(std::move(plain));
                        }
                        output.providerMs=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
                        output.status=S_OK;
                    } else {
                        bool windowsOk=false,localReady=false;
                        convert(input,output,windowsOk,localReady);
                        // Use the OS spelling dictionary for genuine English words,
                        // not the retired hand-maintained English word list. Exact
                        // full pinyin such as "can"/"shanghai" keeps Chinese priority.
                        const bool fullPinyin=std::any_of(output.candidates.begin(),output.candidates.end(),[&](const auto& row){
                            if(!row.remaining.empty())return false;
                            auto written=row.pinyin;written.erase(std::remove(written.begin(),written.end(),' '),written.end());
                            return written==input;
                        });
                        bool englishWord=false;
                        if(!fullPinyin&&english.IsWord(input)) {
                            englishWord=true;
                            Candidate word;word.source=Candidate::Source::WindowsSpelling;word.text.assign(input.begin(),input.end());
                            word.consumed=input.size();word.systemIndex=UINT_MAX;
                            output.candidates.insert(output.candidates.begin(),std::move(word));
                        }
                        if(output.candidates.size()>105)output.candidates.resize(105);
                        // Windows 与本地都不可用且没有英文命中时，如实报告 Windows 错误。
                        output.status=(windowsOk||localReady||englishWord)?S_OK:output.windowsStatus;
                    }
                }catch(const winrt::hresult_error& error){output.status=error.code();}
                catch(...){output.status=E_FAIL;}
                lock.lock();if(id==sequence){
                    if(generation==cacheGeneration)try { StoreCache(input,output); }
                    catch(...) { cache.clear();cacheBytes=0; } // Optional cache cannot fail conversion.
                    finished=id;result=std::move(output);
                }lock.unlock();changed.notify_all();
            }
        }catch(const winrt::hresult_error& error){std::lock_guard<std::mutex> lock(mutex);result.status=error.code();stop=true;changed.notify_all();}
        catch(...){std::lock_guard<std::mutex> lock(mutex);result.status=E_FAIL;stop=true;changed.notify_all();}
    }
};
Converter::Converter(LONG* refs):state_(std::make_unique<State>(refs)) {}
Converter::~Converter() {
    if(!state_->worker.joinable())return;
    {std::lock_guard<std::mutex> lock(state_->mutex);state_->stop=true;}state_->changed.notify_all();
    state_->worker.join();if(state_->references)InterlockedDecrement(state_->references);
}
Result Converter::Query(const std::string& raw,unsigned limit,unsigned timeoutMs) {
    Result error;if(raw.empty()||raw.size()>256||limit==0){error.status=E_INVALIDARG;return error;}
    std::unique_lock<std::mutex> lock(state_->mutex);
    if(state_->stop)return state_->result;
    state_->PruneCache();
    for(auto it=state_->cache.begin();it!=state_->cache.end();++it)if(it->raw==raw) {
        // A cache hit supersedes a timed-out older job as a normal query does.
        ++state_->sequence;state_->pending=false;
        Result cached=it->result;cached.providerMs=0;cached.cacheHit=true;
        if(cached.candidates.size()>limit)cached.candidates.resize(limit);
        state_->cache.splice(state_->cache.begin(),state_->cache,it);
        return cached;
    }
    if(!state_->worker.joinable()) {
        if(state_->references)InterlockedIncrement(state_->references);
        try{state_->worker=std::thread([state=state_.get()]{state->Run();});}
        catch(...){if(state_->references)InterlockedDecrement(state_->references);error.status=E_OUTOFMEMORY;return error;}
    }
    const auto id=++state_->sequence;state_->raw=raw;state_->pending=true;
    state_->changed.notify_all();
    if(!state_->changed.wait_for(lock,std::chrono::milliseconds((std::min)(timeoutMs,1000u)),[&]{return state_->stop||state_->finished==id;})) {
        ++state_->sequence;error.status=HRESULT_FROM_WIN32(ERROR_TIMEOUT);return error;
    }
    Result output=state_->result;
    if(output.candidates.size()>limit)output.candidates.resize(limit);
    return output;
}
void Converter::ClearCache() {
    std::lock_guard<std::mutex> lock(state_->mutex);
    ++state_->cacheGeneration;state_->cache.clear();state_->cacheBytes=0;
}
}

// Independent malformed-payload and consumption contracts, without COM or UI.
#include "../WindowsCandidateData.h"
#include <cstdio>
#include <cstdlib>
#include <random>
using namespace winpinyin::desktop;
static unsigned checks=0;
static void Check(bool ok,const char* name){if(!ok){printf("FAIL %s\n",name);std::abort();}++checks;printf("PASS %s\n",name);}
static void Put(std::vector<uint8_t>& b,size_t at,uint16_t v){b.at(at)=uint8_t(v);b.at(at+1)=uint8_t(v>>8);}
static uint16_t Append(std::vector<uint8_t>& b,const std::wstring& text){
    const auto start=uint16_t(b.size());for(wchar_t c:text){b.push_back(uint8_t(c));b.push_back(uint8_t(c>>8));}
    b.push_back(0);b.push_back(0);return start;
}
static std::vector<uint8_t> Payload(const std::wstring& typed,const std::wstring& text,
    const std::wstring& original,const std::vector<std::wstring>& syllables){
    std::vector<uint8_t>b(28);Put(b,0,0xfe02);
    auto at=Append(b,typed);Put(b,8,at);at=Append(b,text);Put(b,10,at);at=Append(b,original);Put(b,12,at);
    const auto table=uint16_t(b.size());b.resize(b.size()+2+syllables.size()*2);Put(b,14,table);Put(b,table,uint16_t(syllables.size()));
    for(size_t i=0;i<syllables.size();++i){at=Append(b,syllables[i]);Put(b,table+2+2*i,at);}return b;
}
static bool Decode(const std::vector<uint8_t>& b,CandidateData& d){return CandidatePayload(b.data(),b.size()).Decode(d);}
int main(){
    CandidateData d;size_t used=0;
    auto full=Payload(L"nihao",L"你好",L"nihao",{L"ni",L"hao"});
    Check(Decode(full,d)&&d.text==L"你好"&&d.pinyin=="ni hao"&&d.syllables==2,"commit text and canonical readings come from separate fields");
    Check(CandidateBoundary("nihao",d,used)&&used==5,"full candidate consumes complete typing");
    auto prefix=Payload(L"ni'",L"你",L"ni'hao",{L"ni"});
    Check(Decode(prefix,d)&&CandidateBoundary("ni'hao",d,used)&&used==2,"partial selection preserves the separator of the remaining segment");
    Check(CandidateBoundary(" 'ni'hao",d,used)&&used==4,"leading separators map back to exact document input offsets");
    Check(!CandidateBoundary("ni'hao'",d,used)&&used==0,"payload from another query cannot consume current typing");
    auto trailing=Payload(L"nihao'",L"你好",L"nihao'",{L"ni",L"hao"});
    Check(Decode(trailing,d)&&CandidateBoundary("nihao'",d,used)&&used==6,"terminal separator alone is consumed");
    auto completion=Payload(L"nh",L"你好啊",L"nh",{L"ni",L"hao",L"a"});
    Check(Decode(completion,d)&&CandidateBoundary("nh",d,used)&&used==2&&d.pinyin=="ni hao a","native completion retains its actual consumed abbreviation and full pronunciation");
    auto correction=Payload(L"cheng",L"称",L"cheng",{L"chen"});
    Check(Decode(correction,d)&&CandidateBoundary("cheng",d,used)&&used==5&&d.pinyin=="chen","corrected pronunciation does not reinterpret the OS consumed prefix");
    auto alternate=full;Put(alternate,0,0xfe0a);Check(Decode(alternate,d),"second native magic shares the bounded string layout");
    auto bad=full;Put(bad,0,0xfe03);Check(!Decode(bad,d)&&d.text.empty(),"unknown payload type rejected with cleared output");
    bad=full;Put(bad,2,1);Check(!Decode(bad,d),"unknown high magic bits rejected");
    bad=full;Put(bad,8,29);Check(!Decode(bad,d),"odd UTF-16 offset rejected");
    bad=full;Put(bad,10,2);Check(!Decode(bad,d),"string cannot alias the payload header");
    bad=full;Put(bad,12,65534);Check(!Decode(bad,d),"out-of-range string rejected");
    bad=full;Put(bad,14,65534);Check(!Decode(bad,d),"out-of-range pronunciation table rejected");
    bad=full;const auto table=uint16_t(bad[14]|(bad[15]<<8));Put(bad,table,65535);Check(!Decode(bad,d),"pronunciation count is bounded before indexing");
    bad=full;bad.resize(bad.size()-2);Check(!Decode(bad,d),"unterminated string cannot read beyond the payload");
    bad=full;bad.pop_back();Check(!Decode(bad,d),"odd byte count rejected");
    Check(!Decode(Payload(L"ha",L"好",L"nihao",{L"hao"}),d),"consumed spelling must be a prefix of original spelling");
    Check(!Decode(Payload(L"'",L"你",L"'",{L"ni"}),d),"separator-only consumed spelling rejected");
    Check(!Decode(Payload(L"nihao",L"你好",L"nihao",{L"ni"}),d),"word and canonical syllable counts agree");
    Check(!Decode(Payload(L"nihao",L"你好",L"nihao",{L"ni",L"ha0"}),d),"non-phonetic reading bytes rejected");
    Check(!Decode(Payload(L"nihao",L"🙂",L"nihao",{L"ni"}),d),"non-phonetic symbol does not become a Chinese commit");
    Check(!Decode(Payload(L"ni",std::wstring(1,wchar_t(0xd800)),L"ni",{L"ni"}),d),"unpaired UTF-16 surrogate rejected");
    Check(!CandidatePayload(nullptr,65534).Decode(d),"null data rejected before any memory access");
    std::mt19937 random(0x6035ea3f);bool invariant=true;
    for(unsigned i=0;i<20000;++i){
        auto bytes=i%2?full:prefix;
        for(unsigned n=0;n<1+random()%5;++n)bytes[random()%bytes.size()]=uint8_t(random());
        if(i%3==0)bytes.resize(random()%(bytes.size()+1));
        if(Decode(bytes,d)&&CandidateBoundary(d.original,d,used))invariant=invariant&&used>0&&used<=d.original.size()&&!d.text.empty()&&!d.pinyin.empty();
    }
    Check(invariant,"20000 malformed/truncated payloads preserve bounded consumption");
    printf("PASS %u native candidate payload checks\n",checks);return 0;
}

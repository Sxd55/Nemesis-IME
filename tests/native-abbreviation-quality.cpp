// Isolated production-engine regression. Never loads an installed/user profile.
#include "../PinyinEngine.h"
#include "../Lexicon.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <set>
#include <fstream>

static bool Matches(const std::string& input,const std::string& pinyin){
    std::set<size_t> positions{0};size_t start=0;
    while(start<pinyin.size()){
        auto end=pinyin.find(' ',start);if(end==std::string::npos)end=pinyin.size();
        auto syllable=pinyin.substr(start,end-start);for(size_t c=1;c<syllable.size();++c)if(syllable[c]=='v'&&std::string("jqxy").find(syllable[c-1])!=std::string::npos)syllable[c]='u';
        std::set<size_t> next;
        for(auto position:positions){
            if(input.compare(position,syllable.size(),syllable)==0)next.insert(position+syllable.size());
            if(position<input.size()&&input[position]==syllable[0])next.insert(position+1);
            if(syllable.size()>1&&syllable[1]=='h'&&input.compare(position,2,syllable.substr(0,2))==0)next.insert(position+2);
        }
        positions.swap(next);start=end+1;
    }
    return positions.count(input.size())!=0;
}
int main(int argc,char** argv){
    py::Engine engine;py::Lexicon lex;assert(lex.Load("tip_lex.dat"));
    const char* inputs[]={"qhdx","nkdx","zhrmghg","zhonghrmghg","wenjjia","yonghming","banbhao","shurfaszhi","denglzhuangt","jintiantianqihenhao","nidaojialegaosuwo","xian","xi'an","nihao","ra","hello"};
    size_t validated=0;
    for(const auto* raw:inputs){
        const auto before=lex.LookupAbbreviation(raw,64),warm=lex.LookupAbbreviation(raw,64),limited=lex.LookupAbbreviation(raw,7);
        assert(before.size()==warm.size());assert(limited.size()==(std::min)(size_t(7),before.size()));
        for(size_t i=0;i<before.size();++i){assert(before[i].word==warm[i].word&&before[i].pinyin==warm[i].pinyin&&before[i].score==warm[i].score);assert(Matches(raw,before[i].pinyin));++validated;}
        for(size_t i=0;i<limited.size();++i)assert(limited[i].word==before[i].word);
        std::vector<std::string> pinyin,remaining;
        auto all=py::CollectCandidatesEx(engine,lex,raw,105,&pinyin,&remaining),page=py::CollectCandidatesEx(engine,lex,raw,7);
        assert(all.size()==pinyin.size()&&all.size()==remaining.size());
        assert(page.size()==(std::min)(size_t(7),all.size()));
        for(size_t i=0;i<page.size();++i){if(page[i]!=all[i]){printf("page search mismatch: %s at %zu\n",raw,i);return 5;}}
    }
    // Warm immutable base results must not cache away a newly chosen personal word.
    const auto original=py::CollectCandidatesEx(engine,lex,"wenjjia",105);
    const auto receipt=lex.LearnWordWithReceipt("wen jian jia",L"文间夹",true);
    assert(receipt.Valid());const auto learned=py::CollectCandidatesEx(engine,lex,"wenjjia",105);
    assert(!learned.empty()&&learned[0]==L"文间夹");
    assert(lex.UndoWordReceipt(receipt));assert(py::CollectCandidatesEx(engine,lex,"wenjjia",105)==original);
    for(int reload=0;reload<3;++reload){assert(!lex.Load("artifacts/typing-20261021/missing.dat"));assert(lex.LookupAbbreviation("qhdx",64).empty());assert(lex.Load("tip_lex.dat"));}
    size_t pages=0;
    if(argc>1){std::ifstream input(argv[1]);std::string line;while(std::getline(input,line)){
        const auto first=line.find('\t'),last=line.find('\t',first+1);if(first==std::string::npos||last==std::string::npos)return 6;
        const auto raw=line.substr(first+1,last-first-1);const auto all=py::CollectCandidatesEx(engine,lex,raw,105),page=py::CollectCandidatesEx(engine,lex,raw,7);
        if(page.size()!=(std::min)(size_t(7),all.size()))return 7;
        for(size_t i=0;i<page.size();++i)if(page[i]!=all[i]){printf("corpus page search mismatch: %s at %zu\n",raw.c_str(),i);return 8;}++pages;
    }}
    printf("PASS %zu faithful abbreviated readings; 16 cache/page identities, personal receipt and reload regression\n",validated);
    printf("PASS %zu additional corpus page identities\n",pages);
}


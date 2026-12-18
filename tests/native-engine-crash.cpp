#include "../PinyinEngine.h"
#include "../Lexicon.h"
#include <cstdio>
#include <cassert>
#include <algorithm>
int main(){
    py::Engine engine;py::Lexicon lex;
    if(!lex.Load("tip_lex.dat")){puts("lex load failed");return 2;}
    const char* inputs[]={"ra","ddadsadasdasdad","keneng","hui","shihou","nihao","ctrl","r","a"};
    for(int repeat=0;repeat<10;repeat++)for(auto input:inputs){
        auto c=py::CollectCandidatesEx(engine,lex,input,105,nullptr,nullptr,"ke neng");
        assert(c.size()<=105);
    }
    const auto initial=py::CollectCandidatesEx(engine,lex,"nihao",105);
    for(auto input:{"zhrmghg","zhonghrmghg"}){
        std::vector<std::string> pinyin,remaining;
        auto candidates=py::CollectCandidatesEx(engine,lex,input,105,&pinyin,&remaining);
        assert(candidates.size()==pinyin.size()&&pinyin.size()==remaining.size());
        auto found=std::find(candidates.begin(),candidates.end(),L"中华人民共和国");
        assert(found!=candidates.end()&&remaining[found-candidates.begin()].empty());
    }
    assert(lex.LookupAbbreviation("a'").empty());
    assert(lex.LookupAbbreviation(std::string(33,'b')).empty());
    assert(lex.LookupAbbreviation("abc",0).empty());
    for(int reload=0;reload<3;++reload){
        assert(!lex.Load("artifacts/no-such-lexicon-test-file.dat"));
        assert(lex.LookupAbbreviation("zhrmghg").empty());
        assert(lex.Load("tip_lex.dat"));
        assert(py::CollectCandidatesEx(engine,lex,"nihao",105)==initial);
    }
    puts("PASS 90 candidate cases, pure/mixed abbreviation coverage and three cache/mmap reload cycles");
}

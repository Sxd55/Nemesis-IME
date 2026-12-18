// Synthetic combinations inspect collection budget/metadata consistency.
#include "../PinyinEngine.h"
#include "../Lexicon.h"
#include <cassert>
#include <iostream>
#include <vector>
int main() {
    py::Engine engine; py::Lexicon lex; assert(lex.Load("tip_lex.dat"));
    std::vector<std::string> inputs;
    for(const auto* subject : {"wo", "ni", "ta", "women", "nimen", "tamen"})
        for(const auto* verb : {"xiang", "xihuan", "yao", "kan", "qu", "zai"})
            for(const auto* object : {"beijing", "shanghai", "gongzuo", "wenjian", "diannao", "xinwen"})
                inputs.push_back(std::string(subject)+verb+object);
    for(const auto* first : {"xian", "changan", "shangan", "shanghai", "changcheng", "jintian", "mingtian", "xiangan", "yonghu", "zhongguo"})
        for(const auto* last : {"yidian", "shijian", "yixia", "henhao", "wenti", "yijing", "keyi", "shurufa", "jishu", "wenjian"})
            inputs.push_back(std::string(first)+last);
    size_t queries=0;
    for(const auto& input:inputs) {
        std::vector<std::string> allPy,allRemain,pagePy,pageRemain;
        auto all=py::CollectCandidatesEx(engine,lex,input,105,&allPy,&allRemain);
        auto page=py::CollectCandidatesEx(engine,lex,input,7,&pagePy,&pageRemain);
        ++queries;
        if(page.size()!=(std::min)(all.size(),size_t(7))){std::cout<<"SIZE "<<input<<'\n';return 3;}
        for(size_t i=0;i<page.size();++i) if(page[i]!=all[i] || pagePy[i]!=allPy[i] || pageRemain[i]!=allRemain[i]) {
            std::cout<<"MISMATCH "<<input<<" at "<<i<<" pinyin="<<pagePy[i]<<" / "<<allPy[i]
                <<" remaining="<<pageRemain[i]<<" / "<<allRemain[i]<<'\n';return 4;
        }
    }
    std::cout<<"PASS "<<queries<<" synthetic combinations, 7-vs-105 word/pinyin/remaining identities\n";
}

#include "../PinyinEngine.h"
#include "../Lexicon.h"
#include "../typing-policy.h"
#include <windows.h>
#include <cstdio>
#include <chrono>
#include <algorithm>
static std::string utf8(const std::wstring& s){int n=WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr);std::string r(n,0);WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),r.data(),n,nullptr,nullptr);return r;}
int main(){
 py::Engine engine;py::Lexicon lex;if(!lex.Load("tip_lex.dat"))return 2;
 const char* inputs[]={"nihao","zhongguo","xian","xi'an","fangan","shanghai","woaini","jintiantianqihenhao","womingtianqubeijing","zhonghuarenmingongheguo","nh","zhongg","hello","women","ra"};
 const wchar_t* expected[]={L"你好",L"中国",L"先",L"西安",L"方案",L"上海",L"我爱你",L"今天天气很好",L"我明天去北京",L"中华人民共和国",L"你好",L"中国",L"hello",L"我们",L"ra"};
 auto start=std::chrono::steady_clock::now();
 int sample=0;
 for(auto input:inputs){std::vector<std::string> py,remain;auto c=py::CollectCandidatesEx(engine,lex,input,105,&py,&remain);printf("%s:",input);for(size_t i=0;i<std::min<size_t>(5,c.size());++i)printf(" %s[%s]",utf8(c[i]).c_str(),py[i].c_str());puts("");if(c.size()!=py.size()||c.size()!=remain.size()||c.empty()||c[0]!=expected[sample++])return 3;for(size_t i=0;i<c.size();++i)if(std::find(c.begin()+i+1,c.end(),c[i])!=c.end())return 11;}
 printf("Corpus elapsed %.2f ms\n",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
 // A learned exact alternative must remain reachable even when earlier parses fill the pool.
 lex.LearnWord("xi an",L"西安");auto learned=py::CollectCandidatesEx(engine,lex,"xian",105);
 printf("learned xian: %s\n",learned.empty()?"EMPTY":utf8(learned[0]).c_str());
 if(learned.empty()||learned[0]!=L"西安")return 4;
 py::FuzzyConfig fuzzy;fuzzy.enabled=true;fuzzy.nl=true;engine.SetFuzzyConfig(fuzzy);lex.SetFuzzyConfig(fuzzy);
 lex.LearnWord("li hao",L"李浩");lex.LearnBigram("wo shi","li hao",L"李浩");
 auto exact=py::CollectCandidatesEx(engine,lex,"nihao",105,nullptr,nullptr,"wo shi");
 if(exact.empty()||exact[0]!=L"你好"){puts("FAIL fuzzy learning displaced exact input");return 5;}
 for(auto input:{"qu","nv","nu","xi'an"}){auto parses=engine.Correct(input);if(parses.empty()||!parses[0].faithful)return 6;}
 auto empty=engine.Correct("nihao",0);if(!empty.empty())return 7;
 lex.LearnWord("shi",L"诗");auto single=py::CollectCandidatesEx(engine,lex,"shi",105);if(single.empty()||single[0]!=L"诗")return 8;
 if(py::IsHanLearningText(L"hello")||py::IsHanLearningText(L"你好!")||!py::IsHanLearningText(L"你好")||py::IsHanLearningText(L""))return 9;
 const auto remaining=py::RemainingInput("xi an");auto continuation=engine.Correct(remaining);if(remaining!="xi'an"||continuation.empty()||continuation[0].pinyin!="xi an")return 10;
 puts("PASS 15 default first-choice cases; exact alternatives, fuzzy-context isolation, single-word learning, learning filters and continuation boundaries");
 return 0;
}

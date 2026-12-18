// Frozen synthetic corpus only. No installed TIP, user dictionary or network.
#include "../PinyinEngine.h"
#include "../Lexicon.h"
#include <windows.h>
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <numeric>
#include <iomanip>
static std::wstring Wide(const std::string& value){int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),(int)value.size(),nullptr,0);std::wstring out(n,0);if(n)MultiByteToWideChar(CP_UTF8,0,value.data(),(int)value.size(),&out[0],n);return out;}
static std::string Utf8(const std::wstring& value){int n=WideCharToMultiByte(CP_UTF8,0,value.data(),(int)value.size(),nullptr,0,nullptr,nullptr);std::string out(n,0);if(n)WideCharToMultiByte(CP_UTF8,0,value.data(),(int)value.size(),&out[0],n,nullptr,nullptr);return out;}
static std::string Quote(const std::string& value){std::string out="\"";for(unsigned char c:value){if(c=='"'||c=='\\')out+='\\';if(c=='\n')out+="\\n";else if(c=='\r')out+="\\r";else if(c=='\t')out+="\\t";else if(c>=32)out+=(char)c;}return out+'"';}
static size_t Distance(const std::wstring& a,const std::wstring& b){std::vector<size_t> last(b.size()+1),next(b.size()+1);std::iota(last.begin(),last.end(),0);for(size_t i=0;i<a.size();++i){next[0]=i+1;for(size_t j=0;j<b.size();++j)next[j+1]=(std::min)({next[j]+1,last[j+1]+1,last[j]+(a[i]!=b[j])});last.swap(next);}return last.back();}
int main(int argc,char** argv){if(argc<4){std::cerr<<"usage: benchmark corpus.tsv lexicon.dat report.json\n";return 2;}
 LARGE_INTEGER frequency;QueryPerformanceFrequency(&frequency);auto now=[](){LARGE_INTEGER v;QueryPerformanceCounter(&v);return v.QuadPart;};
 const auto cold=now();py::Engine engine;py::Lexicon lex;if(!lex.Load(argv[2])){std::cerr<<lex.FailReason()<<'\n';return 3;}const double coldMs=(now()-cold)*1000.0/frequency.QuadPart;
 std::ifstream input(argv[1],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);if(!input||!out)return 4;
 out<<"{\"schema\":1,\"cold_ms\":"<<coldMs<<",\"word_count\":"<<lex.WordCount()<<",\"cases\":[";
 std::string line;size_t cases=0,top1=0,top5=0,top7=0,errors=0,characters=0,found=0,extra=0;std::vector<double> times,allQueries;
 while(std::getline(input,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.empty()||line[0]=='#')continue;const auto t1=line.find('\t'),t2=line.find('\t',t1+1);if(t1==std::string::npos||t2==std::string::npos)return 5;
  const auto category=line.substr(0,t1),raw=line.substr(t1+1,t2-t1-1),expected=line.substr(t2+1);std::vector<std::string> pinyin,remaining;std::vector<std::wstring> candidates;
  double best=1e30;for(int repeat=0;repeat<3;++repeat){auto start=now();candidates=py::CollectCandidatesEx(engine,lex,raw,105,&pinyin,&remaining);double ms=(now()-start)*1000.0/frequency.QuadPart;best=(std::min)(best,ms);allQueries.push_back(ms);}
  if(candidates.size()!=pinyin.size()||candidates.size()!=remaining.size())return 6;
  int rank=0;for(size_t i=0;i<candidates.size();++i)if(candidates[i]==Wide(expected)&&remaining[i].empty()){rank=(int)i+1;break;}
  ++cases;top1+=rank==1;top5+=rank>0&&rank<=5;top7+=rank>0&&rank<=7;found+=rank>0;
  const auto first=candidates.empty()?L"":candidates[0];const auto target=Wide(expected);errors+=Distance(first,target);characters+=target.size();if(rank>1)extra+=(rank-1)/7+1;times.push_back(best);
  if(cases>1)out<<',';out<<"{\"category\":"<<Quote(category)<<",\"input\":"<<Quote(raw)<<",\"expected\":"<<Quote(expected)<<",\"first\":"<<Quote(Utf8(first))<<",\"rank\":"<<rank<<",\"ms\":"<<std::fixed<<std::setprecision(5)<<best<<'}';
 }
 std::sort(times.begin(),times.end());std::sort(allQueries.begin(),allQueries.end());if(!cases)return 7;
 out<<"],\"latency_protocol\":\"105 candidates, three repeats; ms/p50_ms/p95_ms are minimum-of-three per case; all_queries includes all repeats, not TSF end-to-end\",\"summary\":{\"cases\":"<<cases<<",\"top1\":"<<top1<<",\"top5\":"<<top5<<",\"top7\":"<<top7<<",\"found105\":"<<found<<",\"utf16_edits\":"<<errors<<",\"utf16_characters\":"<<characters<<",\"extra_selection_keys_found_only\":"<<extra<<",\"p50_ms\":"<<times[(cases-1)/2]<<",\"p95_ms\":"<<times[(size_t)((cases-1)*.95)]<<",\"max_ms\":"<<times.back()<<",\"all_queries_count\":"<<allQueries.size()<<",\"all_queries_p95_ms\":"<<allQueries[(size_t)((allQueries.size()-1)*.95)]<<",\"all_queries_max_ms\":"<<allQueries.back()<<"}}";
 std::cout<<"cases="<<cases<<" top1="<<top1<<" top5="<<top5<<" top7="<<top7<<" found105="<<found<<" p95="<<times[(size_t)((cases-1)*.95)]<<"ms cold="<<coldMs<<"ms\n";
}

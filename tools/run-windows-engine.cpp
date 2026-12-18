#include "../WindowsPinyin.h"
#include <cstdio>
#include <fstream>
#include <chrono>
#include <string>
static std::string Utf8(const std::wstring& text){const int n=WideCharToMultiByte(CP_UTF8,0,text.data(),(int)text.size(),nullptr,0,nullptr,nullptr);std::string s(n,0);if(n)WideCharToMultiByte(CP_UTF8,0,text.data(),(int)text.size(),s.data(),n,nullptr,nullptr);return s;}
static std::string Json(const std::string& text){std::string out="\"";for(unsigned char c:text){if(c=='"'||c=='\\'){out+='\\';out+=c;}else if(c=='\n')out+="\\n";else if(c=='\r')out+="\\r";else if(c=='\t')out+="\\t";else if(c<32){char b[8];sprintf_s(b,"\\u%04x",c);out+=b;}else out+=c;}return out+'"';}
int wmain(int argc,wchar_t**argv){
    if(argc!=2)return 2;std::ifstream input(argv[1]);if(!input)return 3;
    winpinyin::Converter converter;
    for(std::string raw;std::getline(input,raw);){
        const auto start=std::chrono::steady_clock::now();auto result=converter.Query(raw);
        const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        printf("{\"input\":%s,\"status\":\"0x%08x\",\"duration_ms\":%.6f,\"provider_ms\":%.6f,\"cache_hit\":%s,\"desktop_used\":%s,\"system_count\":%u,\"unaligned\":%u,\"candidates\":[",Json(raw).c_str(),(unsigned)result.status,ms,result.providerMs,result.cacheHit?"true":"false",result.desktopUsed?"true":"false",result.systemCount,result.unalignedCount);
        bool comma=false;for(const auto& row:result.candidates){if(comma)printf(",");comma=true;printf("{\"text\":%s,\"pinyin\":%s,\"remaining\":%s,\"consumed\":%zu,\"system_index\":%u,\"source\":%d}",Json(Utf8(row.text)).c_str(),Json(row.pinyin).c_str(),Json(row.remaining).c_str(),row.consumed,row.systemIndex,(int)row.source);}puts("]}");fflush(stdout);
    }
    wchar_t path[MAX_PATH]{};const auto module=GetModuleHandleW(L"ChsPinyinDS.dll");if(module)GetModuleFileNameW(module,path,MAX_PATH);
    fprintf(stderr,"Windows conversion module: %s\n",Utf8(path).c_str());return 0;
}

// Read-only synthetic queries against Microsoft's documented conversion API.
#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Text.h>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

static std::string Json(const std::string& value) {
    std::string out="\"";
    for(unsigned char c:value) {
        if(c=='"'||c=='\\'){out+='\\';out+=(char)c;}
        else if(c=='\n')out+="\\n";else if(c=='\r')out+="\\r";else if(c=='\t')out+="\\t";
        else if(c<32){char b[8];sprintf_s(b,"\\u%04x",c);out+=b;}else out+=(char)c;
    }
    return out+'"';
}
int wmain(int argc,wchar_t**argv) {
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        winrt::Windows::Data::Text::TextConversionGenerator generator(L"zh-Hans");
        printf("{\"type\":\"identity\",\"provider\":\"Windows.Data.Text.TextConversionGenerator\",\"resolved_language\":%s,\"language_not_installed\":%s}\n",
               Json(winrt::to_string(generator.ResolvedLanguage())).c_str(),generator.LanguageAvailableButNotInstalled()?"true":"false");
        std::vector<std::string> inputs={"nihao","ni hao","nh","woshizhongguoren","wszg","woshizgr","jintiantianqihenhao","jttqhh","shurufazhendehenhaoyong","srffy","xi'an","xian","beijingdaxue","bjdx","zhonghuarenmingongheguo","zhrmghg","womenxiawuliangdiankaihui","wmxwldkh","mingtianjian","mtj"};
        if(argc>1){inputs.clear();std::ifstream input(argv[1]);for(std::string line;std::getline(input,line);)if(!line.empty())inputs.push_back(line);}
        for(const auto& input:inputs) {
            const auto start=std::chrono::steady_clock::now();
            try {
                auto rows=generator.GetCandidatesAsync(winrt::to_hstring(input),105).get();
                const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
                printf("{\"type\":\"query\",\"input\":%s,\"duration_ms\":%.6f,\"count\":%u,\"candidates\":[",Json(input).c_str(),ms,rows.Size());
                bool comma=false;for(const auto& row:rows){if(comma)printf(",");printf("%s",Json(winrt::to_string(row)).c_str());comma=true;}
                puts("]}");fflush(stdout);
            } catch(const winrt::hresult_error& error) {
                printf("{\"type\":\"error\",\"input\":%s,\"hresult\":\"0x%08x\",\"message\":%s}\n",Json(input).c_str(),(unsigned)error.code().value,Json(winrt::to_string(error.message())).c_str());fflush(stdout);
            }
        }
        return 0;
    } catch(const winrt::hresult_error& error) {
        printf("{\"type\":\"activation_error\",\"hresult\":\"0x%08x\",\"message\":%s}\n",(unsigned)error.code().value,Json(winrt::to_string(error.message())).c_str());return 1;
    }
}

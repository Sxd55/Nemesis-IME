#pragma once
// Read-only FE02/FE0A candidate payload. ChsEM's
// ResultHandlerPinyin::CreateExcerptListFromMtfSuggestionList uses the strings
// at WORD offsets 8 (consumed typing) and 10 (commit text), separately from the
// annotated display BSTR. These are data offsets, never executable addresses.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <utility>

namespace winpinyin::desktop {
struct CandidateData {
    std::string typed, original, pinyin;
    std::wstring text;
    size_t syllables=0;
};
class CandidatePayload {
    const uint8_t* bytes_;size_t size_;
    bool Word(size_t at,uint16_t& value) const {
        if(at>size_||size_-at<2)return false;
        value=uint16_t(bytes_[at])|(uint16_t(bytes_[at+1])<<8);return true;
    }
    bool String(size_t at,std::wstring& result,size_t maximum) const {
        if(at<28||(at&1)||at>=size_)return false;
        result.clear();
        for(size_t i=0;i<=maximum;++i,at+=2) {
            uint16_t unit;if(!Word(at,unit))return false;
            if(!unit)return true;
            result.push_back(wchar_t(unit));
        }
        return false;
    }
    bool Ascii(size_t at,std::string& result,size_t maximum,bool typing) const {
        std::wstring text;if(!String(at,text,maximum)||text.empty())return false;
        result.clear();bool letter=false;
        for(wchar_t c:text) {
            if((c<L'a'||c>L'z')&&(!typing||c!=L'\''))return false;
            letter=letter||(c>=L'a'&&c<=L'z');
            result+=char(c);
        }
        return letter;
    }
public:
    CandidatePayload(const uint8_t* bytes,size_t size):bytes_(bytes),size_(size) {}
    bool Decode(CandidateData& out) const {
        out={};if(!bytes_||size_<28||size_>65535||(size_&1))return false;
        uint16_t magic,high,typed,text,original,table;
        if(!Word(0,magic)||!Word(2,high)||high||(magic!=0xfe02&&magic!=0xfe0a)||
           !Word(8,typed)||!Word(10,text)||!Word(12,original)||!Word(14,table))return false;
        CandidateData decoded;
        if(!Ascii(typed,decoded.typed,256,true)||!Ascii(original,decoded.original,256,true)||
           !String(text,decoded.text,256)||decoded.text.empty()||
           decoded.original.compare(0,decoded.typed.size(),decoded.typed)!=0||
           table<28||(table&1))return false;
        uint16_t count;if(!Word(table,count)||!count||count>256||
           table>size_||size_-table<2+size_t(count)*2)return false;
        for(size_t i=0;i<count;++i) {
            uint16_t offset;std::string syllable;
            if(!Word(table+2+2*i,offset)||!Ascii(offset,syllable,6,false))return false;
            if(i)decoded.pinyin+=' ';decoded.pinyin+=syllable;
        }
        // The phonetic candidate path accepts Chinese only, as the public
        // adapter did. Emoji and non-phonetic results keep their existing path.
        size_t characters=0;
        for(size_t i=0;i<decoded.text.size();++i) {
            uint32_t cp=uint16_t(decoded.text[i]);
            if(cp>=0xd800&&cp<=0xdbff) {
                if(++i==decoded.text.size())return false;
                const uint32_t low=uint16_t(decoded.text[i]);
                if(low<0xdc00||low>0xdfff)return false;
                cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);
            }
            if(!((cp>=0x3400&&cp<=0x4dbf)||(cp>=0x4e00&&cp<=0x9fff)||
                 (cp>=0xf900&&cp<=0xfaff)||(cp>=0x20000&&cp<=0x2fa1f)||
                 (cp>=0x30000&&cp<=0x323af)))return false;
            ++characters;
        }
        if(characters!=count)return false;
        decoded.syllables=count;out=std::move(decoded);return true;
    }
};
inline bool CandidateBoundary(const std::string& raw,const CandidateData& data,size_t& used) {
    used=0;const auto first=raw.find_first_not_of("' ");
    if(first==std::string::npos||data.typed.empty()||data.original!=raw.substr(first)||
       data.original.compare(0,data.typed.size(),data.typed))return false;
    size_t end=first+data.typed.size();
    if(end<raw.size())while(end>first&&(raw[end-1]=='\''||raw[end-1]==' '))--end;
    if(end<=first||end>raw.size())return false;
    used=end;return true;
}
}

#pragma once
// Transactional preferences survive the engine replacement. This header has no
// lexicon, decoder, word frequencies, sentence model, fuzzy rules or golden keys.
#include "LocalMemoryStore.h"
#include "WindowsPinyin.h"

namespace py {
inline std::string MemoryUtf8(const std::wstring& text) {
    const int n=WideCharToMultiByte(CP_UTF8,0,text.data(),(int)text.size(),nullptr,0,nullptr,nullptr);
    std::string out(n,0);if(n)WideCharToMultiByte(CP_UTF8,0,text.data(),(int)text.size(),out.data(),n,nullptr,nullptr);return out;
}
inline std::string MemoryReading(const std::string& raw) {
    std::string out;bool separator=false;
    for(char c:raw){if(c==' '||c=='\''){separator=!out.empty();continue;}
        if(separator){out+=' ';separator=false;}out+=(char)(c>='A'&&c<='Z'?c+32:c);}
    return out;
}
// Kept solely for existing receipt/forget transactions, never consulted by the
// Windows converter. An old preferred parsing cannot change a Windows result.
class ReadingMemory {
    memory::Store store_{2};
public:
    bool Load(const std::string& path){return store_.Load(path);}
    bool Save(const std::string& path){return store_.Save(path);}
    bool Export(const std::string& path)const{return store_.Export(path);}
    int PendingLearn()const{return store_.Pending();}
    size_t EntryCount()const{return store_.Rows().size();}
    memory::Store MemorySnapshot()const{return store_.CopyForIO();}
    bool AdoptMemorySnapshot(const memory::Store& snapshot){return store_.AdoptSavedSnapshot(snapshot);}
    memory::Receipt LearnWithReceipt(std::string raw,const std::string& reading,bool explicitSelection){
        raw.erase(std::remove_if(raw.begin(),raw.end(),[](char c){return c==' '||c=='\'';}),raw.end());
        return store_.RecordWithReceipt({raw,MemoryReading(reading)},explicitSelection);
    }
    bool CanUndoReceipt(const memory::Receipt& receipt)const{return store_.CanUndoReceipt(receipt);}
    bool UndoReceipt(const memory::Receipt& receipt){return store_.UndoReceipt(receipt);}
};

class PersonalMemory {
    memory::Store words_{2},bigrams_{3};
    struct IndexedPhrase {
        std::string reading, condensed;
        std::wstring text;
        double strongLast = 0;
    };
    mutable bool indexDirty_ = true;
    mutable std::vector<IndexedPhrase> wordBuckets_[26];
    void EnsureWordIndex() const {
        if (!indexDirty_) return;
        for (auto& bucket : wordBuckets_) bucket.clear();
        for (const auto& item : words_.Rows()) {
            if (item.second.strong <= 0) continue;
            const auto fields = memory::Split(item.first);
            if (fields.size() != 2 || fields[0].empty()) continue;
            const char first = fields[0][0];
            if (first < 'a' || first > 'z') continue;
            std::string condensed;
            condensed.reserve(fields[0].size());
            for (char c : fields[0]) if (c != ' ') condensed.push_back(c);
            auto text = memory::Wide(fields[1]);
            if (text.empty()) continue;
            wordBuckets_[first - 'a'].push_back({fields[0], std::move(condensed), std::move(text), item.second.strongLast});
        }
        for (auto& bucket : wordBuckets_) {
            std::stable_sort(bucket.begin(), bucket.end(), [](const IndexedPhrase& a, const IndexedPhrase& b) {
                return a.strongLast > b.strongLast;
            });
        }
        indexDirty_ = false;
    }
    static bool MatchesSubsequence(const std::string& raw, size_t start, const std::string& condensed) {
        size_t ci = 0;
        for (size_t ri = start; ri < raw.size(); ++ri) {
            char rc = raw[ri];
            if (rc == '\'' || rc == ' ') continue;
            if (rc >= 'A' && rc <= 'Z') rc = (char)(rc + ('a' - 'A'));
            while (ci < condensed.size()) {
                char cc = condensed[ci++];
                if (cc == rc || (cc == 'v' && rc == 'u') || (cc == 'u' && rc == 'v')) goto matched;
            }
            return false;
        matched:;
        }
        return true;
    }
public:
    bool LoadUserWords(const std::string& path){indexDirty_=true;return words_.Load(path);}
    bool SaveUserWords(const std::string& path){return words_.Save(path);}
    bool LoadUserBigrams(const std::string& path){return bigrams_.Load(path);}
    bool SaveUserBigrams(const std::string& path){return bigrams_.Save(path);}
    memory::Store UserWordsMemorySnapshot()const{return words_.CopyForIO();}
    memory::Store UserBigramsMemorySnapshot()const{return bigrams_.CopyForIO();}
    bool AdoptUserWordsMemorySnapshot(const memory::Store& saved){indexDirty_=true;return words_.AdoptSavedSnapshot(saved);}
    bool AdoptUserBigramsMemorySnapshot(const memory::Store& saved){return bigrams_.AdoptSavedSnapshot(saved);}
    int PendingUserWords()const{return words_.Pending();}
    int PendingUserBigrams()const{return bigrams_.Pending();}
    size_t UserWordCount()const{return words_.Rows().size();}
    size_t UserBigramCount()const{return bigrams_.Rows().size();}
    memory::Receipt LearnWordWithReceipt(const std::string& reading,const std::wstring& text,bool explicitSelection){
        indexDirty_=true;
        return words_.RecordWithReceipt({MemoryReading(reading),MemoryUtf8(text)},explicitSelection);
    }
    void LearnWord(const std::string& reading,const std::wstring& text,bool explicitSelection){LearnWordWithReceipt(reading,text,explicitSelection);}
    memory::Receipt LearnInitialCharWithReceipt(char initial,const std::wstring& text,bool explicitSelection){
        return LearnWordWithReceipt(std::string(1,initial),text,explicitSelection);
    }
    memory::Receipt LearnBigramWithReceipt(const std::string& left,const std::string& right,const std::wstring& text,bool explicitSelection){
        return bigrams_.RecordWithReceipt({MemoryReading(left),MemoryReading(right),MemoryUtf8(text)},explicitSelection);
    }
    bool CanUndoWordReceipt(const memory::Receipt& receipt)const{return words_.CanUndoReceipt(receipt);}
    bool CanUndoBigramReceipt(const memory::Receipt& receipt)const{return bigrams_.CanUndoReceipt(receipt);}
    bool UndoWordReceipt(const memory::Receipt& receipt){indexDirty_=true;return words_.UndoReceipt(receipt);}
    bool UndoBigramReceipt(const memory::Receipt& receipt){return bigrams_.UndoReceipt(receipt);}
    std::vector<std::wstring> LookupUserWords(const std::string& reading)const{
        std::vector<std::pair<memory::Row,std::wstring>> rows;
        for(const auto& item:words_.Rows()) {
            const auto fields=memory::Split(item.first);
            if(fields.size()==2&&fields[0]==MemoryReading(reading)&&item.second.Count()>0)
                rows.push_back({item.second,memory::Wide(fields[1])});
        }
        std::stable_sort(rows.begin(),rows.end(),[](const auto&a,const auto&b){
            if((a.first.strong>0)!=(b.first.strong>0))return a.first.strong>0;
            if(a.first.strongLast!=b.first.strongLast)return a.first.strongLast>b.first.strongLast;
            return a.first.Count()>b.first.Count();});
        std::vector<std::wstring> out;for(const auto& row:rows)out.push_back(row.second);return out;
    }
    // Only an explicit personal choice may move an already-returned Windows
    // candidate. Default accepts, old parse scores and weak bigrams never rerank it.
    // Strong left-context bigrams disambiguate matching follow-up words first.
    // Relative order of every other Windows candidate remains unchanged.
    void ApplyExplicitChoice(std::vector<winpinyin::Candidate>& candidates,const std::string& leftContext="")const{
        const std::string left=MemoryReading(leftContext);
        if(!left.empty()) {
            size_t bestBigram=0;double bigramLatest=0;long long bigramCount=0;
            for(size_t i=0;i<candidates.size();++i) {
                const auto& candidate=candidates[i];
                if(!candidate.remaining.empty()||candidate.pinyin.empty())continue;
                const memory::Row* row=bigrams_.Find({left,MemoryReading(candidate.pinyin),MemoryUtf8(candidate.text)});
                if(row&&row->strong>0&&(row->strongLast>bigramLatest||(row->strongLast==bigramLatest&&row->strong>bigramCount))) {
                    bestBigram=i;bigramLatest=row->strongLast;bigramCount=row->strong;
                }
            }
            if(bigramCount>0) {
                if(bestBigram>0)std::rotate(candidates.begin(),candidates.begin()+bestBigram,candidates.begin()+bestBigram+1);
                return;
            }
        }
        size_t best=0;double latest=0;long long count=0;
        for(size_t i=0;i<candidates.size();++i) {
            const auto& candidate=candidates[i];const auto text=MemoryUtf8(candidate.text);
            if(!candidate.remaining.empty())continue; // A learned short prefix cannot defeat a whole sentence.
            const memory::Row* row=words_.Find({MemoryReading(candidate.pinyin),text});
            if(row&&row->strong>0&&(row->strongLast>latest||(row->strongLast==latest&&row->strong>count))) {
                best=i;latest=row->strongLast;count=row->strong;
            }
        }
        if(best&&count)std::rotate(candidates.begin(),candidates.begin()+best,candidates.begin()+best+1);
    }
    void AddExplicitPhrases(const std::string& raw,std::vector<winpinyin::Candidate>& candidates,size_t limit,const std::string& leftContext="")const{
        EnsureWordIndex();
        const size_t start=raw.find_first_not_of("' ");
        if(start!=std::string::npos&&raw[start]>='a'&&raw[start]<='z') {
            size_t rawLetters=0;
            for(size_t i=start;i<raw.size();++i)if(raw[i]!='\''&&raw[i]!=' ')++rawLetters;
            const auto& bucket=wordBuckets_[raw[start]-'a'];
            size_t added=0;
            for(const auto& phrase:bucket) {
                if(rawLetters>phrase.condensed.size())continue;
                if(!MatchesSubsequence(raw,start,phrase.condensed))continue;
                if(std::any_of(candidates.begin(),candidates.end(),[&](const auto& row){return row.text==phrase.text;}))continue;
                winpinyin::Candidate row;row.source=winpinyin::Candidate::Source::Personal;row.text=phrase.text;row.systemIndex=UINT_MAX;
                if(winpinyin::Align(raw,phrase.text,row)&&row.remaining.empty()&&MemoryReading(row.pinyin)==phrase.reading) {
                    candidates.push_back(std::move(row));
                    if(++added>=20)break;
                }
            }
        }
        ApplyExplicitChoice(candidates,leftContext);
        if(candidates.size()>limit)candidates.resize(limit);
    }
};
}

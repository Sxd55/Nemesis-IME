#pragma once
#include <cstdint>
#include <algorithm>
namespace py { namespace language {
struct ModelPair {uint32_t key; int score;};
struct CharPosEntry {uint16_t ch; uint8_t flags;};
enum CharPosFlag : uint8_t {
    kPosEos  = 1u << 0,
    kPosPrep = 1u << 1,
    kPosAdv  = 1u << 2,
    kPosVerb = 1u << 3,
    kPosNoun = 1u << 4,
    kPosAdj  = 1u << 5,
    kPosPron = 1u << 6,
    kPosDe   = 1u << 7,
};
#include "SentenceModelData.inc"
inline uint8_t CharFlags(wchar_t ch) {
    const uint16_t k = static_cast<uint16_t>(ch);
    const auto* begin = kCharPosFlags;
    const auto* end = begin + sizeof(kCharPosFlags) / sizeof(kCharPosFlags[0]);
    const auto* match = std::lower_bound(begin, end, k, [](const CharPosEntry& a, uint16_t b) { return a.ch < b; });
    return match != end && match->ch == k ? match->flags : 0u;
}
inline int Transition(wchar_t left,wchar_t right) {
    const uint32_t key=(uint32_t(left)<<16)|uint32_t(right);
    const auto* begin=kModelPairs;const auto* end=begin+sizeof(kModelPairs)/sizeof(kModelPairs[0]);
    const auto* match=std::lower_bound(begin,end,key,[](const ModelPair& a,uint32_t b){return a.key<b;});
    return match!=end&&match->key==key?match->score:-18000;
}
inline long long Inside(const wchar_t* word,int length) {
    long long score=0;for(int i=1;i<length;++i)score+=Transition(word[i-1],word[i]);return score;
}
} }

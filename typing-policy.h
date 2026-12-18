#pragma once
#include <string>
#include <cstdint>
namespace py {
inline std::string RemainingInput(const std::string& syllables) {
    std::string result = syllables;
    for (char& c : result) if (c == ' ') c = '\'';
    return result;
}
// Automatic Chinese learning must not store English, punctuation or emoji as pinyin words.
inline bool IsHanLearningText(const std::wstring& text) {
    if (text.empty()) return false;
    for (size_t i = 0; i < text.size(); ++i) {
        uint32_t ch = static_cast<uint32_t>(text[i]);
        if (ch >= 0xd800 && ch <= 0xdbff && i + 1 < text.size()) {
            uint32_t low = static_cast<uint32_t>(text[++i]);
            if (low < 0xdc00 || low > 0xdfff) return false;
            ch = 0x10000 + ((ch - 0xd800) << 10) + low - 0xdc00;
        }
        if (!((ch >= 0x3400 && ch <= 0x9fff) || (ch >= 0xf900 && ch <= 0xfaff) ||
              (ch >= 0x20000 && ch <= 0x323af))) return false;
    }
    return true;
}
}

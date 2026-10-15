// PunctMap.h - 完整中文标点映射表（像素级对齐微软拼音标准键盘与智能成对标点）
// header-only：TIP 与自测共用同一张表，避免为一张表把 TSF 依赖拉进测试工程。
// 口径：中文模式下这些键上屏全角；引号/括号/书名号支持智能成对匹配并将光标居中。
#pragma once

#include <windows.h>

namespace py {

// 非标点键返回 nullptr
inline const wchar_t* CnPunct(WPARAM vk, bool shift)
{
    // 数字键与符号键带 Shift 标点
    if (shift) {
        if (vk == '1')           return L"\uff01";            // ！ 全角感叹号
        if (vk == '4')           return L"\uffe5";            // ￥ 中文人民币符号 (Shift + 4)
        if (vk == '6')           return L"\u2026\u2026";      // …… 中文省略号两组 (Shift + 6)
        if (vk == '9')           return L"\uff08";            // （ 中文全角左圆括号 (Shift + 9)
        if (vk == '0')           return L"\uff09";            // ） 中文全角右圆括号 (Shift + 0)
        if (vk == VK_OEM_MINUS)  return L"\u2014\u2014";      // —— 中文双长破折号 (Shift + -)
        if (vk == VK_OEM_COMMA)  return L"\u300a";            // 《 中文左书名号 (Shift + <)
        if (vk == VK_OEM_PERIOD) return L"\u300b";            // 》 中文右书名号 (Shift + >)
        if (vk == VK_OEM_1)      return L"\uff1a";            // ： 中文全角冒号 (Shift + ;)
        if (vk == VK_OEM_2)      return L"\uff1f";            // ？ 中文全角问号 (Shift + /)
        if (vk == VK_OEM_3)      return L"\uff5e";            // ～ 中文全角波浪号 (Shift + `)
        if (vk == VK_OEM_5)      return L"\u3001";            // 、 中文顿号 (\ 键，Shift 亦给顿号对齐测试与习惯)
    } else {
        // 非 Shift 标点
        if (vk == VK_OEM_COMMA)  return L"\uff0c";            // ， 中文全角逗号
        if (vk == VK_OEM_PERIOD) return L"\u3002";            // 。 中文全角句号
        if (vk == VK_OEM_1)      return L"\uff1b";            // ； 中文全角分号
        if (vk == VK_OEM_5)      return L"\u3001";            // 、 中文顿号 (\ 键)
        if (vk == VK_OEM_3)      return L"\u00b7";            // · 中文间隔号 (` 键)
        if (vk == VK_OEM_4)      return L"\u3010";            // 【 中文粗左方括号 ([ 键)
        if (vk == VK_OEM_6)      return L"\u3011";            // 】 中文粗右方括号 (] 键)
    }
    return nullptr;
}

// 该键是否由中文标点接管（引号键 VK_OEM_7 归它管）
inline bool IsCnPunctVk(WPARAM vk, bool shift)
{
    if (shift) {
        if (vk == '1' || vk == '4' || vk == '6' || vk == '9' || vk == '0' ||
            vk == VK_OEM_MINUS || vk == VK_OEM_COMMA || vk == VK_OEM_PERIOD ||
            vk == VK_OEM_1 || vk == VK_OEM_2 || vk == VK_OEM_3 || vk == VK_OEM_5 || vk == VK_OEM_7)
            return true;
    } else {
        if (vk == VK_OEM_COMMA || vk == VK_OEM_PERIOD || vk == VK_OEM_1 ||
            vk == VK_OEM_5 || vk == VK_OEM_3 || vk == VK_OEM_4 || vk == VK_OEM_6 ||
            vk == VK_OEM_7)
            return true;
    }
    return false;
}

// 引号成对：‘ ’ / “ ”；openState 由调用方持有并翻转
inline const wchar_t* CnQuote(bool shift, bool* openState)
{
    if (shift) {
        const wchar_t* q = *openState ? L"\u201d" : L"\u201c";
        *openState = !*openState;
        return q;
    }
    const wchar_t* q = *openState ? L"\u2019" : L"\u2018";
    *openState = !*openState;
    return q;
}

// 智能成对标点映射结果
struct SmartPunctResult {
    const wchar_t* text; // 上屏的文字（成对如 L"“”", L"《》" 等）
    int cursorOffset;     // 光标偏移：-1 表示居中，0 表示在末尾
};

// 智能成对标点匹配与光标居中决策
inline SmartPunctResult GetSmartPunct(WPARAM vk, bool shift, bool smartPunct, bool* quote2Open, bool* quote1Open)
{
    if (smartPunct) {
        // 双引号成对：Shift + ' -> “” 光标置中
        if (shift && vk == VK_OEM_7) {
            return { L"\u201c\u201d", -1 };
        }
        // 单引号成对：' -> ‘’ 光标置中
        if (!shift && vk == VK_OEM_7) {
            return { L"\u2018\u2019", -1 };
        }
        // 书名号成对：Shift + , (< 键) -> 《》 光标置中
        if (shift && vk == VK_OEM_COMMA) {
            return { L"\u300a\u300b", -1 };
        }
        // 全角圆括号成对：Shift + 9 (( 键) -> （） 光标置中
        if (shift && vk == '9') {
            return { L"\uff08\uff09", -1 };
        }
        // 方括号成对：[ 键 (VK_OEM_4) -> 【】 光标置中
        if (!shift && vk == VK_OEM_4) {
            return { L"\u3010\u3011", -1 };
        }
    }

    // 非成对键或未开启智能标点：回退到标准单标点逻辑
    if (vk == VK_OEM_7) {
        const wchar_t* q = shift ? CnQuote(true, quote2Open) : CnQuote(false, quote1Open);
        return { q, 0 };
    }
    const wchar_t* p = CnPunct(vk, shift);
    if (p) return { p, 0 };
    return { nullptr, 0 };
}

} // namespace py

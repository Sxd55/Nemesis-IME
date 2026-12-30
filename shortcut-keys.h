#pragma once
#include <windows.h>
// Track explicit TSF modifier events as well as the thread queue. Some browser
// TSF paths report the queue state late and may omit the test callback entirely.
// Reconcile held modifier bits against live OS key state so swallowed KEYUP
// events (e.g. Win+Shift+S / WeChat Alt+A / Alt+Tab) never lock out Chinese input.
struct ShortcutKeys {
    mutable unsigned held = 0;
    mutable unsigned osBacked = 0;
    mutable ULONGLONG downTick[3] = {0, 0, 0};

    static unsigned Bit(WPARAM vk) {
        switch (vk) {
        case VK_CONTROL: return 1;
        case VK_LCONTROL: return 2;
        case VK_RCONTROL: return 4;
        case VK_MENU: return 8;
        case VK_LMENU: return 16;
        case VK_RMENU: return 32;
        case VK_LWIN: return 64;
        case VK_RWIN: return 128;
        default: return 0;
        }
    }
    static int GroupOf(unsigned bit) {
        if (bit & 7u) return 0;
        if (bit & 56u) return 1;
        if (bit & 192u) return 2;
        return -1;
    }
    static unsigned GroupMask(int g) {
        return g == 0 ? 7u : (g == 1 ? 56u : 192u);
    }
    static bool OsKeyDown(int vk) {
        return ((GetAsyncKeyState(vk) & 0x8000) != 0) || ((GetKeyState(vk) & 0x8000) != 0);
    }
    static bool OsGroupDown(int g) {
        if (g == 0) return OsKeyDown(VK_CONTROL) || OsKeyDown(VK_LCONTROL) || OsKeyDown(VK_RCONTROL);
        if (g == 1) return OsKeyDown(VK_MENU) || OsKeyDown(VK_LMENU) || OsKeyDown(VK_RMENU);
        if (g == 2) return OsKeyDown(VK_LWIN) || OsKeyDown(VK_RWIN);
        return false;
    }
    void Note(WPARAM vk, bool down, ULONGLONG nowTick = GetTickCount64(), int osDownOverride = -1) {
        const unsigned bit = Bit(vk);
        if (!bit) return;
        const int g = GroupOf(bit);
        if (down) {
            held |= bit;
            downTick[g] = nowTick;
            const bool osDown = (osDownOverride >= 0) ? (osDownOverride != 0) : OsGroupDown(g);
            if (osDown) osBacked |= (1u << g);
        } else {
            held &= ~bit;
            if (bit == 1) held &= ~7u; else if (bit == 2 || bit == 4) held &= ~1u;
            if (bit == 8) held &= ~56u; else if (bit == 16 || bit == 32) held &= ~8u;
            if (bit == 64 || bit == 128) held &= ~192u;
            if ((held & GroupMask(g)) == 0) {
                osBacked &= ~(1u << g);
                downTick[g] = 0;
            }
        }
    }
    void Reconcile(bool queueDown, ULONGLONG nowTick, int osDownOverride = -1) const {
        if (!held || queueDown) return;
        for (int g = 0; g < 3; ++g) {
            const unsigned mask = GroupMask(g);
            if ((held & mask) == 0) continue;
            const bool osDown = (osDownOverride >= 0) ? (osDownOverride != 0) : OsGroupDown(g);
            if (osDown) continue;
            const bool backed = (osBacked & (1u << g)) != 0;
            const ULONGLONG elapsed = (downTick[g] != 0 && nowTick >= downTick[g]) ? (nowTick - downTick[g]) : 0;
            // 物理按下的修饰键在系统快捷键/截图吞掉 KEYUP 后，经过极短保护窗(80ms)且 OS 键态已抬起即自愈；
            // 虚拟注入路径未触达硬件态时，超过 2500ms 且键态已抬起也强制清理，杜绝永久卡死。
            if ((backed && elapsed >= 80ULL) || elapsed >= 2500ULL) {
                held &= ~mask;
                osBacked &= ~(1u << g);
                downTick[g] = 0;
            }
        }
    }
    bool Bypass(WPARAM vk, LPARAM flags, bool queueDown, ULONGLONG nowTick = GetTickCount64(), int osDownOverride = -1) const {
        if (Bit(vk) != 0 || queueDown || (flags & (LPARAM(1) << 29)) != 0) return true;
        Reconcile(queueDown, nowTick, osDownOverride);
        return held != 0;
    }
    void Reset() {
        held = 0;
        osBacked = 0;
        downTick[0] = downTick[1] = downTick[2] = 0;
    }
};

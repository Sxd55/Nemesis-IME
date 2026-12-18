#pragma once
#include <windows.h>
// Track explicit TSF modifier events as well as the thread queue. Some browser
// TSF paths report the queue state late and may omit the test callback entirely.
struct ShortcutKeys {
    unsigned held=0;
    static unsigned Bit(WPARAM vk){switch(vk){case VK_CONTROL:return 1;case VK_LCONTROL:return 2;case VK_RCONTROL:return 4;case VK_MENU:return 8;case VK_LMENU:return 16;case VK_RMENU:return 32;case VK_LWIN:return 64;case VK_RWIN:return 128;default:return 0;}}
    void Note(WPARAM vk,bool down){const unsigned bit=Bit(vk);if(down)held|=bit;else {held&=~bit;if(bit==1)held&=~7u;else if(bit==2||bit==4)held&=~1u;if(bit==8)held&=~56u;else if(bit==16||bit==32)held&=~8u;}}
    bool Bypass(WPARAM vk,LPARAM flags,bool queueDown)const{return Bit(vk)!=0||held!=0||queueDown||(flags&(LPARAM(1)<<29))!=0;}
    void Reset(){held=0;}
};

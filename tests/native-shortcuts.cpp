#include "../shortcut-keys.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
int main(){ShortcutKeys k;assert(!k.Bypass('K',0,false));for(auto modifier:{VK_CONTROL,VK_LCONTROL,VK_RCONTROL,VK_MENU,VK_LMENU,VK_RMENU,VK_LWIN,VK_RWIN}){k.Note(modifier,true);for(auto letter:{'K','L','A','C','V','R','W'})assert(k.Bypass(letter,0,false));k.Note(modifier,false);assert(!k.Bypass('K',0,false));}assert(k.Bypass('K',LPARAM(1)<<29,false));assert(k.Bypass('K',0,true));k.Note(VK_CONTROL,true);k.Note(VK_CONTROL,true);k.Note(VK_CONTROL,false);assert(!k.Bypass('A',0,false));k.Note(VK_MENU,true);k.Reset();assert(!k.Bypass('A',0,false));puts("PASS shortcut tracking, missing queue state, Alt context, release and reset");}

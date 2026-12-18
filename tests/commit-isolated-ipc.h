#pragma once
#include <windows.h>
// This executable may never communicate with the installed candidate host or launch it.
inline HWND WINAPI CommitTestFindWindowW(LPCWSTR, LPCWSTR) { return nullptr; }
inline HINSTANCE WINAPI CommitTestShellExecuteW(HWND,LPCWSTR,LPCWSTR,LPCWSTR,LPCWSTR,INT) { return (HINSTANCE)33; }
inline void WINAPI CommitTestSleep(DWORD) {}
inline bool CommitTestShiftDown=false;
inline bool CommitTestCtrlDown=false;
inline SHORT WINAPI CommitTestGetKeyState(int key) {
    if (CommitTestCtrlDown&&(key==VK_CONTROL||key==VK_LCONTROL||key==VK_RCONTROL)) return (SHORT)0x8000;
    return CommitTestShiftDown&&(key==VK_SHIFT||key==VK_LSHIFT||key==VK_RSHIFT) ? (SHORT)0x8000 : 0;
}
#define FindWindowW CommitTestFindWindowW
#include <shellapi.h>
#define ShellExecuteW CommitTestShellExecuteW
#define Sleep CommitTestSleep
#define GetKeyState CommitTestGetKeyState

#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>

BOOL CALLBACK EnumThreadWin(HWND hwnd, LPARAM lp) {
    wchar_t cls[256] = {0};
    wchar_t title[256] = {0};
    GetClassNameW(hwnd, cls, 256);
    GetWindowTextW(hwnd, title, 256);
    printf("ThreadWin HWND: %p, Class: '%ls', Title: '%ls'\n", (void*)hwnd, cls, title);
    return TRUE;
}

int main(int argc, char** argv) {
    DWORD targetPid = 49028;
    if (argc > 1) targetPid = atoi(argv[1]);
    printf("Checking threads of PID %u...\n", targetPid);

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return 1;

    THREADENTRY32 te;
    te.dwSize = sizeof(te);
    if (Thread32First(snap, &te)) {
        do {
            if (te.th32OwnerProcessID == targetPid) {
                printf("  Thread ID: %u\n", te.th32ThreadID);
                EnumThreadWindows(te.th32ThreadID, EnumThreadWin, 0);
            }
        } while (Thread32Next(snap, &te));
    }
    CloseHandle(snap);
    return 0;
}

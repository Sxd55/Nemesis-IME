#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>

BOOL CALLBACK EnumThreadWndProc(HWND hwnd, LPARAM lp) {
    wchar_t cls[256] = {0};
    wchar_t title[256] = {0};
    GetClassNameW(hwnd, cls, 256);
    GetWindowTextW(hwnd, title, 256);
    wprintf(L"ThreadWnd: %p Class=[%ls] Title=[%ls] Visible=%d\n", hwnd, cls, title, IsWindowVisible(hwnd));
    return TRUE;
}

int main(int argc, char* argv[]) {
    DWORD targetPid = 0;
    if (argc > 1) {
        targetPid = (DWORD)atoi(argv[1]);
    }
    if (targetPid == 0) {
        printf("Usage: test_thread_win.exe <pid>\n");
        return 1;
    }
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return 1;

    THREADENTRY32 te = { sizeof(te) };
    if (Thread32First(snap, &te)) {
        do {
            if (te.th32OwnerProcessID == targetPid) {
                printf("Thread ID: %lu\n", te.th32ThreadID);
                EnumThreadWindows(te.th32ThreadID, EnumThreadWndProc, 0);
            }
        } while (Thread32Next(snap, &te));
    }
    CloseHandle(snap);
    return 0;
}

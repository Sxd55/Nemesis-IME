#include <windows.h>
#include <stdio.h>

BOOL CALLBACK EnumProc(HWND hwnd, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == (DWORD)lp) {
        wchar_t cls[256] = {0};
        wchar_t title[256] = {0};
        GetClassNameW(hwnd, cls, 256);
        GetWindowTextW(hwnd, title, 256);
        wprintf(L"HWND=%p Class=[%ls] Title=[%ls] Visible=%d\n", hwnd, cls, title, IsWindowVisible(hwnd));
    }
    return TRUE;
}

int main(int argc, char* argv[]) {
    DWORD pid = argc > 1 ? atoi(argv[1]) : 70728;
    printf("EnumWindows for PID %lu:\n", pid);
    EnumWindows(EnumProc, (LPARAM)pid);
    return 0;
}

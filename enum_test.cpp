#include <windows.h>
#include <stdio.h>

BOOL CALLBACK EnumProc(HWND hwnd, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    wchar_t cls[256] = { 0 };
    wchar_t title[256] = { 0 };
    GetClassNameW(hwnd, cls, 256);
    GetWindowTextW(hwnd, title, 256);
    if (wcsstr(cls, L"MMfree") || wcsstr(title, L"MMfree") || pid == (DWORD)lp) {
        printf("HWND: %p PID: %lu Class: %ls Title: %ls Visible: %d\n",
            hwnd, pid, cls, title, IsWindowVisible(hwnd));
    }
    return TRUE;
}

int main() {
    printf("Listing all windows for MMfree:\n");
    EnumWindows(EnumProc, 25424);
    return 0;
}

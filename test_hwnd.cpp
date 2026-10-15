#include <windows.h>
#include <stdio.h>

int main() {
    HWND h = (HWND)(ULONG_PTR)0x00610E38;
    printf("IsWindow(%p): %d\n", h, IsWindow(h));
    if (IsWindow(h)) {
        wchar_t cls[256] = { 0 };
        wchar_t title[256] = { 0 };
        GetClassNameW(h, cls, 256);
        GetWindowTextW(h, title, 256);
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        printf("PID: %lu, Class: '%ls', Title: '%ls'\n", pid, cls, title);
    }
    return 0;
}

#include <windows.h>
#include <stdio.h>

int main() {
    HWND h = (HWND)(ULONG_PTR)0x00590F18;
    printf("IsWindow(0x00590F18): %d\n", IsWindow(h));
    DWORD pid = 0;
    DWORD tid = GetWindowThreadProcessId(h, &pid);
    printf("PID: %u, TID: %u\n", pid, tid);

    wchar_t cls[256] = {0};
    GetClassNameW(h, cls, 256);
    printf("Class: '%ls'\n", cls);
    return 0;
}

#include <windows.h>
#include <stdio.h>

int main() {
    HWND h = FindWindowW(L"MMfreeWebUICandClass", nullptr);
    printf("FindWindowW('MMfreeWebUICandClass'): %p\n", (void*)h);
    if (h) {
        wchar_t cls[256] = {0};
        wchar_t title[256] = {0};
        GetClassNameW(h, cls, 256);
        GetWindowTextW(h, title, 256);
        printf("Class: %ls, Title: %ls, IsWindow: %d\n", cls, title, IsWindow(h));
    }
    return 0;
}

#include <windows.h>
#include <stdio.h>

int main() {
    HWND h = FindWindowW(L"MMfreeWebUICandClass", nullptr);
    printf("FindWindowW result: %p (decimal: %lld)\n", h, (long long)h);
    if (h) {
        wchar_t title[256] = {0};
        GetWindowTextW(h, title, 256);
        printf("Title: %ls\n", title);
    }
    return 0;
}

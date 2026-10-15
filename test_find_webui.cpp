#include <windows.h>
#include <stdio.h>

int main() {
    HWND hwnd = FindWindowW(L"MMfreeWebUICandClass", nullptr);
    printf("FindWindow MMfreeWebUICandClass = %p\n", hwnd);
    if (hwnd) {
        printf("IsWindowVisible = %d\n", IsWindowVisible(hwnd));
    }
    return 0;
}

#include <windows.h>
#include <stdio.h>

BOOL CALLBACK EnumAllProc(HWND hwnd, LPARAM lp) {
    wchar_t cls[256] = { 0 };
    wchar_t title[256] = { 0 };
    GetClassNameW(hwnd, cls, 256);
    GetWindowTextW(hwnd, title, 256);
    if (wcsstr(cls, L"MMfree") || wcsstr(title, L"MMfree") || wcsstr(cls, L"Cand")) {
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        printf("Enum Found! HWND: %p, PID: %lu, Class: '%ls', Title: '%ls'\n", hwnd, pid, cls, title);
    }
    return TRUE;
}

int main() {
    printf("EnumWindows searching:\n");
    EnumWindows(EnumAllProc, 0);

    // 检查所有顶级窗口，不管有没有 title
    HWND hFind = FindWindowW(L"MMfreeWebUICandClass", nullptr);
    printf("FindWindowW('MMfreeWebUICandClass', NULL) = %p\n", hFind);
    return 0;
}

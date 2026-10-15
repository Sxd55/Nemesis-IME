#include <windows.h>
#include <stdio.h>

int main() {
    printf("Starting MMfreeWebUI.exe directly in this process tree...\n");
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = { 0 };
    wchar_t cmd[] = L"C:\\Users\\24122\\AppData\\Local\\MMfreeIME\\MMfreeWebUI.exe";
    if (!CreateProcessW(cmd, nullptr, nullptr, nullptr, FALSE, 0, nullptr, L"C:\\Users\\24122\\AppData\\Local\\MMfreeIME", &si, &pi)) {
        printf("CreateProcessW failed! %lu\n", GetLastError());
        return 1;
    }
    printf("PID: %lu. Waiting up to 5 seconds...\n", pi.dwProcessId);
    DWORD dw = WaitForSingleObject(pi.hProcess, 5000);
    if (dw == WAIT_TIMEOUT) {
        printf("Process is STILL RUNNING after 5s! SUCCESS!\n");
    } else {
        DWORD exitCode = 0;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        printf("Process terminated! ExitCode: %lu (0x%08X)\n", exitCode, exitCode);
    }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return 0;
}

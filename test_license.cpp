// test_license.cpp - 授权自检（L2 口径）：打印机器码 + 当前授权状态；用于与 license_lib.py 交叉核对。
// 用法：test_license.exe [目录]   （目录默认取 %LOCALAPPDATA%\MMfreeIME）
#include "LicenseCheck.h"
#include <windows.h>
#include <cstdio>
#include <string>

static std::wstring DefaultDir()
{
    wchar_t buf[MAX_PATH] = { 0 };
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    std::wstring p(buf, n);
    p += L"\\MMfreeIME\\";
    return p;
}

int wmain(int argc, wchar_t** argv)
{
    std::wstring dir = (argc > 1) ? std::wstring(argv[1]) : DefaultDir();
    if (!dir.empty() && dir[dir.size() - 1] != L'\\') dir += L"\\";

    if (argc > 2 && wcscmp(argv[1], L"--sha256") == 0) {
        // 调试：打印 sha256(text) 的 hex（与 Python hashlib.sha256 对拍用）
        std::wstring w = argv[2];
        std::string s;
        for (size_t i = 0; i < w.size(); ++i) s += (char)w[i];
        printf("input  = [%s]\n", s.c_str());
        printf("sha256 = %s\n", lic::Sha256Hex(s).c_str());
        return 0;
    }

    char mc[32] = { 0 };
    lic::MachineCode(mc);
    wprintf(L"dir        = %s\n", dir.c_str());
    printf("machine    = %s\n", mc);
    if (argc > 1 && wcscmp(argv[1], L"--sources") == 0) {
        char cpu[256], guid[64], mac[32], vol[32];
        lic::Sources(cpu, guid, mac, vol);
        printf("cpu        = [%s]\n", cpu);
        printf("guid       = [%s]\n", guid);
        printf("mac        = [%s]\n", mac);
        printf("vol        = [%s]\n", vol);
        return 0;
    }

    lic::Result r;
    bool ok = lic::CheckNow(dir, &r);
    printf("ok         = %s\n", ok ? "1" : "0");
    printf("state      = %s\n", r.state);
    printf("reason     = %s\n", r.reason);
    printf("machine2   = %s\n", r.machine);
    printf("days_left  = %d\n", r.daysLeft);
    printf("expires_at = %lld\n", r.expiresAt);
    return ok ? 0 : 1;
}

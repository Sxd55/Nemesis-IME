// Isolated WebUI Phase 1 checks: single-instance mutex race guard & 64KB log cap.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

static std::wstring testRoot;
static HRESULT TestFolderPath(HWND, int, HANDLE, DWORD, LPWSTR result) {
    return wcscpy_s(result, MAX_PATH, testRoot.c_str()) == 0 ? S_OK : E_FAIL;
}
#define SHGetFolderPathW TestFolderPath
#define wWinMain UnusedHostEntryPoint
#include "../MMfreeWebUI.cpp"
#undef wWinMain
#undef SHGetFolderPathW

static unsigned webChecks = 0;
static void CheckW(bool ok, const char* msg) {
    if (!ok) {
        std::printf("FAIL %s\n", msg);
        std::abort();
    }
    ++webChecks;
    std::printf("PASS %s\n", msg);
}

int wmain() {
    namespace fs = std::filesystem;
    const auto dir = fs::current_path() / "artifacts" / "phase1" / ("webui-" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(dir / "MMfreeIME");
    testRoot = dir.wstring();

    // 1. Seed a >70KB log file and verify LogBoot caps/rotates it on startup
    const auto logPath = dir / "MMfreeIME" / "webui_boot.log";
    {
        std::ofstream out(logPath, std::ios::binary);
        std::string filler(70 * 1024, 'x');
        out.write(filler.data(), static_cast<std::streamsize>(filler.size()));
    }
    CheckW(fs::file_size(logPath) > 64 * 1024, "Seeded oversized webui_boot.log");
    LogBoot("fresh startup line");
    CheckW(fs::file_size(logPath) < 1024, "LogBoot rotates oversized webui_boot.log back under 1KB");

    // 2. Concurrent thread fails to acquire owned WebUI mutex even before any HWND exists
    const std::wstring mtxName = L"MnemosynePhase1TestMutex_" + std::to_wstring(GetCurrentProcessId());
    HANDLE h1 = nullptr;
    bool existed1 = true;
    CheckW(AcquireWebUIMutex(mtxName, &h1, &existed1) && h1 != nullptr && !existed1,
           "First WebUI instance acquires initial mutex ownership");

    bool secondAllowed = true;
    std::thread competitor([&]() {
        HANDLE h2 = nullptr;
        bool existed2 = false;
        secondAllowed = AcquireWebUIMutex(mtxName, &h2, &existed2);
        if (h2) {
            ReleaseMutex(h2);
            CloseHandle(h2);
        }
    });
    competitor.join();
    CheckW(!secondAllowed, "Second concurrent WebUI instance exits cleanly while first still owns mutex");

    ReleaseMutex(h1);
    CloseHandle(h1);

    // After owner releases cleanly, a new instance can take ownership
    HANDLE h3 = nullptr;
    CheckW(AcquireWebUIMutex(mtxName, &h3) && h3 != nullptr,
           "New WebUI instance can launch after previous owner exits");
    ReleaseMutex(h3);
    CloseHandle(h3);

    fs::remove_all(dir);
    std::printf("PASS %u Phase 1 WebUI checks\n", webChecks);
    return 0;
}

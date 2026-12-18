#include "../diagnostic-privacy.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

static unsigned checks = 0;
static void Expect(bool value) { if (!value) { std::fprintf(stderr, "failed check %u\n", checks + 1); std::abort(); } ++checks; }
static std::wstring Executable() { wchar_t path[32768] = {}; GetModuleFileNameW(nullptr,path,_countof(path)); return path; }
static DWORD Probe(const std::wstring& executable, const wchar_t* argument = L"--probe") {
    std::wstring command = L"\"" + executable + L"\" " + argument;
    STARTUPINFOW startup = {}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {};
    if (!CreateProcessW(executable.c_str(), &command[0], nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) return 255;
    WaitForSingleObject(process.hProcess, 10000);
    DWORD code = 255; GetExitCodeProcess(process.hProcess,&code);
    CloseHandle(process.hThread); CloseHandle(process.hProcess); return code;
}
static std::string ReadLog(const std::wstring& path) {
    std::ifstream file(path.c_str(),std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file),{});
}
int wmain(int argc, wchar_t** argv) {
    if (argc == 2 && wcscmp(argv[1],L"--probe") == 0)
        return imeprivacy::DiagnosticsEnabled() ? 0 : 7;
    if (argc == 2 && wcscmp(argv[1],L"--start-and-exit") == 0)
        return SUCCEEDED(imeprivacy::StartDiagnostics()) ? 0 : 8;
    auto executable = Executable();
    auto directory = executable.substr(0,executable.find_last_of(L"\\/"));
    Expect(directory.find(L"diagnostic-session") != std::wstring::npos);
    const auto log = directory + L"\\tip_debug.log";
    DeleteFileW(log.c_str()); // Exclusive synthetic test-output directory only.
    Expect(SUCCEEDED(imeprivacy::StopDiagnostics()));
    Expect(!imeprivacy::DiagnosticsEnabled());
    for (const char* variable : {"MNEMOSYNE_DIAGNOSTICS","TIP_DEBUG","MMFREE_KEYLOG"}) {
        SetEnvironmentVariableA(variable,"1"); Expect(!imeprivacy::DiagnosticsEnabled());
    }
    imeprivacy::WriteDiagnosticMetadata(nullptr,true,"[learn] SYNTHETIC-PRIVATE-TEXT");
    Expect(GetFileAttributesW(log.c_str()) == INVALID_FILE_ATTRIBUTES);
    Expect(imeprivacy::StartDiagnostics(0) == E_INVALIDARG);
    Expect(imeprivacy::StartDiagnostics(301) == E_INVALIDARG);
    Expect(SUCCEEDED(imeprivacy::StartDiagnostics()));
    auto status = imeprivacy::GetDiagnosticsStatus();
    Expect(status.active && status.appliesToProcess && status.remainingSeconds == 300);
    Expect(Probe(executable) == 0); // Separate process, same logon/installation.
    const auto isolatedDirectory = directory + L"\\installation-isolation";
    const auto isolatedExecutable = isolatedDirectory + L"\\native-diagnostic-session.exe";
    CreateDirectoryW(isolatedDirectory.c_str(),nullptr);
    Expect(CopyFileW(executable.c_str(),isolatedExecutable.c_str(),FALSE) != FALSE);
    Expect(Probe(isolatedExecutable) == 7); // Different install directory is isolated.
    Expect(Probe(isolatedExecutable,L"--start-and-exit") == 0);
    Expect(Probe(isolatedExecutable) == 7); // All holders exited: no persistent grant.
    DeleteFileW(isolatedExecutable.c_str());
    RemoveDirectoryW(isolatedDirectory.c_str());
    imeprivacy::WriteDiagnosticEvent(nullptr,imeprivacy::DiagnosticEvent::Commit,12345,E_ACCESSDENIED);
    imeprivacy::WriteDiagnosticMetadata(nullptr,true,"[learn] SYNTHETIC-PRIVATE-TEXT py=%s text=%s");
    imeprivacy::WriteDiagnosticMetadata(nullptr,true,"[SYNTHETIC-PRIVATE-TEXT] forbidden");
    auto text = ReadLog(log);
    Expect(text.find("event=commit duration_us=12345 hr=0x80070005") != std::string::npos);
    Expect(text.find("event=learn") != std::string::npos);
    Expect(text.find("SYNTHETIC") == std::string::npos);
    Expect(text.find("py=") == std::string::npos && text.find("text=") == std::string::npos);
    const auto before = text.size();
    imeprivacy::WriteDiagnosticEvent(nullptr,static_cast<imeprivacy::DiagnosticEvent>(999));
    Expect(ReadLog(log).size() == before);
    char code[32] = {};
    Expect(imeprivacy::DiagnosticEventCode("[GUARD] arbitrary suffix",code,sizeof(code)));
    Expect(std::strcmp(code,"guard") == 0);
    Expect(!imeprivacy::DiagnosticEventCode("[unknown]",code,sizeof(code)));
    Expect(!imeprivacy::DiagnosticEventCode("[input content]",code,sizeof(code)));
    Expect(!imeprivacy::DiagnosticEventCode("[unclosed",code,sizeof(code)));
    Expect(!imeprivacy::DiagnosticEventCode("[",code,sizeof(code)));
    Expect(!imeprivacy::DiagnosticEventCode("plain text",code,sizeof(code)));
    Expect(!imeprivacy::DiagnosticEventCode("[guard]",nullptr,0));
    Expect(!imeprivacy::DiagnosticEventCode("[guard]",code,1));
    Expect(!imeprivacy::DiagnosticEventCode("[abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz]",code,sizeof(code)));
    Expect(SUCCEEDED(imeprivacy::StartDiagnostics(300,GetCurrentProcessId())));
    status = imeprivacy::GetDiagnosticsStatus();
    Expect(status.active && status.appliesToProcess && status.targetProcessId == GetCurrentProcessId());
    Expect(Probe(executable) == 7); // Explicit PID scope cannot include another app.
    auto* shared = imeprivacy::diagnostic_detail::Shared().state;
    Expect(shared != nullptr);
    const auto creation = imeprivacy::diagnostic_detail::Read(&shared->targetCreation);
    InterlockedExchange64(&shared->targetCreation,creation + 1);
    Expect(!imeprivacy::DiagnosticsEnabled()); // Recycled PID needs same creation time.
    Expect(SUCCEEDED(imeprivacy::StartDiagnostics(1)));
    Sleep(1100);
    Expect(!imeprivacy::DiagnosticsEnabled());
    Expect(imeprivacy::GetDiagnosticsStatus().remainingSeconds == 0);
    imeprivacy::WriteDiagnosticEvent(nullptr,imeprivacy::DiagnosticEvent::Memory);
    Expect(ReadLog(log).size() == before); // No write after the deadline.
    Expect(SUCCEEDED(imeprivacy::StartDiagnostics(300)));
    Expect(SUCCEEDED(imeprivacy::StopDiagnostics()));
    Expect(Probe(executable) == 7); // Cross-process stop is observed immediately.
    imeprivacy::WriteDiagnosticMetadata(nullptr,true,"[guard] denied");
    Expect(ReadLog(log).size() == before);
    Expect(SUCCEEDED(imeprivacy::StartDiagnostics(300)));
    const auto magic = imeprivacy::diagnostic_detail::Read(&shared->magic);
    InterlockedExchange64(&shared->magic,0);
    Expect(!imeprivacy::DiagnosticsEnabled());
    InterlockedExchange64(&shared->magic,magic);
    InterlockedExchange64(&shared->deadline,imeprivacy::diagnostic_detail::Read(&shared->started)+301000);
    Expect(!imeprivacy::DiagnosticsEnabled()); // Corrupt/overlong leases fail closed.
    Expect(SUCCEEDED(imeprivacy::StartDiagnostics(300)));
    InterlockedExchange64(&shared->started,static_cast<LONG64>(GetTickCount64())+1000);
    Expect(!imeprivacy::DiagnosticsEnabled()); // Future/partially published state.
    Expect(SUCCEEDED(imeprivacy::StopDiagnostics()));
    for (const char* variable : {"MNEMOSYNE_DIAGNOSTICS","TIP_DEBUG","MMFREE_KEYLOG"})
        SetEnvironmentVariableA(variable,nullptr);
    Expect(!imeprivacy::DiagnosticsEnabled());
    std::printf("PASS %u limited metadata diagnostic checks; no real input/data read\n",checks);
}


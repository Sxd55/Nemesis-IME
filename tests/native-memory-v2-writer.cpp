// Frozen first-stage implementation: verifies an already-running v2 client
// fails closed once another client migrates the same profile to v3.
#include "fixtures/local-memory-store-v2.h"
#include <cassert>
#include <filesystem>
#include <iterator>
static std::string Contents(const std::string& path) {
    std::ifstream stream(std::filesystem::u8path(path), std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}
int wmain(int argc, wchar_t** argv) {
    assert(argc == 4); const auto path = std::filesystem::path(argv[1]).u8string();
    py::memory::Store stale; assert(stale.Load(path)); stale.Record({"ni hao", "拟好"});
    assert(py::memory::AtomicWrite(std::filesystem::path(argv[2]).u8string(), "ready"));
    const auto until = GetTickCount64() + 15000;
    while (!std::filesystem::exists(argv[3]) && GetTickCount64() < until) Sleep(2);
    assert(std::filesystem::exists(argv[3])); const auto before = Contents(path);
    assert(before.find("#mnemosyne\t3\t") == 0);
    assert(!stale.Save(path) && !stale.Load(path) && Contents(path) == before);
    return 0;
}

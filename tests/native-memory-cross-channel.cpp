// Cross-channel forgetting uses only synthetic profiles under artifacts/.
#include "../LocalMemoryStore.h"
#include <cassert>
#include <filesystem>
#include <iostream>
static int notifications = 0;
static BOOL WINAPI FixturePost(HWND, UINT, WPARAM, LPARAM) { ++notifications; return TRUE; }
#define PostMessageW FixturePost
#include "../settings-memory.h"
#undef PostMessageW
namespace fs = std::filesystem;
using py::memory::Store;
static int cases = 0;
static void Pass(const char* name) { std::cout << ++cases << ". " << name << " PASS\n"; }
static long long Count(const std::string& path, const std::vector<std::string>& key) {
    Store view(key.size()); assert(view.Load(path)); const auto* row = view.Find(key); return row ? row->strong : 0;
}
static std::string ETag(const std::string& path, const std::vector<std::string>& fields) {
    std::vector<py::memory::Entry> rows; assert(py::memory::ReadEntries(path, fields.size(), rows, "", 0, 5000));
    for (const auto& row : rows) if (row.fields == fields) return row.revision;
    assert(false); return {};
}
int main() {
    const auto dir = fs::current_path() / "artifacts" / "memory-cross-channel" / fs::u8path(py::memory::UniqueId()); fs::create_directories(dir);
    const auto file = [&](const char* name) { return (dir / name).u8string(); };
    const auto words = file("tip_user_words.tsv"), parse = file("tip_learn.tsv"), bigrams = file("tip_user_bigrams.tsv");
    Store w, p, b(3); assert(w.Load(words) && p.Load(parse) && b.Load(bigrams));
    w.Record({"ni hao", "拟好"}); w.Record({"n h", "拟好"}); w.Record({"ni hao", "你好"}); w.Record({"li hao", "拟好"});
    p.Record({"nihao", "ni hao"}); p.Record({"xian", "xi an"}); p.Record({"xian", "xian"});
    b.Record({"wo", "ni hao", "拟好"}); b.Record({"ni", "ni hao", "你好"});
    assert(w.Save(words) && p.Save(parse) && b.Save(bigrams));
    // Keys never seen on disk must be suppressed too, unlike key enumeration.
    w.Record({"ni hao", "拟好"}); w.Record({"wo men", "我们"});
    p.Record({"nhao", "ni hao"}); p.Record({"haoren", "hao ren"});
    b.Record({"previous-only-in-memory", "ni hao", "拟好"}); b.Record({"wo", "wo men", "我们"});
    const auto result = imesettings::ForgetReadingMemory(dir.u8string(), {"ni hao", "拟好"}, ETag(words, {"ni hao", "拟好"}));
    assert(result.complete && !result.selectedWordRetained && result.changed.size() == 3 && result.failed.empty() && notifications == 1);
    assert(w.Save(words) && p.Save(parse) && b.Save(bigrams));
    assert(!Count(words, {"ni hao", "拟好"}) && !Count(words, {"n h", "拟好"}) && Count(words, {"wo men", "我们"}) == 1);
    assert(Count(words, {"ni hao", "你好"}) == 1 && Count(words, {"li hao", "拟好"}) == 1);
    assert(!Count(parse, {"nihao", "ni hao"}) && !Count(parse, {"nhao", "ni hao"}) && Count(parse, {"haoren", "hao ren"}) == 1);
    assert(!Count(bigrams, {"wo", "ni hao", "拟好"}) && !Count(bigrams, {"previous-only-in-memory", "ni hao", "拟好"}));
    assert(Count(bigrams, {"wo", "wo men", "我们"}) == 1 && Count(bigrams, {"ni", "ni hao", "你好"}) == 1);
    Pass("three channels suppress saved and unseen pending targets while preserving other words/readings");
    w.Record({"ni hao", "拟好"}); p.Record({"nihao", "ni hao"}); b.Record({"wo", "ni hao", "拟好"});
    assert(w.Save(words) && p.Save(parse) && b.Save(bigrams));
    assert(Count(words, {"ni hao", "拟好"}) == 1 && Count(parse, {"nihao", "ni hao"}) == 1 && Count(bigrams, {"wo", "ni hao", "拟好"}) == 1);
    Pass("legitimate learning after refresh is allowed in every channel");
    const auto stale = ETag(words, {"ni hao", "拟好"}); w.Record({"ni hao", "拟好"}); assert(w.Save(words));
    const auto rejected = imesettings::ForgetReadingMemory(dir.u8string(), {"ni hao", "拟好"}, stale);
    assert(!rejected.complete && rejected.changed.empty() && rejected.selectedWordRetained);
    assert(Count(parse, {"nihao", "ni hao"}) == 1 && Count(bigrams, {"wo", "ni hao", "拟好"}) == 1);
    Pass("stale selected-word confirmation changes no channel");
    HANDLE locked = CreateFileW(py::memory::Wide(bigrams).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    assert(locked != INVALID_HANDLE_VALUE);
    const auto partial = imesettings::ForgetReadingMemory(dir.u8string(), {"ni hao", "拟好"}, ETag(words, {"ni hao", "拟好"})); CloseHandle(locked);
    assert(!partial.complete && partial.selectedWordRetained && partial.changed.size() == 1 && partial.changed[0] == "tip_learn.tsv");
    assert(partial.failed.size() == 1 && partial.failed[0] == "tip_user_bigrams.tsv");
    assert(Count(words, {"ni hao", "拟好"}) == 2 && !Count(parse, {"nihao", "ni hao"}) && Count(bigrams, {"wo", "ni hao", "拟好"}) == 1);
    const auto retried = imesettings::ForgetReadingMemory(dir.u8string(), {"ni hao", "拟好"}, ETag(words, {"ni hao", "拟好"}));
    assert(retried.complete && !Count(words, {"ni hao", "拟好"}) && !Count(bigrams, {"wo", "ni hao", "拟好"}));
    Pass("auxiliary durable-write failure reports partial completion and keeps visible word for retry");
    assert(w.Load(words) && p.Load(parse) && b.Load(bigrams)); w.Record({"ni hao", "拟好"}); p.Record({"nihao", "ni hao"}); b.Record({"wo", "ni hao", "拟好"});
    assert(w.Save(words) && p.Save(parse) && b.Save(bigrams));
    locked = CreateFileW(py::memory::Wide(words).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); assert(locked != INVALID_HANDLE_VALUE);
    const auto wordFailure = imesettings::ForgetReadingMemory(dir.u8string(), {"ni hao", "拟好"}, ETag(words, {"ni hao", "拟好"})); CloseHandle(locked);
    assert(!wordFailure.complete && wordFailure.selectedWordRetained && wordFailure.changed.size() == 2 && wordFailure.failed.size() == 1);
    assert(wordFailure.failed[0] == "tip_user_words.tsv" && Count(words, {"ni hao", "拟好"}) == 1 && !Count(parse, {"nihao", "ni hao"}));
    Pass("selected-file atomic replacement failure reports retained word after related channels reset");
    Store durable; assert(durable.Load(parse)); durable.Record({"unseen-before-failed-snapshot", "ni hao"}); durable.Record({"baoquan", "bao quan"});
    locked = CreateFileW(py::memory::Wide(parse).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); assert(locked != INVALID_HANDLE_VALUE);
    assert(!durable.Save(parse)); CloseHandle(locked); // Both events are durable in the journal.
    const auto recovered = imesettings::ForgetReadingMemory(dir.u8string(), {"ni hao", "拟好"}, ETag(words, {"ni hao", "拟好"}));
    assert(recovered.complete && durable.Save(parse));
    assert(!Count(parse, {"unseen-before-failed-snapshot", "ni hao"}) && Count(parse, {"baoquan", "bao quan"}) == 1);
    Pass("forget merges failed-snapshot durable journals then rejects stale retry without losing unrelated deltas");
    // Segmentation remains semantically distinct; xian is not the reading xi an.
    Store exact; assert(exact.ForgetMatchingFile(parse, "parse", {"XI'AN"}));
    assert(!Count(parse, {"xian", "xi an"}) && Count(parse, {"xian", "xian"}) == 1);
    Pass("reading canonicalization preserves distinct xi-an versus xian segmentation");
    std::ifstream input(fs::u8path(words)); std::string first; assert(std::getline(input, first) && first.find("#mnemosyne\t4\t") == 0);
    assert(py::memory::ReadGeneration(words) == py::memory::Split(first)[2]);
    input.close();
    Store cleared; assert(cleared.Load(words)); cleared.Record({"ni hao", "拟好"}); assert(py::memory::ClearStoreFile(words));
    assert(cleared.Save(words) && cleared.Rows().empty());
    Pass("v4 family metadata survives saves and full clear still invalidates stale pending");
    assert(!imesettings::ForgetReadingMemory(dir.u8string(), {"ni hao"}, "bad").complete);
    assert(!Store().ForgetMatchingFile(words, "invalid", {"ni hao"}));
    Pass("invalid scopes and selections fail without mutation");
    std::cout << "Cross-channel memory " << cases << " cases PASS; synthetic " << dir.u8string() << '\n';
}

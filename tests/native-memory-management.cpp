#include "../LocalMemoryStore.h"
#include "../PinyinEngine.h"
#include "../Lexicon.h"
#include <cassert>
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;
using py::memory::Store;
using py::memory::Receipt;
static int cases = 0;
static void Case(const char* name) { ++cases; std::cout << cases << ". " << name << " PASS\n"; }
static py::memory::Row Read(const std::string& path, const std::vector<std::string>& key) {
    Store s(key.size()); assert(s.Load(path)); auto r = s.Find(key); return r ? *r : py::memory::Row{};
}
int main() {
    auto dir = fs::current_path() / "artifacts" / "memory-management-tests" / fs::u8path(py::memory::UniqueId());
    fs::create_directories(dir);
    auto path = [&](const char* f) { return (dir / f).u8string(); };
    const std::vector<std::string> key{"ni hao", "拟好"}, other{"wo men", "我们"};
    Store a, b; assert(a.Load(path("shared.tsv")) && b.Load(path("shared.tsv")));
    auto one = a.RecordWithReceipt(key); assert(one.Valid() && a.CanUndoReceipt(one));
    assert(a.UndoReceipt(one) && !a.CanUndoReceipt(one) && !a.UndoReceipt(one));
    assert(!a.Find(key) && a.Save(path("shared.tsv")) && !Read(path("shared.tsv"), key).Count());
    Case("unsaved receipt undo is exact and one-shot");
    auto mine = a.RecordWithReceipt(key); assert(a.Save(path("shared.tsv"))); const auto firstTime = a.Find(key)->strongLast;
    Sleep(2); auto theirs = b.RecordWithReceipt(key); assert(b.Save(path("shared.tsv"))); auto peerTime = b.Find(key)->strongLast;
    assert(peerTime > firstTime && !b.CanUndoReceipt(mine) && a.Load(path("shared.tsv")));
    assert(a.UndoReceipt(mine) && a.Find(key)->strong == 1 && a.Find(key)->strongLast == peerTime);
    assert(a.Save(path("shared.tsv")) && Read(path("shared.tsv"), key).strong == 1);
    Case("saved receipt never subtracts another writer and preserves peer recency");
    assert(b.Load(path("shared.tsv"))); auto weak = b.RecordWithReceipt(key, false);
    Sleep(2); auto recent = b.RecordWithReceipt(key); assert(b.Save(path("shared.tsv")));
    assert(b.UndoReceipt(recent) && b.Find(key)->strongLast == peerTime && b.Find(key)->strong == 1);
    assert(b.UndoReceipt(weak) && b.Find(key)->weak == 0 && b.Save(path("shared.tsv")));
    Case("latest strong and weak removal restores genuine strongLast");
    assert(a.Load(path("shared.tsv"))); auto forgotten = a.RecordWithReceipt(key); auto unrelated = a.RecordWithReceipt(other);
    std::vector<py::memory::Entry> list; size_t total = 0;
    assert(py::memory::ReadEntries(path("shared.tsv"), 2, list, "拟", 0, 100, &total) && total == 1);
    assert(py::memory::ReadEntries(path("shared.tsv"), 2, list, "NIHAO", 0, 100, &total) && total == 1);
    assert(py::memory::ReadEntries(path("shared.tsv"), 2, list, "ni'hao", 0, 100, &total) && total == 1);
    auto rev = list[0].revision;
    assert(py::memory::ForgetFile(path("shared.tsv"), 2, key, rev));
    assert(!py::memory::ForgetFile(path("shared.tsv"), 2, key, rev));
    assert(a.Load(path("shared.tsv")) && !a.Find(key) && a.Find(other) && a.Pending() == 1);
    assert(!a.CanUndoReceipt(forgotten) && a.CanUndoReceipt(unrelated));
    assert(a.Save(path("shared.tsv")) && !Read(path("shared.tsv"), key).Count() && Read(path("shared.tsv"), other).strong == 1);
    Case("forget tombstone suppresses stale target pending without dropping unrelated pending");
    // A process which never refreshed after forget may append an old revision;
    // Save must still ignore it, and then new legitimate learning is accepted.
    b.RecordWithReceipt(key); assert(b.Save(path("shared.tsv")) && !b.Find(key));
    auto fresh = b.RecordWithReceipt(key); assert(fresh.Valid() && b.Save(path("shared.tsv")));
    assert(Read(path("shared.tsv"), key).strong == 1 && b.UndoReceipt(fresh) && b.Save(path("shared.tsv")));
    assert(!Read(path("shared.tsv"), key).Count());
    Case("stale save cannot revive; post-refresh learning is permitted");
    auto clearReceipt = a.RecordWithReceipt(other); assert(py::memory::ClearStoreFile(path("shared.tsv")));
    assert(a.Load(path("shared.tsv")) && !a.CanUndoReceipt(clearReceipt) && a.Rows().empty());
    assert(a.Save(path("shared.tsv")) && py::memory::ReadGeneration(path("shared.tsv")) != "legacy");
    Case("full clear expires receipt generation");

    // Snapshot replacement failure leaves durable add+undo events. Another
    // writer can replay them before the original retries, without double undo.
    Store retry; assert(retry.Load(path("retry.tsv"))); auto r = retry.RecordWithReceipt(key); assert(retry.Save(path("retry.tsv")));
    assert(retry.UndoReceipt(r));
    HANDLE block = CreateFileW(py::memory::Wide(path("retry.tsv")).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    assert(block != INVALID_HANDLE_VALUE && !retry.Save(path("retry.tsv"))); CloseHandle(block);
    Store rescuer; assert(rescuer.Load(path("retry.tsv")) && !rescuer.Find(key) && rescuer.Save(path("retry.tsv")));
    assert(retry.Save(path("retry.tsv")) && !Read(path("retry.tsv"), key).Count());
    Case("durable undo recovery and delayed retry remain idempotent");
    Store expiry; assert(expiry.Load(path("expiry.tsv"))); auto expired = expiry.RecordWithReceipt(key);
    for (int n = 0; n < 4200; ++n) expiry.Record(other);
    assert(expiry.Save(path("expiry.tsv")) && !expiry.CanUndoReceipt(expired) && !expiry.UndoReceipt(expired));
    assert(expiry.Find(key)->strong == 1 && expiry.Find(other)->strong == 4200);
    Case("receipt retention is bounded and expiry does not deduct baseline");
    assert(py::memory::DurableWrite(path("v2.tsv"), "#mnemosyne\t2\tlegacy\n#row\tni hao\t拟好\t5\t2\t1000000000\t900000000\n"));
    Store legacy; assert(legacy.Load(path("v2.tsv")) && legacy.Find(key)->strongLast == 900000000);
    legacy.SetPrune(100000, 5000); auto legacyReceipt = legacy.RecordWithReceipt(key); assert(legacy.Save(path("v2.tsv")));
    assert(legacy.UndoReceipt(legacyReceipt) && legacy.Find(key)->strong == 5 && legacy.Find(key)->strongLast == 900000000);
    assert(legacy.Save(path("v2.tsv")));
    std::ifstream version(fs::u8path(path("v2.tsv"))); std::string head; assert(std::getline(version, head) && head.find("#mnemosyne\t3\t") == 0);
    Case("v2 baseline migrates to v3 without fabricated receipt or recency");
    assert(py::memory::DurableWrite(path("old-writer.tsv"), "#mnemosyne\t2\tlegacy\n#row\tni hao\t拟好\t2\t0\t2000000000\t2000000000\n"));
    wchar_t executable[MAX_PATH]{}; assert(GetModuleFileNameW(nullptr, executable, MAX_PATH));
    const auto oldBinary = fs::path(executable).parent_path() / "native-memory-v2-writer.exe";
    auto command = L"\"" + oldBinary.wstring() + L"\" \"" + fs::u8path(path("old-writer.tsv")).wstring() + L"\" \""
        + fs::u8path(path("v2-ready")).wstring() + L"\" \"" + fs::u8path(path("v3-go")).wstring() + L"\"";
    STARTUPINFOW startup{}; startup.cb = sizeof(startup); PROCESS_INFORMATION process{};
    assert(CreateProcessW(nullptr, &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process));
    CloseHandle(process.hThread); const auto until = GetTickCount64() + 15000;
    while (!fs::exists(fs::u8path(path("v2-ready"))) && GetTickCount64() < until) Sleep(2);
    assert(fs::exists(fs::u8path(path("v2-ready"))));
    assert(py::memory::ForgetFile(path("old-writer.tsv"), 2, key));
    assert(py::memory::AtomicWrite(path("v3-go"), "go"));
    assert(WaitForSingleObject(process.hProcess, 20000) == WAIT_OBJECT_0);
    DWORD code = 1; assert(GetExitCodeProcess(process.hProcess, &code) && code == 0); CloseHandle(process.hProcess);
    assert(!Read(path("old-writer.tsv"), key).Count());
    Case("actual already-running v2 code refuses writes after v3 forget migration");
    Store aliases; assert(aliases.Load(path("list.tsv"))); aliases.Record({"zhong guo", "中果"}); aliases.Record({"chong guo", "中果"});
    aliases.Record({"weak", "弱"}, false); assert(aliases.Save(path("list.tsv")));
    assert(py::memory::ReadEntries(path("list.tsv"), 2, list, "中果", 0, 1, &total) && total == 2 && list.size() == 1);
    auto first = list[0]; assert(py::memory::ForgetFile(path("list.tsv"), 2, first.fields, first.revision));
    assert(py::memory::ReadEntries(path("list.tsv"), 2, list, "中果", 0, 100, &total) && total == 1);
    assert(py::memory::ReadEntries(path("list.tsv"), 2, list, "弱", 0, 100, &total) && total == 1 && list[0].count == 0 && list[0].weak == 1);
    Case("search pagination preserves distinct readings and sub-threshold evidence");
    Store changed; assert(changed.Load(path("list.tsv")));
    auto remaining = list[0]; // weak row from the preceding filtered read
    changed.Record(remaining.fields); assert(changed.Save(path("list.tsv")));
    assert(!py::memory::ForgetFile(path("list.tsv"), 2, remaining.fields, remaining.revision));
    Case("confirmation token rejects learning changes since list display");
    py::Lexicon words; assert(words.LoadUserWords(path("api-words.tsv")));
    auto wr = words.LearnWordWithReceipt("zhong guo", L"中果");
    assert(words.LookupUserWords("zh g").size() == 1 && words.SaveUserWords(path("api-words.tsv")));
    assert(words.CanUndoWordReceipt(wr) && words.UndoWordReceipt(wr) && words.LookupUserWords("zh g").empty());
    auto initial = words.LearnInitialCharWithReceipt('Z', L"中"); assert(words.CanUndoWordReceipt(initial) && words.UndoWordReceipt(initial));
    assert(words.LoadUserBigrams(path("api-bigrams.tsv"))); auto br = words.LearnBigramWithReceipt("wo", "ni hao", L"拟好");
    assert(words.CanUndoBigramReceipt(br) && words.SaveUserBigrams(path("api-bigrams.tsv")) && words.UndoBigramReceipt(br));
    py::Engine engine; assert(engine.Load(path("api-parse.tsv"))); auto er = engine.LearnWithReceipt("nihao", "ni hao");
    assert(engine.Save(path("api-parse.tsv")) && engine.CanUndoReceipt(er) && engine.UndoReceipt(er) && !engine.CanUndoReceipt(er));
    Case("public engine word alias initial and bigram APIs return exact receipts");
    assert(!py::memory::ForgetFile(path("list.tsv"), 2, {"bad\nfield", "x"}));
    assert(!py::memory::ForgetFile(path("list.tsv"), 2, {"wrong-field-count"}));
    assert(py::memory::ReadEntries(path("list.tsv"), 2, list, "", SIZE_MAX, SIZE_MAX, &total) && list.empty());
    Case("invalid keys and overflowing offsets are safely rejected or empty");
    std::cout << "Memory management " << cases << " cases PASS; synthetic fixture " << dir.u8string() << '\n';
}

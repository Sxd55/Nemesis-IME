// Background I/O snapshots: isolated synthetic data, no installed profile.
#include "../LocalMemoryStore.h"
#include <cassert>
#include <filesystem>
#include <iostream>
using py::memory::Store;
static int cases = 0;
static void Pass(const char* label) { std::cout << ++cases << ". " << label << " PASS\n"; }
static long long Count(const Store& value, const std::vector<std::string>& key) {
    const auto* row = value.Find(key); return row ? row->strong : 0;
}
int main() {
    const auto dir = std::filesystem::current_path() / "artifacts" / "memory-snapshot" / py::memory::UniqueId();
    std::filesystem::create_directories(dir);
    const auto path = (dir / "learning.tsv").u8string();
    Store main; assert(main.Load(path));
    main.Record({"ni hao", "你好"}); auto saved = main.CopyForIO();
    main.Record({"ni hao", "你好"}); main.Record({"shi jie", "世界"});
    assert(saved.Save(path) && main.AdoptSavedSnapshot(saved));
    assert(Count(main, {"ni hao", "你好"}) == 2 && Count(main, {"shi jie", "世界"}) == 1 && main.Pending() == 2);
    assert(!main.AdoptSavedSnapshot(saved));
    Pass("save acknowledgement preserves and replays newer pending without duplicate adoption");
    auto load = main.CopyForIO(); assert(load.Load(path));
    auto transported = load; assert(main.AdoptSavedSnapshot(transported));
    assert(main.Pending() == 2 && Count(main, {"ni hao", "你好"}) == 2);
    Pass("load-only snapshot survives value transport and does not require a write");
    auto chain = main.CopyForIO(); assert(chain.Load(path) && chain.Save(path) && main.AdoptSavedSnapshot(chain));
    assert(main.Pending() == 0 && Count(main, {"ni hao", "你好"}) == 2);
    Pass("load then save retains clone baseline");
    auto stale = main.CopyForIO(); assert(stale.Save(path)); assert(main.Load(path));
    assert(!main.AdoptSavedSnapshot(stale));
    auto stalePrune = main.CopyForIO(); assert(stalePrune.Save(path)); main.Prune(60, 5000);
    assert(!main.AdoptSavedSnapshot(stalePrune));
    auto staleClear = main.CopyForIO(); assert(staleClear.Save(path)); assert(main.Clear());
    assert(!main.AdoptSavedSnapshot(staleClear) && Count(main, {"ni hao", "你好"}) == 0);
    Pass("newer owner refresh prune and clear all reject stale results");
    main.Record({"ji yi", "记忆"}); auto reset = main.CopyForIO();
    main.Record({"xin ci", "新词"}); assert(py::memory::ClearStoreFile(path));
    assert(reset.Load(path) && main.AdoptSavedSnapshot(reset));
    assert(main.Pending() == 0 && Count(main, {"ji yi", "记忆"}) == 0 && Count(main, {"xin ci", "新词"}) == 0);
    main.Record({"xin ci", "新词"}); auto fresh = main.CopyForIO(); assert(fresh.Save(path) && main.AdoptSavedSnapshot(fresh));
    assert(Count(main, {"xin ci", "新词"}) == 1);
    Pass("disk generation clears old pending but allows new learning after refresh");
    main.Record({"ni hao", "拟好"}); main.Record({"wo men", "我们"}); auto forgotten = main.CopyForIO();
    Store eraser; assert(eraser.ForgetMatchingFile(path, "word", {"ni hao", "拟好"}));
    main.Record({"n h", "拟好"});
    assert(forgotten.Load(path) && main.AdoptSavedSnapshot(forgotten));
    assert(!Count(main, {"ni hao", "拟好"}) && !Count(main, {"n h", "拟好"}) && Count(main, {"wo men", "我们"}) == 1);
    assert(main.Pending() == 1);
    Pass("field-family epoch filters even new unsaved alias while keeping unrelated pending");
    auto failed = main.CopyForIO(); assert(!failed.Save((dir / "missing" / "learning.tsv").u8string()));
    assert(!main.AdoptSavedSnapshot(failed));
    Store peer; assert(peer.Load(path) && peer.Save(path)); assert(!main.AdoptSavedSnapshot(peer));
    Store wrongFields(3); assert(wrongFields.Load(path) && wrongFields.Save(path)); assert(!main.AdoptSavedSnapshot(wrongFields));
    Pass("failed I/O and unrelated writers or schemas are never adopted");
    const auto receipt = main.RecordWithReceipt({"wan an", "晚安"});
    auto beforeUndo = main.CopyForIO(); assert(beforeUndo.Save(path)); assert(main.UndoReceipt(receipt));
    assert(main.AdoptSavedSnapshot(beforeUndo) && !Count(main, {"wan an", "晚安"}) && main.Pending() == 1);
    auto undo = main.CopyForIO(); assert(undo.Save(path) && main.AdoptSavedSnapshot(undo));
    assert(!Count(main, {"wan an", "晚安"}) && !main.Pending());
    Pass("undo queued during save replays and persists exactly once");
}

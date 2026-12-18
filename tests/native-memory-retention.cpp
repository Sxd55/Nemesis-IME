// Only synthetic fixtures under artifacts/rea-20261021/memory/. No installed
// profile, notification broadcast, keyboard interception, or real learned text.
#ifdef MNEMOSYNE_MEMORY_BASELINE
#include "../artifacts/rea-20261021/memory/baseline/LocalMemoryStore.h"
#else
#include "../LocalMemoryStore.h"
#endif
#include <filesystem>
#include <iostream>
#include <initializer_list>

namespace fs = std::filesystem;
using py::memory::Store;
using Key = std::vector<std::string>;
struct SeedRow { Key fields; long long strong, weak; double last, strongLast; };
static int cases = 0, failed = 0;
static void Check(bool ok, const char* label) {
    ++cases; if (!ok) ++failed;
    std::cout << (ok ? "PASS " : "FAIL ") << cases << ": " << label << '\n';
}
static void Require(bool ok) { if (!ok) { std::cerr << "Fixture setup failed\n"; std::exit(90); } }
static bool Has(const Store& store, const Key& key) { return store.Find(key) != nullptr; }
static void Seed(const std::string& path, const std::vector<SeedRow>& rows) {
    std::ostringstream text; text << "#mnemosyne\t3\tfixture-generation\n#receipts\t1\n" << std::setprecision(17);
    for (const auto& row : rows)
        text << "#base\t" << py::memory::Join(row.fields) << '\t' << row.strong << '\t' << row.weak << '\t'
            << row.last << '\t' << row.strongLast << '\n';
    Require(py::memory::DurableWrite(path, text.str()));
}
int main() {
    const auto dir = fs::current_path() / "artifacts" / "rea-20261021" / "memory" / py::memory::UniqueId();
    fs::create_directories(dir);
    std::cout << "Synthetic fixture: " << dir.u8string() << '\n';
    const auto path = [&](const char* name) { return (dir / name).u8string(); };
    const double now = py::memory::Now(), day = 86400.0;
    const Key target{"shi", "诗"}, peerKey{"ci", "词"};
    const Key wa{"weak-a", "默认甲"}, wb{"weak-b", "默认乙"}, wc{"weak-c", "默认丙"};
    const std::vector<SeedRow> defaults{{wa, 0, 300, now - day, 0}, {wb, 0, 297, now - day, 0}, {wc, 0, 294, now - day, 0}};
    {
        auto p = path("weak-versus-correction.tsv"); Seed(p, defaults); Store store(2, 3); Require(store.Load(p));
        const auto receipt = store.RecordWithReceipt(target); Require(store.Save(p));
        Check(Has(store, target) && Has(store, wa) && Has(store, wb) && !Has(store, wc) && store.CanUndoReceipt(receipt),
              "capacity preserves one deliberate correction ahead of hundreds of default accepts");
    }
    {
        auto p = path("correction-recency.tsv");
        Seed(p, {{wa, 50, 0, now - 2 * day, now - 2 * day}, {wb, 49, 0, now - day, now - day}});
        Store store(2, 2); Require(store.Load(p)); store.RecordWithReceipt(target); Require(store.Save(p));
        Check(Has(store, target) && Has(store, wb) && !Has(store, wa),
              "new deliberate correction survives old frequent corrections when capacity is full");
    }
    {
        auto p = path("weak-does-not-refresh-deliberate-clock.tsv");
        Seed(p, {{wa, 1, 30000, now, now - 10 * day}, {target, 1, 0, now - day, now - day}});
        Store store(2, 1); Require(store.Load(p)); Require(store.Save(p));
        Check(Has(store, target) && !Has(store, wa), "ordinary accepts do not refresh deliberate-selection retention priority");
    }
    {
        auto p = path("pure-weak.tsv");
        Seed(p, {{wa, 0, 12, now - day, 0}, {wb, 0, 9, now, 0}, {wc, 0, 9, now - day, 0}});
        Store store(2, 2); Require(store.Load(p)); Require(store.Save(p));
        Check(Has(store, wa) && Has(store, wb) && !Has(store, wc), "pure weak rows retain count then recency order");
    }
    {
        auto p = path("weak-threshold.tsv"); Seed(p, {{wa, 0, 2, now, 0}, {wb, 0, 1, now - day, 0}});
        Store store(2, 2); Require(store.Load(p)); Require(store.Save(p));
        Check(store.Find(wa) && store.Find(wa)->Count() == 0 && store.Find(wb) && store.Find(wb)->Count() == 0,
              "retention never promotes below-threshold weak evidence into a learned count");
    }
    {
        auto p = path("peer-and-undo.tsv"); Seed(p, defaults); Store first(2, 3), second(2, 3);
        Require(first.Load(p) && second.Load(p)); const auto mine = first.RecordWithReceipt(target);
        const auto theirs = second.RecordWithReceipt(peerKey); Require(first.Save(p) && second.Save(p) && first.Load(p));
        const bool retained = Has(first, target) && Has(first, peerKey) && first.CanUndoReceipt(mine);
        const bool undone = first.UndoReceipt(mine); Require(first.Save(p) && second.Load(p));
        Check(retained && undone && !Has(second, target) && Has(second, peerKey) && second.CanUndoReceipt(theirs),
              "capacity keeps both writers' deliberate events and Undo removes only its own receipt");
    }
    {
        auto p = path("forget.tsv"); Seed(p, defaults); Store writer(2, 3), stale(2, 3), eraser(2, 3);
        Require(writer.Load(p)); writer.RecordWithReceipt(target); Require(writer.Save(p) && stale.Load(p));
        stale.RecordWithReceipt(target); const auto unrelated = stale.RecordWithReceipt(peerKey);
        Require(eraser.ForgetFile(p, target) && stale.Save(p));
        Check(!Has(stale, target) && Has(stale, peerKey) && stale.CanUndoReceipt(unrelated),
              "Forget rejects stale pending correction while preserving the other key and receipt");
    }
    {
        auto p = path("clear.tsv"); Seed(p, defaults); Store old(2, 3); Require(old.Load(p)); old.RecordWithReceipt(target);
        Require(py::memory::ClearStoreFile(p) && old.Save(p));
        const bool cleared = old.Rows().empty(); old.RecordWithReceipt(peerKey); Require(old.Save(p));
        Check(cleared && !Has(old, target) && Has(old, peerKey), "clear generation still rejects old evidence and accepts newly learned text");
    }
    {
        auto p = path("age.tsv");
        Seed(p, {{wa, 1, 0, now - 70 * day, now - 70 * day}, {wb, 2, 0, now - 70 * day, now - 70 * day}, {wc, 0, 3, now - 70 * day, 0}});
        Store store(2, 3); Require(store.Load(p)); Require(store.Save(p));
        Check(!Has(store, wa) && Has(store, wb) && !Has(store, wc), "existing 60-day single-count aging rule stays unchanged");
    }
    {
        auto p = path("zero-cap.tsv"); Seed(p, defaults); Store store(2, 0); Require(store.Load(p));
        const auto receipt = store.RecordWithReceipt(target); Require(store.Save(p));
        Check(store.Rows().empty() && !store.CanUndoReceipt(receipt), "zero capacity is bounded and expired receipts cannot subtract anything");
    }
    {
        auto p = path("default-5000-cap.tsv"); std::vector<SeedRow> rows;
        for (int i = 0; i < 5000; ++i) rows.push_back({{"weak-" + std::to_string(i), "synthetic"}, 0, 300, now - day, 0});
        Seed(p, rows); Store store; Require(store.Load(p)); const auto receipt = store.RecordWithReceipt(target); Require(store.Save(p));
        Store reloaded; Require(reloaded.Load(p));
        Check(Has(reloaded, target) && reloaded.Rows().size() == 5000 && store.CanUndoReceipt(receipt),
              "production 5000-row limit retains the new correction across durable save and fresh owner load");
    }
    {
        auto p = path("three-field-bigram.tsv");
        const Key old{"wo", "shi", "是"}, correction{"wo", "shi", "诗"};
        Seed(p, {{old, 0, 300, now - day, 0}}); Store store(3, 1); Require(store.Load(p));
        const auto receipt = store.RecordWithReceipt(correction); Require(store.Save(p));
        Check(Has(store, correction) && !Has(store, old) && store.CanUndoReceipt(receipt),
              "same evidence priority covers three-field personal context memory");
    }
    std::cout << "RESULT {\"cases\":" << cases << ",\"passed\":" << cases - failed << ",\"failed\":" << failed << "}\n";
    return failed ? 1 : 0;
}

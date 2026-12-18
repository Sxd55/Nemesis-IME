// Local-memory smoke tests. All fixtures are synthetic and created under artifacts/.
// Concurrency/crash recovery lives in tests/native-memory-transactions.cpp.
#include "PinyinEngine.h"
#include "CscLog.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;
static int Count(const std::string& file, const std::string& key, const std::string& choice) {
    py::memory::Store view;
    assert(view.Load(file));
    const auto* row = view.Find({key, choice});
    return row ? row->Count() : 0;
}
int main() {
    const auto directory = fs::current_path() / "artifacts" / "memory-smoke" / py::memory::UniqueId();
    fs::create_directories(directory);
    const auto file = (directory / "learn.tsv").u8string();
    py::Engine a, b;
    assert(a.Load(file) && b.Load(file));
    a.Learn("de", "de"); a.Learn("de", "de"); assert(a.Save(file));
    b.Learn("shi", "shi"); assert(b.Save(file));
    assert(Count(file,"de","de")==2 && Count(file,"shi","shi")==1);

    // No writes from Learn: events before an idle save are deliberately volatile.
    { py::Engine unsaved; assert(unsaved.Load(file)); unsaved.Learn("wo","wo"); }
    assert(Count(file,"wo","wo")==0);

    py::Engine weak; assert(weak.Load(file));
    weak.Learn("ceshi","ce shi",false); weak.Learn("ceshi","ce shi",false);
    assert(weak.Save(file) && Count(file,"ceshi","ce shi")==0);
    weak.Learn("ceshi","ce shi",false); assert(weak.Save(file));
    assert(Count(file,"ceshi","ce shi")==1);
    weak.UndoLearn("ceshi","ce shi",false); assert(weak.Save(file));
    assert(Count(file,"ceshi","ce shi")==0);

    // Export never rebinds the active store or consumes its pending evidence.
    a.Learn("wo","wo"); const auto exported=(directory/"export.tsv").u8string();
    assert(a.Export(exported));
    assert(Count(exported,"de","de")==2 && Count(exported,"wo","wo")==1);
    assert(a.PendingLearn()==1 && Count(file,"wo","wo")==0);
    assert(a.Save(file) && Count(file,"wo","wo")==1);

    py::Engine stale; assert(stale.Load(file)); stale.Learn("yang","yang");
    assert(py::memory::ClearStoreFile(file)); assert(stale.Save(file));
    assert(Count(file,"yang","yang")==0 && Count(file,"de","de")==0);

    py::Engine cap; assert(cap.Load(file));
    for(int i=0;i<12;++i)cap.Learn("jia","jia"); assert(cap.Save(file));
    // Counters are exact; the parse ranking bonus, rather than stored history, is capped.
    assert(Count(file,"jia","jia")==12);
    const auto begin=std::chrono::steady_clock::now();
    for(int i=0;i<500;++i)cap.Learn("ceshi","ce shi");
    const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    assert(ms<1000 && cap.PendingLearn()==500);
    for(int i=0;i<500;++i) {
        std::string sequence="old", ticks="old";
        assert(!csc::CommitSeq(directory.wstring(),L"synthetic private text",&sequence,&ticks));
        assert(sequence.empty() && ticks.empty());
    }
    assert(!fs::exists(directory/"tip_csc.log"));
    std::cout << "PASS local-memory smoke: exact merge, volatile-before-idle contract, weak/undo, export, clear, count and raw-log protection. Learn x500: " << ms << "ms\n";
}

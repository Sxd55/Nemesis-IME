// Tests use only a newly-created synthetic directory under artifacts/memory-tests/.
#include "../LocalMemoryStore.h"
#include "../PinyinEngine.h"
#include "../Lexicon.h"
#include "../settings-memory.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <functional>

namespace fs = std::filesystem;
using py::memory::Store;
static std::string U8(const fs::path& p) { return p.u8string(); }
static bool Retry(const std::function<bool()>& run) {
    for (int i = 0; i < 1000; ++i) { if (run()) return true; Sleep(2 + GetCurrentProcessId() % 7); }
    return false;
}
static long long Count(const fs::path& path, size_t fields, const std::vector<std::string>& key) {
    Store store(fields); assert(store.Load(U8(path))); auto* row = store.Find(key); return row ? row->strong : 0;
}
static int Worker(const fs::path& dir, const std::wstring& gateName, int id) {
    py::Engine engine; py::Lexicon lex;
    const auto parse = U8(dir / L"parse.tsv"), words = U8(dir / L"words.tsv"), bigrams = U8(dir / L"bigrams.tsv");
    assert(Retry([&] { return engine.Load(parse); }));
    assert(Retry([&] { return lex.LoadUserWords(words); }));
    assert(Retry([&] { return lex.LoadUserBigrams(bigrams); }));
    assert(py::memory::DurableWrite(U8(dir / (L"ready-" + std::to_wstring(id))), "ready"));
    HANDLE gate = OpenEventW(SYNCHRONIZE, FALSE, gateName.c_str()); assert(gate);
    assert(WaitForSingleObject(gate, 20000) == WAIT_OBJECT_0); CloseHandle(gate);
    for (int n = 0; n < 1000; ++n) {
        engine.Learn("zhongguo", "zhong guo");
        lex.LearnWord("zhong guo", L"中果"); lex.LearnInitialChar('z', L"中");
        lex.LearnBigram("wo", "zhong guo", L"中果");
        lex.LearnBigram("worker" + std::to_string(id), "zhong guo", L"中果");
        if ((n + 1) % 100 == 0) {
            assert(Retry([&] { return engine.Save(parse); }));
            assert(Retry([&] { return lex.SaveUserWords(words); }));
            assert(Retry([&] { return lex.SaveUserBigrams(bigrams); }));
        }
    }
    assert(!engine.PendingLearn() && !lex.PendingUserWords() && !lex.PendingUserBigrams()); return 0;
}
static PROCESS_INFORMATION Spawn(const std::wstring& arguments) {
    wchar_t binary[MAX_PATH]{}; assert(GetModuleFileNameW(nullptr, binary, MAX_PATH));
    auto command = std::wstring(L"\"") + binary + L"\" " + arguments;
    STARTUPINFOW startup{}; startup.cb = sizeof(startup); PROCESS_INFORMATION process{};
    assert(CreateProcessW(nullptr, &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process));
    CloseHandle(process.hThread); return process;
}
static void Tool(const std::wstring& arguments) {
    wchar_t binary[MAX_PATH]{}; assert(GetModuleFileNameW(nullptr, binary, MAX_PATH));
    auto command = L"\"" + (fs::path(binary).parent_path() / L"tip_learn_tool.exe").wstring() + L"\" " + arguments;
    STARTUPINFOW startup{}; startup.cb = sizeof(startup); PROCESS_INFORMATION process{};
    assert(CreateProcessW(nullptr, &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process));
    CloseHandle(process.hThread); assert(WaitForSingleObject(process.hProcess, 20000) == WAIT_OBJECT_0);
    DWORD code = 1; assert(GetExitCodeProcess(process.hProcess, &code) && code == 0); CloseHandle(process.hProcess);
}
int wmain(int argc, wchar_t** argv) {
    if (argc == 5 && std::wstring(argv[1]) == L"--worker") return Worker(argv[2], argv[3], _wtoi(argv[4]));
    if (argc == 3 && std::wstring(argv[1]) == L"--crash") {
        Store store; assert(store.Load(U8(fs::path(argv[2]) / L"crash.tsv")));
        for (int n = 0; n < 100; ++n) store.Record({"ni hao", "synthetic"});
        assert(!store.Save(U8(fs::path(argv[2]) / L"crash.tsv"))); // snapshot is deliberately deny-delete locked
        ExitProcess(0); // journal is durable; no destructor or normal exit save
    }
    const auto base = fs::current_path() / L"artifacts" / L"memory-tests" / fs::u8path("memory-synthetic-" + py::memory::UniqueId()) / L"合成用户";
    fs::path dir = base;
    fs::create_directories(dir);
    std::cout << "Synthetic fixture: " << U8(dir) << '\n';
    const auto start = std::chrono::steady_clock::now();
    for (int hosts : {2, 4, 8}) {
        dir = base / (L"matrix-" + std::to_wstring(hosts)); fs::create_directories(dir);
        const auto gateName = py::memory::Wide("Local\\Mnemosyne-memory-test-" + py::memory::UniqueId());
        HANDLE gate = CreateEventW(nullptr, TRUE, FALSE, gateName.c_str()); assert(gate);
        std::vector<PROCESS_INFORMATION> workers;
        for (int i = 0; i < hosts; ++i) workers.push_back(Spawn(L"--worker \"" + dir.wstring() + L"\" \"" + gateName + L"\" " + std::to_wstring(i)));
        assert(Retry([&] { for (int i = 0; i < hosts; ++i) if (!fs::exists(dir / (L"ready-" + std::to_wstring(i)))) return false; return true; }));
        SetEvent(gate);
        for (auto& p : workers) { assert(WaitForSingleObject(p.hProcess, 90000) == WAIT_OBJECT_0); DWORD code = 1;
            assert(GetExitCodeProcess(p.hProcess, &code) && code == 0); CloseHandle(p.hProcess); }
        CloseHandle(gate);
        assert(Count(dir / L"parse.tsv", 2, {"zhongguo", "zhong guo"}) == hosts * 1000);
        assert(Count(dir / L"words.tsv", 2, {"zhong guo", "中果"}) == hosts * 1000);
        assert(Count(dir / L"words.tsv", 2, {"z", "中"}) == hosts * 1000);
        assert(Count(dir / L"bigrams.tsv", 3, {"wo", "zhong guo", "中果"}) == hosts * 1000);
        for (int i = 0; i < hosts; ++i) assert(Count(dir / L"bigrams.tsv", 3, {"worker" + std::to_string(i), "zhong guo", "中果"}) == 1000);
        std::cout << hosts << " processes x 1000 x 5 learning events: shared and distinct channels exact.\n";
    }
    py::Lexicon index; assert(index.LoadUserWords(U8(dir / L"words.tsv")));
    assert(index.UserWordCount() == 2 && index.LookupUserWords("zh g").size() == 1);
    std::cout << "2/4/8 process matrix: 70,000 events exact; aliases are indexes.\n";

    // A stale full image and unflushed old-generation deltas cannot resurrect a clear.
    const auto clear = U8(dir / L"clear.tsv"); Store before, stale;
    assert(before.Load(clear)); before.Record({"a", "old"}); assert(before.Save(clear));
    assert(stale.Load(clear)); stale.Record({"a", "old"}); assert(py::memory::ClearStoreFile(clear));
    assert(stale.Save(clear)); assert(stale.Rows().empty());
    stale.Record({"a", "new"}); assert(stale.Save(clear)); assert(Count(fs::u8path(clear), 2, {"a", "new"}) == 1);

    // The actual settings helper clears all three stores and reports a partial
    // failure precisely. Cleared stores cannot be revived by still-running apps.
    const auto settingsDir = dir / L"settings-clear"; fs::create_directories(settingsDir);
    const auto settingsPath = [&](const wchar_t* file) { return U8(settingsDir / file); };
    Store settingsParse(2), settingsWords(2), settingsBigrams(3);
    assert(settingsParse.Load(settingsPath(L"tip_learn.tsv"))); settingsParse.Record({"nihao", "ni hao"});
    assert(settingsWords.Load(settingsPath(L"tip_user_words.tsv"))); settingsWords.Record({"ni hao", "synthetic"});
    assert(settingsBigrams.Load(settingsPath(L"tip_user_bigrams.tsv"))); settingsBigrams.Record({"wo", "ni hao", "synthetic"});
    assert(settingsParse.Save(settingsPath(L"tip_learn.tsv"))); assert(settingsWords.Save(settingsPath(L"tip_user_words.tsv")));
    assert(settingsBigrams.Save(settingsPath(L"tip_user_bigrams.tsv")));
    settingsParse.Record({"nihao", "ni hao"}); settingsWords.Record({"ni hao", "synthetic"});
    settingsBigrams.Record({"wo", "ni hao", "synthetic"});
    std::vector<std::string> failed;
    HANDLE settingsBlock = CreateFileW((settingsDir / L"tip_user_words.tsv").c_str(), GENERIC_READ, FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, 0, nullptr); assert(settingsBlock != INVALID_HANDLE_VALUE);
    assert(!imesettings::ClearLocalMemory(U8(settingsDir), &failed));
    assert(failed.size() == 1 && failed[0] == "tip_user_words.tsv"); CloseHandle(settingsBlock);
    assert(settingsParse.Save(settingsPath(L"tip_learn.tsv")) && settingsParse.Rows().empty());
    assert(settingsBigrams.Save(settingsPath(L"tip_user_bigrams.tsv")) && settingsBigrams.Rows().empty());
    assert(imesettings::ClearLocalMemory(U8(settingsDir)));
    assert(settingsWords.Save(settingsPath(L"tip_user_words.tsv")) && settingsWords.Rows().empty());

    // Weak default accepts do not produce one-shot fixed user candidates. Undo
    // can remove each evidence kind and works after a durable save/reload.
    const auto weakPath = U8(dir / L"weak.tsv"); py::Lexicon weak;
    assert(weak.LoadUserWords(weakPath)); weak.LearnWord("ni hao", L"拟好", false);
    assert(weak.LookupUserWords("ni hao").empty()); assert(weak.SaveUserWords(weakPath));
    py::Lexicon reload; assert(reload.LoadUserWords(weakPath)); reload.LearnWord("ni hao", L"拟好", false);
    assert(reload.LookupUserWords("ni hao").empty()); reload.LearnWord("ni hao", L"拟好", false);
    assert(reload.LookupUserWords("ni hao").size() == 1); reload.UndoLearnWord("ni hao", L"拟好", false);
    assert(reload.LookupUserWords("ni hao").empty()); reload.LearnWord("ni hao", L"拟好", true);
    assert(reload.LookupUserWords("ni hao").size() == 1); reload.UndoLearnWord("ni hao", L"拟好", true);
    assert(reload.LookupUserWords("ni hao").empty()); assert(reload.SaveUserWords(weakPath));
    Store undoEmpty; assert(undoEmpty.Load(U8(dir / L"undo-empty.tsv")));
    assert(!undoEmpty.Record({"a", "missing"}, true, -1) && !undoEmpty.Pending());
    assert(undoEmpty.Record({"a", "known"}, true));
    assert(!undoEmpty.Record({"a", "known"}, false, -1) && undoEmpty.Pending() == 1);

    // Bounded contention defers, keeps pending, and retries exactly once.
    const auto contended = U8(dir / L"contended.tsv"); Store waiting; assert(waiting.Load(contended)); waiting.Record({"a", "one"});
    { py::memory::Lock held(contended); assert(held); auto t = std::chrono::steady_clock::now(); assert(!waiting.Save(contended));
      assert((std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() < 100)); assert(waiting.Pending() == 1); }
    assert(waiting.Save(contended)); assert(Count(fs::u8path(contended), 2, {"a", "one"}) == 1);

    // Crash after a durable journal but before replacing a locked snapshot.
    const auto crash = dir / L"crash.tsv"; Store initial; assert(initial.Load(U8(crash))); assert(initial.Save(U8(crash)));
    HANDLE block = CreateFileW(crash.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); assert(block != INVALID_HANDLE_VALUE);
    auto process = Spawn(L"--crash \"" + dir.wstring() + L"\""); assert(WaitForSingleObject(process.hProcess, 20000) == WAIT_OBJECT_0);
    DWORD code = 1; assert(GetExitCodeProcess(process.hProcess, &code) && code == 0); CloseHandle(process.hProcess); CloseHandle(block);
    assert(Count(crash, 2, {"ni hao", "synthetic"}) == 100);
    Store recovery; assert(recovery.Load(U8(crash))); assert(recovery.Save(U8(crash))); assert(recovery.Save(U8(crash)));
    assert(Count(crash, 2, {"ni hao", "synthetic"}) == 100);

    // Failed snapshot keeps local pending and duplicate durable append IDs are ignored.
    recovery.Record({"ni hao", "synthetic"});
    block = CreateFileW(crash.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); assert(block != INVALID_HANDLE_VALUE);
    assert(!recovery.Save(U8(crash)) && recovery.Pending() == 1); assert(!recovery.Save(U8(crash)) && recovery.Pending() == 1);
    CloseHandle(block); assert(recovery.Save(U8(crash))); assert(Count(crash, 2, {"ni hao", "synthetic"}) == 101);

    // A failed writer can retry after two other writers recovered and compacted
    // its journal. Missing journal must never erase its durable acknowledgement.
    Store delayed, rescuer, later;
    assert(delayed.Load(U8(crash))); delayed.Record({"ni hao", "synthetic"});
    block = CreateFileW(crash.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); assert(block != INVALID_HANDLE_VALUE);
    assert(!delayed.Save(U8(crash)) && delayed.Pending() == 1); CloseHandle(block);
    assert(rescuer.Load(U8(crash))); assert(rescuer.Save(U8(crash)));
    assert(later.Load(U8(crash))); assert(later.Save(U8(crash)));
    assert(delayed.Save(U8(crash))); assert(Count(crash, 2, {"ni hao", "synthetic"}) == 102);

    // Import snapshots merge max evidence with recovered and pending deltas.
    // Reimport does not double counts, and default weak evidence is retained.
    const auto merge = U8(dir / L"import.tsv"); Store active;
    assert(active.Load(merge)); active.Record({"ni hao", "synthetic"}, false);
    active.Record({"ni hao", "synthetic"}, false); assert(active.Save(merge));
    active.Record({"ni hao", "synthetic"}); // unflushed concurrent active app
    py::memory::ImportResult stats;
    std::vector<py::memory::ImportRow> rows{{{"ni hao", "synthetic"}, 7, 0}, {{"wo men", "second"}, 3, 0}};
    assert(py::memory::ImportMerge(merge, 2, rows, &stats));
    assert(stats.before == 0 && stats.after == 2 && stats.added == 2);
    assert(py::memory::ImportMerge(merge, 2, rows, &stats)); assert(stats.before == 2 && stats.added == 0);
    assert(active.Load(merge)); assert(active.Pending() == 1); assert(active.Save(merge));
    assert(Count(fs::u8path(merge), 2, {"ni hao", "synthetic"}) == 8);
    Store merged; assert(merged.Load(merge)); assert(merged.Find({"ni hao", "synthetic"})->weak == 2);
    assert(!py::memory::ImportMerge(merge, 2, {{{"bad\nfield", "x"}, 10, 0}}, &stats));
    assert(Count(fs::u8path(merge), 2, {"ni hao", "synthetic"}) == 8);

    // An import folds another process's durable journal without dropping its ack.
    active.Record({"ni hao", "synthetic"});
    block = CreateFileW(fs::u8path(merge).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); assert(block != INVALID_HANDLE_VALUE);
    assert(!active.Save(merge)); CloseHandle(block);
    assert(py::memory::ImportMerge(merge, 2, rows, &stats)); assert(active.Save(merge));
    assert(Count(fs::u8path(merge), 2, {"ni hao", "synthetic"}) == 9);

    // Pruning is a persistent canonical-store policy, not only a temporary index edit.
    const auto prunePath = U8(dir / L"pruned.tsv"); py::Lexicon pruned;
    assert(pruned.LoadUserWords(prunePath));
    pruned.LearnWord("a a", L"甲甲"); pruned.LearnWord("b b", L"乙乙"); pruned.LearnWord("b b", L"乙乙");
    pruned.PruneUserWords(60, 1); assert(pruned.UserWordCount() == 1); assert(pruned.SaveUserWords(prunePath));
    py::Lexicon prunedReload; assert(prunedReload.LoadUserWords(prunePath)); assert(prunedReload.UserWordCount() == 1);

    // Thirty accepts of an existing first choice must not defeat a deliberate
    // correction. Its stronger source and timestamp survive save and reload.
    const auto rankPath = U8(dir / L"ranking.tsv"); py::Lexicon ranking; py::Engine rankEngine;
    assert(ranking.Load("tip_lex.dat")); assert(ranking.LoadUserWords(rankPath));
    for (int n = 0; n < 30; ++n) ranking.LearnWord("ni hao", L"你好", false);
    ranking.LearnWord("ni hao", L"拟好", true);
    assert(ranking.LookupUserWords("ni hao")[0] == L"拟好");
    auto ranked = py::CollectCandidatesEx(rankEngine, ranking, "nihao", 105); assert(!ranked.empty() && ranked[0] == L"拟好");
    assert(ranking.SaveUserWords(rankPath));
    py::Lexicon rankReload; assert(rankReload.Load("tip_lex.dat")); assert(rankReload.LoadUserWords(rankPath));
    for (int n = 0; n < 30; ++n) rankReload.LearnWord("ni hao", L"你好", false);
    ranked = py::CollectCandidatesEx(rankEngine, rankReload, "nihao", 105); assert(!ranked.empty() && ranked[0] == L"拟好");
    rankReload.LearnWord("ni hao", L"倪好", true);
    assert(rankReload.LookupUserWords("ni hao")[0] == L"倪好");
    rankReload.UndoLearnWord("ni hao", L"倪好", true);
    assert(rankReload.LookupUserWords("ni hao")[0] == L"拟好");
    py::Engine parseRanking;
    for (int n = 0; n < 30; ++n) parseRanking.Learn("xian", "xian", false);
    parseRanking.Learn("xian", "xi an", true);
    auto corrected = parseRanking.Correct("xian"); assert(!corrected.empty() && corrected[0].pinyin == "xi an" && corrected[0].faithful);
    py::Lexicon nextRanking;
    for (int n = 0; n < 30; ++n) nextRanking.LearnBigram("wo", "ni hao", L"你好", false);
    nextRanking.LearnBigram("wo", "ni hao", L"拟好", true);
    auto next = nextRanking.NextWords("wo", 5); assert(!next.empty() && next[0] == L"拟好");

    // Export is a read of the current merged profile plus pending evidence. It
    // does not move the profile binding, acknowledge pending, or overwrite source.
    const auto exportSource = U8(dir / L"export-source.tsv"), exportPath = U8(dir / L"export-copy.tsv");
    py::Engine exporter;
    assert(exporter.Load(exportSource)); exporter.Learn("nihao", "ni hao"); assert(exporter.Save(exportSource));
    exporter.Learn("nihao", "ni hao"); assert(exporter.PendingLearn() == 1);
    assert(exporter.Export(exportPath)); assert(exporter.PendingLearn() == 1);
    assert(Count(fs::u8path(exportSource), 2, {"nihao", "ni hao"}) == 1);
    assert(Count(fs::u8path(exportPath), 2, {"nihao", "ni hao"}) == 2);
    assert(!exporter.Export(exportSource)); assert(!exporter.Save(exportPath));
    assert(exporter.Save(exportSource) && !exporter.PendingLearn());
    assert(Count(fs::u8path(exportSource), 2, {"nihao", "ni hao"}) == 2);
    const auto toolExport = dir / L"工具导出.tsv";
    Tool(L"stats --file \"" + fs::u8path(exportSource).wstring() + L"\"");
    Tool(L"export \"" + toolExport.wstring() + L"\" --file \"" + fs::u8path(exportSource).wstring() + L"\"");
    assert(Count(toolExport, 2, {"nihao", "ni hao"}) == 2);
    Tool(L"clear --file \"" + fs::u8path(exportSource).wstring() + L"\"");
    Store toolCleared; assert(toolCleared.Load(exportSource) && toolCleared.Rows().empty());
    size_t backupCount = 0;
    for (const auto& entry : fs::directory_iterator(dir)) {
        const auto name = entry.path().filename().u8string();
        if (name.find("export-source.tsv.bak_") == 0 && entry.path().extension() != L".lock") {
            ++backupCount; assert(Count(entry.path(), 2, {"nihao", "ni hao"}) == 2);
        }
    }
    assert(backupCount == 1);

    // Legacy UTF-8 TSV is imported, including exact old counts; new snapshots retain public TSV rows.
    const auto legacy = U8(dir / L"legacy.tsv"); assert(py::memory::DurableWrite(legacy, "ni hao\t你好\t4\t2000000000\n"));
    py::Lexicon imported; assert(imported.LoadUserWords(legacy)); assert(imported.LookupUserWords("ni hao").size() == 1);
    imported.LearnWord("ni hao", L"你好"); assert(imported.SaveUserWords(legacy)); assert(Count(fs::u8path(legacy), 2, {"ni hao", "你好"}) == 5);

    // Old PID journals migrate once before the first explicit clear. A retained
    // open journal can be recovered repeatedly without multiplying its counts.
    const auto oldJournal = legacy + ".12345.journal";
    assert(py::memory::DurableWrite(oldJournal, "ni hao\t你好\nni hao\t你好\n"));
    Store migrated; assert(migrated.Load(legacy)); assert(migrated.Find({"ni hao", "你好"})->strong == 7);
    HANDLE keepJournal = CreateFileW(py::memory::Wide(oldJournal).c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr); assert(keepJournal != INVALID_HANDLE_VALUE);
    assert(migrated.Save(legacy)); assert(migrated.Save(legacy));
    assert(Count(fs::u8path(legacy), 2, {"ni hao", "你好"}) == 7);
    assert(py::memory::DurableWrite(oldJournal, "ni hao\t你好\n", true));
    assert(migrated.Save(legacy)); assert(Count(fs::u8path(legacy), 2, {"ni hao", "你好"}) == 8);
    CloseHandle(keepJournal); assert(migrated.Save(legacy)); assert(!fs::exists(fs::u8path(oldJournal)));
    assert(py::memory::ClearStoreFile(legacy));
    assert(py::memory::DurableWrite(oldJournal, "ni hao\t你好\n"));
    assert(migrated.Load(legacy) && migrated.Rows().empty()); assert(migrated.Save(legacy));
    assert(Count(fs::u8path(legacy), 2, {"ni hao", "你好"}) == 0);
    std::cout << "Clear generations/settings partial failure, weak evidence/undo, bounded lock deferral, durable crash recovery, delayed retry dedup, canonical import, persistent prune, Unicode/legacy: PASS\n";
    std::cout << "Total seconds: " << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << '\n';
    return 0;
}

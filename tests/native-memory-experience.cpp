// Rank-based experience checks, entirely synthetic profiles under artifacts/.
// No installed TIP or real user memory is opened.
#include "../PinyinEngine.h"
#include "../Lexicon.h"
static int reloadNotifications = 0;
static BOOL WINAPI FixturePost(HWND, UINT, WPARAM, LPARAM) { ++reloadNotifications; return TRUE; }
#define PostMessageW FixturePost
#include "../settings-memory.h"
#undef PostMessageW
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
namespace fs = std::filesystem;
static const std::wstring target = L"诗";
static int checks = 0;
static std::ofstream evidence;
static std::string Utf8(const std::wstring& text) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0, nullptr, nullptr);
    std::string result(n, 0); if (n) WideCharToMultiByte(CP_UTF8, 0, text.data(), int(text.size()), result.data(), n, nullptr, nullptr);
    return result;
}
struct Profile {
    fs::path dir;
    py::Engine engine;
    py::Lexicon lex;
    explicit Profile(const fs::path& p) : dir(p) {
        fs::create_directories(dir);
        assert(lex.Load("tip_lex.dat"));
        assert(Reload());
    }
    std::string File(const char* name) const { return (dir / name).u8string(); }
    bool Reload() {
        return engine.Load(File("tip_learn.tsv")) && lex.LoadUserWords(File("tip_user_words.tsv"))
            && lex.LoadUserBigrams(File("tip_user_bigrams.tsv"));
    }
    bool Save() {
        return engine.Save(File("tip_learn.tsv")) && lex.SaveUserWords(File("tip_user_words.tsv"))
            && lex.SaveUserBigrams(File("tip_user_bigrams.tsv"));
    }
    std::pair<int, std::wstring> Rank() {
        std::vector<std::string> pinyin, remaining;
        const auto candidates = py::CollectCandidatesEx(engine, lex, "shi", 105, &pinyin, &remaining);
        assert(!candidates.empty());
        int rank = 0;
        for (size_t i = 0; i < candidates.size(); ++i)
            if (candidates[i] == target && remaining[i].empty()) { rank = int(i) + 1; break; }
        return {rank, candidates[0]};
    }
};
static void Pass(const char* name) { std::cout << ++checks << ". " << name << " PASS\n"; }
static void Record(const char* phase, const std::pair<int, std::wstring>& rank) {
    evidence << phase << '\t' << rank.first << '\t' << Utf8(rank.second) << '\n';
}
static std::string Revision(Profile& p) {
    std::vector<py::memory::Entry> rows;
    assert(py::memory::ReadEntries(p.File("tip_user_words.tsv"), 2, rows, "", 0, 5000));
    for (const auto& row : rows) if (row.fields == std::vector<std::string>{"shi", "诗"}) return row.revision;
    assert(false); return {};
}
static void ChildVerify(const fs::path& dir, int expectedRank) {
    wchar_t binary[MAX_PATH]{}; assert(GetModuleFileNameW(nullptr, binary, MAX_PATH));
    auto command = std::wstring(L"\"") + binary + L"\" --verify \"" + dir.wstring() + L"\" " + std::to_wstring(expectedRank);
    STARTUPINFOW startup{}; startup.cb = sizeof(startup); PROCESS_INFORMATION child{};
    assert(CreateProcessW(nullptr, &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &child));
    CloseHandle(child.hThread); assert(WaitForSingleObject(child.hProcess, 20000) == WAIT_OBJECT_0);
    DWORD code = 1; assert(GetExitCodeProcess(child.hProcess, &code) && code == 0); CloseHandle(child.hProcess);
}
int wmain(int argc, wchar_t** argv) {
    if (argc == 4 && std::wstring(argv[1]) == L"--verify") {
        Profile fresh(argv[2]); return fresh.Rank().first == _wtoi(argv[3]) ? 0 : 5;
    }
    const auto root = fs::current_path() / "artifacts" / "memory-experience-20261021" / fs::u8path(py::memory::UniqueId());
    fs::create_directories(root); evidence.open(root / "rank-trace.tsv", std::ios::binary);
    evidence << "phase\ttarget_rank\tfirst_candidate\n";
    Profile original(root / "explicit");
    const auto baseline = original.Rank(); Record("fresh", baseline); assert(baseline.first != 1);
    auto parse = original.engine.LearnWithReceipt("shi", "shi", true);
    auto word = original.lex.LearnWordWithReceipt("shi", target, true);
    auto bigram = original.lex.LearnBigramWithReceipt("wo", "shi", target, true);
    assert(parse.Valid() && word.Valid() && bigram.Valid());
    const auto selected = original.Rank(); Record("one_explicit_selection", selected); assert(selected.first == 1);
    assert(original.Save()); ChildVerify(original.dir, 1);
    Pass("one explicit correction promotes a real same-sound alternative and survives a fresh process");
    Profile secondApplication(original.dir); assert(secondApplication.Rank().first == 1);
    for (int round = 0; round < 5; ++round) {
        original.lex.LearnWord("shi", target, true); assert(original.Save());
        assert(secondApplication.Reload() && secondApplication.Rank().first == 1);
        Record(("repeat_round_" + std::to_string(round + 1)).c_str(), secondApplication.Rank());
    }
    Pass("five synthetic use/reload rounds keep the preference consistent across independent engine owners");

    Profile rollback(root / "rollback"); const auto beforeUndo = rollback.Rank();
    auto mistaken = rollback.lex.LearnWordWithReceipt("shi", target, true); assert(rollback.Rank().first == 1);
    assert(rollback.Save() && rollback.lex.UndoWordReceipt(mistaken));
    Record("mistake_undone", rollback.Rank()); assert(rollback.Rank() == beforeUndo);
    assert(!rollback.lex.UndoWordReceipt(mistaken) && rollback.Save()); ChildVerify(rollback.dir, beforeUndo.first);
    Pass("exact one-shot receipt undo restores the original first candidate and target rank after restart");

    Profile weak(root / "weak"); const auto weakBaseline = weak.Rank();
    for (int n = 1; n <= 2; ++n) {
        weak.lex.LearnWord("shi", target, false); assert(weak.lex.LookupUserWords("shi").empty());
        assert(weak.Rank() == weakBaseline && weak.Save());
        ChildVerify(weak.dir, weakBaseline.first); Record(("default_accept_" + std::to_string(n)).c_str(), weak.Rank());
    }
    weak.lex.LearnWord("shi", target, false); assert(!weak.lex.LookupUserWords("shi").empty());
    Record("three_weak_accepts_threshold", weak.Rank());
    weak.lex.UndoLearnWord("shi", target, false); assert(weak.Rank() == weakBaseline);
    Pass("one or two weak accepts do not pin a candidate; three reach the documented threshold and undo removes it");

    Profile owner(root / "multiwriter"), peer(owner.dir);
    auto mine = owner.lex.LearnWordWithReceipt("shi", target); assert(owner.Save());
    auto theirs = peer.lex.LearnWordWithReceipt("shi", target); assert(peer.Save());
    assert(owner.Reload() && owner.lex.UndoWordReceipt(mine) && owner.Save());
    assert(owner.Rank().first == 1); Record("undo_mine_preserves_peer", owner.Rank());
    assert(peer.Reload() && peer.lex.UndoWordReceipt(theirs) && peer.Save());
    assert(peer.Rank() == baseline); ChildVerify(peer.dir, baseline.first);
    Pass("one writer undo preserves another writer preference, then the peer undo restores baseline");

    Profile forget(root / "forget"), stale(forget.dir);
    forget.engine.Learn("shi", "shi"); forget.lex.LearnWord("shi", target);
    forget.lex.LearnBigram("wo", "shi", target); assert(forget.Save());
    assert(stale.Reload()); stale.engine.Learn("shi", "shi"); stale.lex.LearnWord("shi", target);
    stale.lex.LearnBigram("wo", "shi", target); stale.lex.LearnWord("ni hao", L"拟好");
    const auto result = imesettings::ForgetReadingMemory(forget.dir.u8string(), {"shi", "诗"}, Revision(forget));
    assert(result.complete && result.changed.size() == 3 && reloadNotifications == 1 && stale.Save());
    assert(forget.Reload() && forget.Rank() == baseline); Record("forgotten_after_stale_save", forget.Rank());
    assert(forget.lex.LookupUserWords("ni hao") == std::vector<std::wstring>{L"拟好"});
    assert(forget.lex.NextWords("wo", 10).empty()); ChildVerify(forget.dir, baseline.first);
    Pass("cross-channel forget restores ranking, rejects stale pending resurrection, and preserves unrelated preference");
    forget.lex.LearnWord("shi", target); assert(forget.Rank().first == 1 && forget.Save());
    const auto newReceipt = forget.lex.LearnWordWithReceipt("shi", target); assert(newReceipt.Valid());
    assert(imesettings::ClearLocalMemory(forget.dir.u8string())); assert(forget.Save() && forget.Reload());
    assert(!forget.lex.CanUndoWordReceipt(newReceipt) && forget.Rank() == baseline);
    ChildVerify(forget.dir, baseline.first); Record("cleared_no_resurrection", forget.Rank());
    Pass("full clear expires pending receipts and restores baseline after a fresh process");
    std::cout << "Memory experience " << checks << " cases PASS; rank evidence " << root.u8string() << '\n';
}

// Phase 1 regression checks: VMode pipeline, bigram context rerank, indexed
// personal phrase matching, WebUI single-instance/log-cap, and DLL VEH scope.
#define wmain PreviousCommitTestMain
#include "tsf-tests-src/native-commit-transactions.cpp"
#undef wmain

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>
#include <chrono>

static unsigned phase1Checks = 0;
static void CheckP1(bool ok, const char* msg) {
    if (!ok) {
        std::printf("FAIL %s\n", msg);
        std::fflush(stdout);
        std::abort();
    }
    ++phase1Checks;
    std::printf("PASS %s\n", msg);
    std::fflush(stdout);
}

static void SendKey(CTextService* tip, ITfContext* ctx, WPARAM vk) {
    BOOL eaten = FALSE;
    CheckP1(SUCCEEDED(tip->_OnTestKeyDownBody(ctx, vk, 0, &eaten)), "OnTestKeyDownBody succeeds");
    CheckP1(SUCCEEDED(tip->_OnKeyDownImpl(ctx, vk, 0, &eaten)), "OnKeyDownImpl succeeds");
}

static void TriggerHandledHostAV() {
    __try {
        RaiseException(EXCEPTION_ACCESS_VIOLATION, 0, 0, nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

int wmain() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    // 1. VMode pure logic & edge cases
    {
        CheckP1(py::IsVMode("v1+2*3"), "IsVMode accepts arithmetic expression");
        auto expr = py::GetVModeCandidates("v1+2*3");
        CheckP1(expr.size() >= 2 && expr[0] == L"7" && expr[1] == L"1+2*3=7",
                "VMode evaluates operator precedence");

        auto decimal = py::GetVModeCandidates("v(1.5+2.25)");
        CheckP1(!decimal.empty() && decimal[0] == L"3.75",
                "VMode trims trailing decimal zeros");

        auto invalid = py::GetVModeCandidates("v(-1)^0.5");
        for (const auto& item : invalid) {
            CheckP1(item.find(L"nan") == std::wstring::npos && item.find(L"inf") == std::wstring::npos,
                    "VMode rejects non-finite NaN/Inf math results");
        }

        auto rmb = py::GetVModeCandidates("v2026");
        CheckP1(!rmb.empty() && rmb[0] == L"贰仟零贰拾陆元整",
                "VMode formats RMB uppercase");

        auto rq = py::GetVModeCandidates("vrq");
        CheckP1(rq.size() >= 4 && rq[1].size() == 10 && rq[1][4] == L'-',
                "VMode generates date candidates");
    }

    // 2. VMode wired end-to-end through CTextService without polluting personal memory
    {
        Fixture f;
        BindSyntheticMemory(f);
        f.tip->_lastCommittedPy = "wo";
        f.tip->_lastCfgCheck = GetTickCount64();

        SendKey(f.tip, f.context, 'V');
        SendKey(f.tip, f.context, '1');
        SendKey(f.tip, f.context, VK_OEM_PLUS); // unshifted '=' acts as '+' in v-mode
        SendKey(f.tip, f.context, '2');
        CheckP1(f.tip->_compose == "v1+2", "VMode keystrokes accumulate expression");
        CheckP1(!f.tip->_candsAll.empty() && f.tip->_candsAll[0] == L"3",
                "VMode candidates surface live in CTextService");
        SendKey(f.tip, f.context, VK_SPACE);
        CheckP1(f.context->doc.text == L"3" && f.tip->_compose.empty(),
                "VMode space commit writes evaluated result");
        CheckP1(f.tip->_lexicon.UserWordCount() == 0 && f.tip->_lexicon.UserBigramCount() == 0 &&
                f.tip->_engine.EntryCount() == 0 && f.tip->_lastCommittedPy.empty(),
                "VMode commit never pollutes personal memory or leaks prior pinyin context");
    }
    {
        Fixture f;
        f.tip->_compose = "v1+";
        f.tip->_UpdateCandidates();
        CheckP1(f.tip->_candsAll.size() == 1 && f.tip->_candsAll[0] == L"1+",
                "Incomplete VMode expression strips v trigger and falls back cleanly");
    }

    // 3. PersonalMemory bigram context rerank + indexed lookup + weak guard + undo
    {
        py::PersonalMemory mem;
        std::vector<winpinyin::Candidate> base(3);
        base[0].text = L"是"; base[0].pinyin = "shi"; base[0].systemIndex = 0;
        base[1].text = L"时"; base[1].pinyin = "shi"; base[1].systemIndex = 1;
        base[2].text = L"诗"; base[2].pinyin = "shi"; base[2].systemIndex = 2;

        // Weak bigram evidence must never override order
        for (int i = 0; i < 30; ++i) mem.LearnBigramWithReceipt("wo", "shi", L"诗", false);
        auto weak = base;
        mem.ApplyExplicitChoice(weak, "wo");
        CheckP1(weak[0].text == L"是", "Weak bigram evidence never overrides base candidate order");

        // Strong bigram in "wo" context vs newer unigram/bigram in "ni" context
        auto rWo = mem.LearnBigramWithReceipt("wo", "shi", L"诗", true);
        mem.LearnWordWithReceipt("shi", L"诗", true);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        mem.LearnBigramWithReceipt("ni", "shi", L"时", true);
        mem.LearnWordWithReceipt("shi", L"时", true);

        auto afterWo = base;
        mem.ApplyExplicitChoice(afterWo, "wo");
        CheckP1(afterWo[0].text == L"诗", "Strong left-context bigram disambiguates 'wo + shi' -> 诗");

        auto afterNi = base;
        mem.ApplyExplicitChoice(afterNi, "ni");
        CheckP1(afterNi[0].text == L"时", "Strong left-context bigram disambiguates 'ni + shi' -> 时");

        auto noContext = base;
        mem.ApplyExplicitChoice(noContext, "");
        CheckP1(noContext[0].text == L"时", "Empty context falls back to newest explicit word choice");

        // Short prefix bigram (already learned via rWo) must never hijack a complete sentence
        std::vector<winpinyin::Candidate> sentence(2);
        sentence[0].text = L"试一下"; sentence[0].pinyin = "shi yi xia"; sentence[0].systemIndex = 0;
        sentence[1].text = L"诗"; sentence[1].pinyin = "shi"; sentence[1].remaining = "yixia"; sentence[1].systemIndex = 1;
        mem.ApplyExplicitChoice(sentence, "wo");
        CheckP1(sentence[0].text == L"试一下", "Prefix bigram never hijacks full-sentence candidate");

        // Undo immediately restores fallback order
        CheckP1(mem.UndoBigramReceipt(rWo), "UndoBigramReceipt succeeds");
        auto afterUndo = base;
        mem.ApplyExplicitChoice(afterUndo, "wo");
        CheckP1(afterUndo[0].text == L"时", "Undoing bigram immediately removes context override");
    }

    // 4. Indexed AddExplicitPhrases matching (full, abbreviated, u/v, non-match)
    {
        py::PersonalMemory mem;
        mem.LearnWordWithReceipt("wo ni hao", L"我你好", true);
        mem.LearnWordWithReceipt("jin tian tian qi", L"今天天气", true);
        mem.LearnWordWithReceipt("lve guo", L"略过", true);

        std::vector<winpinyin::Candidate> c1;
        mem.AddExplicitPhrases("wonihao", c1, 105);
        CheckP1(c1.size() == 1 && c1[0].text == L"我你好", "Indexed lookup matches full multi-word phrase");

        std::vector<winpinyin::Candidate> c2;
        mem.AddExplicitPhrases("jttq", c2, 105);
        CheckP1(c2.size() == 1 && c2[0].text == L"今天天气", "Indexed lookup matches abbreviated phrase");

        std::vector<winpinyin::Candidate> c3;
        mem.AddExplicitPhrases("lueguo", c3, 105);
        CheckP1(c3.size() == 1 && c3[0].text == L"略过", "Indexed lookup preserves lue/lve equivalence");

        std::vector<winpinyin::Candidate> c4;
        mem.AddExplicitPhrases("wohao", c4, 105);
        CheckP1(c4.empty(), "Indexed lookup rejects non-matching reading");
    }

    // 5. End-to-end CTextService bigram commit -> next-input promotion -> undo
    {
        Fixture f;
        BindSyntheticMemory(f);
        f.tip->_compose = "wo";
        f.tip->_candsAll = {L"我"};
        f.tip->_candPy = {"wo"};
        f.tip->_candRemain = {""};
        f.tip->_CommitGlobal(f.context, 0, true);
        CheckP1(f.tip->_lastCommittedPy == "wo", "First commit records _lastCommittedPy");

        f.tip->_compose = "shi";
        f.tip->_candsAll = {L"是", L"诗"};
        f.tip->_candPy = {"shi", "shi"};
        f.tip->_candRemain = {"", ""};
        f.tip->_CommitGlobal(f.context, 1, true);
        CheckP1(f.tip->_lastCommittedPy == "shi", "Second commit records _lastCommittedPy");

        // Verify bigram learned for ("wo", "shi", L"诗") works when returning to "wo" context
        std::vector<winpinyin::Candidate> probe(2);
        probe[0].text = L"是"; probe[0].pinyin = "shi";
        probe[1].text = L"诗"; probe[1].pinyin = "shi";
        f.tip->_lexicon.ApplyExplicitChoice(probe, "wo");
        CheckP1(probe[0].text == L"诗", "CTextService commit populates active bigram rerank");

        // Undo second commit's learning receipts and verify bigram retracts
        f.tip->_RequestLearningUndo(f.tip->_lastUndoToken);
        CheckP1(f.tip->_undoResult == "undone", "Learning undo retracts bigram + word + parse");
        auto probeAfterUndo = std::vector<winpinyin::Candidate>{probe[1], probe[0]}; // reset: 是 at 0? No: put 是 first
        probeAfterUndo[0].text = L"是"; probeAfterUndo[0].pinyin = "shi";
        probeAfterUndo[1].text = L"诗"; probeAfterUndo[1].pinyin = "shi";
        f.tip->_lexicon.ApplyExplicitChoice(probeAfterUndo, "wo");
        CheckP1(probeAfterUndo[0].text == L"是", "Undoing commit restores original order");
    }

    // 6. Isolated release DLL VEH test: host AV must NOT create tip_crash.log
    {
        namespace fs = std::filesystem;
        const auto dir = fs::current_path() / "artifacts" / "phase1-veh-fixture";
        fs::create_directories(dir);
        const auto dllDst = dir / "tip_x64.dll";
        const auto logDst = dir / "tip_crash.log";
        fs::remove(logDst);
        fs::copy_file(fs::current_path() / "artifacts" / "release" / "tip_x64.dll",
                      dllDst, fs::copy_options::overwrite_existing);
        HMODULE mod = LoadLibraryW(dllDst.c_str());
        CheckP1(mod != nullptr, "Loads release tip_x64.dll into isolated fixture");
        TriggerHandledHostAV();
        FreeLibrary(mod);
        CheckP1(!fs::exists(logDst), "Host first-chance AV does not write tip_crash.log");
        fs::remove_all(dir);
    }

    CheckP1(!liveComObjects && g_cRefDll == 0, "All COM and DLL references released cleanly");
    std::printf("PASS %u Phase 1 checks\n", phase1Checks);
    return 0;
}

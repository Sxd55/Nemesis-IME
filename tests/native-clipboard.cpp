// 剪贴板历史回归：纯逻辑（隐私标记、规范化、去重上限、预览、DPAPI 加密存取）与
// TSF 端到端（面板打开/选择/上屏/删除/清空/关闭，不进入学习表）。
// 只使用 artifacts 下的合成历史文件，从不读写系统剪贴板或真实历史文件。
#define wmain PreviousCommitTestMain
#include "tsf-tests-src/native-commit-transactions.cpp"
#undef wmain

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

static unsigned clipChecks = 0;
static void CheckC(bool ok, const char* msg) {
    if (!ok) { std::printf("FAIL %s\n", msg); std::fflush(stdout); std::abort(); }
    ++clipChecks; std::printf("PASS %s\n", msg);
}
static void Press(CTextService* tip, ITfContext* ctx, WPARAM vk) {
    BOOL eaten = FALSE;
    tip->_OnTestKeyDownBody(ctx, vk, 0, &eaten);
    tip->_OnKeyDownImpl(ctx, vk, 0, &eaten);
}
static std::string ReadAll(const std::wstring& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int wmain() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    namespace fs = std::filesystem;
    const fs::path dir = fs::absolute("artifacts/clipboard-tests") / py::memory::UniqueId();
    fs::create_directories(dir);
    const std::wstring path = (dir / L"tip_clipboard.dat").wstring();

    // ---- 纯逻辑 ----
    CheckC(clipboard::PrivacyAllows(false, false, false, 0), "ordinary text is recordable");
    CheckC(!clipboard::PrivacyAllows(true, false, false, 0), "ExcludeClipboardContentFromMonitorProcessing is respected");
    CheckC(!clipboard::PrivacyAllows(false, true, false, 0), "Clipboard Viewer Ignore is respected");
    CheckC(!clipboard::PrivacyAllows(false, false, true, 0), "CanIncludeInClipboardHistory=0 is respected");
    CheckC(clipboard::PrivacyAllows(false, false, true, 1), "CanIncludeInClipboardHistory=1 allows recording");
    std::wstring blank = L" \r\n\t ";
    CheckC(!clipboard::Normalize(blank), "whitespace-only text is not recorded");
    std::wstring padded = L"  你好 world \r\n";
    CheckC(clipboard::Normalize(padded) && padded == L"你好 world", "surrounding whitespace is trimmed");
    std::wstring huge(clipboard::kMaxChars + 1, L'x');
    CheckC(!clipboard::Normalize(huge), "oversized text is not recorded");

    std::vector<clipboard::Entry> entries;
    for (int i = 0; i < 25; ++i) clipboard::Push(entries, L"item" + std::to_wstring(i), i);
    CheckC(entries.size() == clipboard::kMaxEntries && entries[0].text == L"item24" &&
           entries.back().text == L"item5", "history keeps newest 20 entries");
    clipboard::Push(entries, L"item10", 99);
    CheckC(entries.size() == clipboard::kMaxEntries && entries[0].text == L"item10" &&
           std::count_if(entries.begin(), entries.end(), [](const clipboard::Entry& e){ return e.text == L"item10"; }) == 1,
           "re-copied text moves to front without duplication");
    CheckC(clipboard::Preview(L"第一行\r\n\r\n第二行") == L"第一行 第二行", "preview folds line breaks");
    CheckC(clipboard::Preview(std::wstring(30, L'字')) == std::wstring(20, L'字') + L"…", "preview truncates to 20 characters");

    CheckC(clipboard::Save(path, entries), "encrypted history saves");
    const std::string cipher = ReadAll(path);
    const std::wstring secret = L"item10";
    const std::string secretBytes(reinterpret_cast<const char*>(secret.data()), secret.size() * sizeof(wchar_t));
    CheckC(!cipher.empty() && cipher.find(secretBytes) == std::string::npos && cipher.find("MNCLIP") == std::string::npos,
           "history file contains no plaintext");
    std::vector<clipboard::Entry> loaded;
    CheckC(clipboard::Load(path, loaded) && loaded.size() == entries.size() && loaded[0].text == L"item10" &&
           loaded[0].time == 99, "encrypted history round-trips for the same user");
    {
        std::string tampered = cipher; tampered[tampered.size() / 2] ^= 0x5A;
        const std::wstring bad = (dir / L"tampered.dat").wstring();
        std::ofstream(bad, std::ios::binary).write(tampered.data(), (std::streamsize)tampered.size());
        std::vector<clipboard::Entry> none;
        CheckC(!clipboard::Load(bad, none) && none.empty(), "tampered history is rejected");
    }
    std::vector<clipboard::Entry> missing;
    CheckC(clipboard::Load((dir / L"absent.dat").wstring(), missing) && missing.empty(), "missing file is an empty history");
    CheckC(CTextService::_IsClipboardHotkey('V', true, true, false), "Ctrl+Shift+V is the hotkey");
    CheckC(!CTextService::_IsClipboardHotkey('V', true, false, false) && !CTextService::_IsClipboardHotkey('V', false, true, false) &&
           !CTextService::_IsClipboardHotkey('V', true, true, true), "Ctrl+V, Shift+V and Ctrl+Alt+Shift+V are not intercepted");

    // ---- TSF 端到端 ----
    std::vector<clipboard::Entry> seven;
    const wchar_t* texts[] = {L"最近复制", L"第一行\r\n第二行", L"third", L"四", L"五", L"六", L"第七条",
        L"条目8", L"条目9", L"条目10", L"条目11", L"条目12"};
    for (int i = 11; i >= 0; --i) clipboard::Push(seven, texts[i], 100 + i);
    CheckC(clipboard::Save(path, seven), "synthetic twelve-entry history prepared");
    {
        Fixture f;
        BindSyntheticMemory(f);
        f.tip->_lastCfgCheck = GetTickCount64();
        f.tip->_clipboardPathOverride = path;
        CheckC(f.tip->_OpenClipboardPanel(f.context) && f.tip->_clip.size() == 12 && f.tip->_clipSel == 0,
               "panel opens with every stored entry");
        Press(f.tip, f.context, VK_DOWN);
        CheckC(f.tip->_clipSel == 1, "Down moves selection");
        Press(f.tip, f.context, VK_NEXT);
        CheckC(f.tip->_clipSel == py::kCandPerPage, "PageDown moves to next page");
        Press(f.tip, f.context, VK_PRIOR);
        CheckC(f.tip->_clipSel == 0, "PageUp returns to first page");
        Press(f.tip, f.context, '2');
        CheckC(f.context->doc.text == L"第一行\r\n第二行" && f.tip->_clip.empty(),
               "digit commits the full multi-line text and closes the panel");
        CheckC(f.tip->_lexicon.UserWordCount() == 0 && f.tip->_lexicon.UserBigramCount() == 0 &&
               f.tip->_engine.EntryCount() == 0 && f.tip->_lastCommittedPy.empty(),
               "clipboard commit never enters personal learning");
    }
    {
        Fixture f;
        BindSyntheticMemory(f);
        f.tip->_lastCfgCheck = GetTickCount64();
        f.tip->_clipboardPathOverride = path;
        CheckC(f.tip->_OpenClipboardPanel(f.context), "panel reopens");
        Press(f.tip, f.context, VK_DOWN);
        Press(f.tip, f.context, VK_DELETE);
        std::vector<clipboard::Entry> after;
        CheckC(f.tip->_clip.size() == 11 && clipboard::Load(path, after) && after.size() == 11 &&
               std::none_of(after.begin(), after.end(), [](const clipboard::Entry& e){ return e.text == L"第一行\r\n第二行"; }),
               "Delete removes the selected entry from panel and encrypted file");
        Press(f.tip, f.context, VK_ESCAPE);
        CheckC(f.tip->_clip.empty() && f.context->doc.text.empty(), "Escape closes without committing");
        CheckC(f.tip->_OpenClipboardPanel(f.context), "panel opens again");
        Press(f.tip, f.context, 'N');
        CheckC(f.tip->_clip.empty() && f.tip->_compose == "n", "other keys close the panel and type normally");
        Press(f.tip, f.context, VK_ESCAPE);
        CheckC(f.tip->_OpenClipboardPanel(f.context), "panel opens for space commit");
        Press(f.tip, f.context, VK_SPACE);
        CheckC(f.context->doc.text == L"最近复制" && f.tip->_clip.empty(), "Space commits the selected entry");
        // 真实热键路径：Ctrl+Shift+V 经两个按键入口打开/关闭面板
        CommitTestCtrlDown = true; CommitTestShiftDown = true;
        BOOL eaten = FALSE;
        f.tip->_OnTestKeyDownBody(f.context, 'V', 0, &eaten);
        const bool testEaten = eaten == TRUE;
        eaten = FALSE;
        f.tip->_OnKeyDownImpl(f.context, 'V', 0, &eaten);
        CheckC(testEaten && eaten && f.tip->_clip.size() == 11, "Ctrl+Shift+V opens the panel through both key paths");
        eaten = FALSE;
        f.tip->_OnKeyDownImpl(f.context, 'V', 0, &eaten);
        CheckC(eaten && f.tip->_clip.empty(), "pressing Ctrl+Shift+V again closes the panel");
        eaten = FALSE; CommitTestShiftDown = false;
        f.tip->_OnTestKeyDownBody(f.context, 'V', 0, &eaten);
        CheckC(!eaten && f.tip->_clip.empty(), "plain Ctrl+V is passed to the application");
        CommitTestCtrlDown = false;
    }
    {
        Fixture f;
        BindSyntheticMemory(f);
        f.tip->_lastCfgCheck = GetTickCount64();
        f.tip->_clipboardPathOverride = path;
        CheckC(f.tip->_OpenClipboardPanel(f.context), "panel opens for clearing");
        CommitTestShiftDown = true;
        Press(f.tip, f.context, VK_DELETE);
        CommitTestShiftDown = false;
        CheckC(!fs::exists(path), "Shift+Delete clears all history and removes the file");
        CheckC(f.tip->_clipEmpty && f.tip->_clip.size() == 1, "after clearing the panel shows a non-committable placeholder");
        Press(f.tip, f.context, VK_SPACE);
        CheckC(f.context->doc.text.empty() && f.tip->_clip.empty(), "placeholder never commits text");
        CommitTestCtrlDown = true; CommitTestShiftDown = true;
        BOOL eaten = FALSE;
        f.tip->_OnTestKeyDownBody(f.context, 'V', 0, &eaten);
        const bool testEaten = eaten == TRUE;
        eaten = FALSE;
        f.tip->_OnKeyDownImpl(f.context, 'V', 0, &eaten);
        CommitTestCtrlDown = false; CommitTestShiftDown = false;
        CheckC(testEaten && eaten && f.tip->_clipEmpty, "Ctrl+Shift+V has top priority even with empty history");
        Press(f.tip, f.context, VK_ESCAPE);
        CheckC(f.tip->_clip.empty(), "Escape closes the empty panel");
        // 失焦（如切到截图工具或其他窗口）必须清理剪贴板面板状态，不能残留僵尸状态
        CheckC(f.tip->_OpenClipboardPanel(f.context) && !f.tip->_clip.empty(), "panel reopens before focus loss");
        f.tip->OnSetFocus(FALSE);
        CheckC(f.tip->_clip.empty() && !f.tip->_clipEmpty, "focus loss cleanly closes clipboard panel");
    }
    {
        // 组合中呼出：Esc 恢复拼音候选；上屏时以剪贴板文本替换组合串
        std::vector<clipboard::Entry> two;
        clipboard::Push(two, L"第二条", 1);
        clipboard::Push(two, L"剪贴内容", 2);
        CheckC(clipboard::Save(path, two), "two-entry history prepared");
        Fixture f;
        BindSyntheticMemory(f);
        f.tip->_lastCfgCheck = GetTickCount64();
        f.tip->_clipboardPathOverride = path;
        Press(f.tip, f.context, 'N'); Press(f.tip, f.context, 'I');
        CheckC(f.tip->_compose == "ni", "composition in progress");
        CommitTestCtrlDown = true; CommitTestShiftDown = true;
        Press(f.tip, f.context, 'V');
        CommitTestCtrlDown = false; CommitTestShiftDown = false;
        CheckC(f.tip->_clip.size() == 2 && f.tip->_compose == "ni", "hotkey opens panel during composition without losing input");
        Press(f.tip, f.context, VK_ESCAPE);
        CheckC(f.tip->_clip.empty() && f.tip->_compose == "ni" && !f.tip->_candsAll.empty(), "Escape returns to the pinyin candidates");
        CommitTestCtrlDown = true; CommitTestShiftDown = true;
        Press(f.tip, f.context, 'V');
        CommitTestCtrlDown = false; CommitTestShiftDown = false;
        Press(f.tip, f.context, '1');
        CheckC(f.context->doc.text == L"剪贴内容" && f.tip->_compose.empty() && f.tip->_clip.empty(),
               "picking during composition replaces the composition with clipboard text");
        CheckC(f.tip->_lexicon.UserWordCount() == 0 && f.tip->_engine.EntryCount() == 0, "no learning from clipboard replacement");
    }
    fs::remove_all(dir);
    CheckC(!liveComObjects && g_cRefDll == 0, "All COM and DLL references released cleanly");
    std::printf("PASS %u clipboard checks\n", clipChecks);
    return 0;
}

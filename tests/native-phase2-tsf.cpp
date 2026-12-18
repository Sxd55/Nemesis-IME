// 阶段二 TSF 端到端：组合中 Shift+字母保留大写、中英混输候选上屏、Enter 原样上屏、
// Shift 组合键不触发中英切换、VMode 进制换算经 CTextService 上屏。仅合成文档与合成记忆。
#define wmain PreviousCommitTestMain
#include "tsf-tests-src/native-commit-transactions.cpp"
#undef wmain

#include <cstdio>
#include <string>

static unsigned phase2Checks = 0;
static void CheckP2(bool ok, const char* msg) {
    if (!ok) { std::printf("FAIL %s\n", msg); std::fflush(stdout); std::abort(); }
    ++phase2Checks; std::printf("PASS %s\n", msg);
}
static void SetShift(bool down) {
    // 使用测试夹具既有的 GetKeyState 钩子（commit-isolated-ipc.h），不改动真实线程键盘状态
    CommitTestShiftDown = down;
    CheckP2(((GetKeyState(VK_SHIFT) & 0x8000) != 0) == down, "GetKeyState observes synthetic Shift");
}
static void SendKey(CTextService* tip, ITfContext* ctx, WPARAM vk) {
    BOOL eaten = FALSE;
    CheckP2(SUCCEEDED(tip->_OnTestKeyDownBody(ctx, vk, 0, &eaten)), "OnTestKeyDownBody succeeds");
    CheckP2(SUCCEEDED(tip->_OnKeyDownImpl(ctx, vk, 0, &eaten)) && eaten, "OnKeyDownImpl consumes key");
}
static void Type(CTextService* tip, ITfContext* ctx, const char* letters) {
    for (const char* p = letters; *p; ++p) SendKey(tip, ctx, (WPARAM)(*p >= 'a' ? *p - 'a' + 'A' : *p));
}

int wmain() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    SetShift(false);
    {
        Fixture f;
        BindSyntheticMemory(f);
        f.tip->_lastCfgCheck = GetTickCount64();
        Type(f.tip, f.context, "dakai");
        SetShift(true);
        Type(f.tip, f.context, "vsc");
        std::printf("DIAG compose=%s shiftState=0x%04X combo=%d en=%d\n", f.tip->_compose.c_str(),
            (unsigned)(GetKeyState(VK_SHIFT) & 0xFFFF), f.tip->_shiftComboPending ? 1 : 0, f.tip->_enMode ? 1 : 0);
        CheckP2(f.tip->_compose == "dakaiVSC", "Shift-held letters are uppercase");
        CheckP2(f.tip->_shiftComboPending && !f.tip->_enMode, "Shift+letter is a combo and never a mode toggle");
        SetShift(false);
        Type(f.tip, f.context, "ode");
        CheckP2(f.tip->_compose == "dakaiVSCode", "Shift-held letters keep uppercase inside composition");
        CheckP2(!f.tip->_candsAll.empty() && f.tip->_candsAll[0] == L"打开VSCode", "mixed candidate surfaces first");
        SendKey(f.tip, f.context, VK_SPACE);
        CheckP2(f.context->doc.text == L"打开VSCode" && f.tip->_compose.empty(), "space commits mixed Chinese-English text");
    }
    {
        Fixture f;
        BindSyntheticMemory(f);
        f.tip->_lastCfgCheck = GetTickCount64();
        Type(f.tip, f.context, "yong");
        SetShift(true); Type(f.tip, f.context, "g"); SetShift(false);
        Type(f.tip, f.context, "it");
        CheckP2(f.tip->_compose == "yongGit", "single capital starts an English segment");
        SendKey(f.tip, f.context, VK_RETURN);
        CheckP2(f.context->doc.text == L"yongGit" && f.tip->_compose.empty(), "Enter commits raw composition with original case");
    }
    {
        Fixture f;
        BindSyntheticMemory(f);
        f.tip->_lastCfgCheck = GetTickCount64();
        SetShift(true); SendKey(f.tip, f.context, 'N'); SetShift(false);
        CheckP2(f.tip->_compose == "n", "first letter still enters pinyin lowercase (existing behavior)");
        SendKey(f.tip, f.context, VK_ESCAPE);
        CheckP2(f.tip->_compose.empty(), "Escape clears composition");
    }
    {
        Fixture f;
        BindSyntheticMemory(f);
        f.tip->_lastCfgCheck = GetTickCount64();
        SendKey(f.tip, f.context, 'V');
        SendKey(f.tip, f.context, '0');
        Type(f.tip, f.context, "xff");
        CheckP2(f.tip->_compose == "v0xff", "VMode accepts hex keystrokes");
        CheckP2(!f.tip->_candsAll.empty() && f.tip->_candsAll[0] == L"255", "VMode hex conversion surfaces in CTextService");
        SendKey(f.tip, f.context, VK_SPACE);
        CheckP2(f.context->doc.text == L"255" && f.tip->_compose.empty(), "VMode hex result commits");
        CheckP2(f.tip->_lexicon.UserWordCount() == 0 && f.tip->_lastCommittedPy.empty(), "VMode commit does not learn");
    }
    SetShift(false);
    CheckP2(!liveComObjects && g_cRefDll == 0, "All COM and DLL references released cleanly");
    std::printf("PASS %u Phase 2 TSF checks\n", phase2Checks);
    return 0;
}

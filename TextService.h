// TextService.h - TIP 主体 与 编辑会话 声明
#pragma once

#include "Globals.h"
#include "WindowsPinyin.h"
#include "PersonalMemory.h"
#include "CandidateWindow.h"
#include "shortcut-keys.h"

#include <string>
#include <algorithm>
#include <vector>
#include <unordered_set>

class InputModeIndicator;

// 文本服务（TIP）主体：
//   ITfTextInputProcessorEx : 激活/停用
//   ITfKeyEventSink         : 键盘事件
// 本轮：全拼输入 -> 拼音引擎 -> 候选窗 -> 空格/数字上屏
class CTextService : public ITfTextInputProcessorEx,
                     public ITfKeyEventSink,
                     public ITfCompositionSink
{
public:
    CTextService();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj);
    STDMETHODIMP_(ULONG) AddRef();
    STDMETHODIMP_(ULONG) Release();

    // ITfTextInputProcessor
    STDMETHODIMP Activate(ITfThreadMgr* ptim, TfClientId tid);
    STDMETHODIMP Deactivate();

    // ITfTextInputProcessorEx
    STDMETHODIMP ActivateEx(ITfThreadMgr* ptim, TfClientId tid, DWORD dwFlags);

    // ITfKeyEventSink
    STDMETHODIMP OnSetFocus(BOOL fForeground);
    STDMETHODIMP OnTestKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten);
    STDMETHODIMP OnKeyDown(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten);
    HRESULT _OnKeyDownImpl(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten);
    HRESULT _OnTestKeyDownBody(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten);
    STDMETHODIMP OnTestKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten);
    STDMETHODIMP OnKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten);
    STDMETHODIMP OnPreservedKey(ITfContext* pic, REFGUID rguid, BOOL* pfEaten);

    // ITfCompositionSink（对齐微软拼音内联组合串）
    STDMETHODIMP OnCompositionTerminated(TfEditCookie ecWrite, ITfComposition* pComposition);

private:
    friend class CCompositionSession;
    friend class CTextExtSession;
    friend class CCommitSession;
    friend class CLearningUndoSession;
    friend class CSmartPunctuationSession;
    friend class CPairedBackspaceSession;
    friend class CLearningEditObserver;
    friend class CRollbackIntentSession;

    ~CTextService();

    // 组合串（纯 a-z）
    void _UpdateCandidates();
    void _ShowLexFailedNotice(ITfContext* pic);   // 直通模式提示（候选窗首行「词库未加载」）
    void _ShowCandidatesWindow(ITfContext* pic, const TfEditCookie* existingCookie = nullptr);
    void _HideCandidatesWindow();
    void _ShowAssocWindow(ITfContext* pic);        // 联想：上屏后给下一词候选（默认关闭，tip_config.ini 可开）
    void _ClearAssoc();
    // 剪贴板历史（Ctrl+Shift+V 呼出；宿主进程负责记录，TIP 只读取/删除）
    static bool _IsClipboardHotkey(WPARAM vk, bool ctrl, bool shift, bool alt);
    bool _ClipboardWantsKey(WPARAM vk) const;
    bool _HandleClipboardKey(ITfContext* pic, WPARAM vk);
    bool _OpenClipboardPanel(ITfContext* pic);
    void _CloseClipboardPanel(ITfContext* pic = nullptr);
    void _ShowClipboardWindow(ITfContext* pic);
    void _CommitClipboard(ITfContext* pic, int index, bool fromMouse);
    std::wstring _ClipboardPath() const;
    void _TryShiftToggle(ITfContext* pic, const char* phase, WPARAM vk);   // Shift 短按 -> 中英切换
    bool _SetInputMode(bool english, ITfContext* context);
    void _InitInputModeIndicator();
    void _RemoveInputModeIndicator();
    void _KeyLog(const char* phase, WPARAM vk);            // 按键全量日志（tip_config.ini: keylog=1）
    void _ShiftNote(WPARAM vk);                            // Shift/组合键记账（OnTestKeyDown 与 OnKeyDown 双入口）
    void _NoteTestPath();                                  // 宿主是否走 OnTest* 回调（每进程只记一次）
    bool _DllFileNewerThanImage();                         // 版本自检：安装目录 DLL 比本进程映像新？
    void _ResetComposition();
    void _RetryLexiconLoad();
    void _UpdateComposition(ITfContext* pic, bool caretOnly = false);
    void _SyncCompositionCaret(ITfContext* pic);
    bool _EndComposition(ITfContext* pic, const std::wstring& text, int cursorOffset = 0); // true only after SetText succeeded
    void _CancelComposition(ITfContext* pic);             // 取消并清空组合串
    void _CommitGlobal(ITfContext* pic, int globalIdx, bool explicitSel, bool fromMouse = false);
    void _OnCandidatePicked(int pageIdx);                  // 候选窗被鼠标点选（页内下标）
    bool _CommitText(ITfContext* pic, const std::wstring& text, int cursorOffset = 0);
    bool _HandleSmartPunctuation(ITfContext* pic, WPARAM key, bool shift);
    bool _HandlePairedBackspace(ITfContext* pic, bool write);
    bool _IsFocusedContext(ITfContext* pic) const;
    bool _PrepareInputContext(ITfContext* pic);
    void _RememberShownContext(ITfContext* pic);
    void _FlushLearning(bool startNewWork = true);
    void _JoinLearningIo();
    void _QueueMemoryReload();
    bool _RefreshLearningBlocklist();
    void _ClearCommitReceipt();
    struct CommitSnapshot;
    bool _CanUndoLearning() const;
    void _RequestLearningUndo(unsigned long token, bool verifiedDocumentRollback = false);
    void _LearningUndoCompleted(ITfContext* context, TfEditCookie ec, unsigned long token, const char* result, bool invalidate);
    void _StopAutomaticRollback();
    void _TrackAutomaticRollback(ITfContext* context, TfEditCookie ec, const CommitSnapshot& snapshot, ITfRange* range);
    void _ObserveRollbackKey(ITfContext* context, WPARAM key, LPARAM flags);
    void _OnObservedTextEdit(ITfContext* context, TfEditCookie ec, ITfEditRecord* record);
    void _ReleaseCompositionReference();
    struct CommitSnapshot {
        std::wstring text;
        std::string pinyin;
        std::string remaining;
        std::string input;
        bool explicitSelection = false;
        bool association = false;
        bool fromMouse = false;
        ITfRange* selectionAnchor = nullptr; // borrowed until session construction
        ULONGLONG epoch = 0;
        ULONGLONG id = 0;
        bool automaticRollback = true;
        bool restoreKnown = false;
        ULONGLONG restoreHash = 0;
        ULONG restoreLength = 0;
    };
    void _RequestCandidateCommit(ITfContext* pic, CommitSnapshot snapshot, bool fromMouse);
    void _AfterCandidateCommit(ITfContext* pic, TfEditCookie ec, const CommitSnapshot& snapshot, bool mayLearn, ITfRange* range);
    BOOL _QueryCaretRect(ITfContext* pic, RECT* prc);      // 主路径：ITfContextView::GetTextExt
    void _CaretRectFallback(ITfContext* pic, RECT* prc);   // 兜底：GetGUIThreadInfo / GetScreenExt
    void _ResolveCaretRect(ITfContext* pic, const TfEditCookie* existingCookie, RECT* prc);
    int  _PageCount() const;
    void _FlipPage(int delta);
    std::vector<std::wstring> _PageItems() const;

    LONG _cRef;
    ITfThreadMgr* _pTIM;
    TfClientId _tid;
    ITfComposition* _pComposition = nullptr;               // TSF 内联组合串对象
    ITfContext* _compositionContext = nullptr;
    std::string _publishedCompose;
    std::wstring _publishedComposeDisplay;
    ITfDocumentMgr* _pSavedDocMgr = nullptr;               // 菜单弹出前保护的当前文档管理器句柄
    ITfContext* _shownContext = nullptr;
    ITfRange* _shownAnchor = nullptr;
    RECT _lastCaretRect = { 0, 0, 0, 0 };                  // 当前焦点上下文最近一次有效插入符矩形（防瞬时 TS_E_NOLAYOUT/{0,0} 跳位）
    const void* _lastCaretContextKey = nullptr;            // 仅作非持有 COM 身份比对，绝不解引用
    bool _hasLastCaret = false;
    ULONGLONG _stateEpoch = 1;
    ULONGLONG _nextCommitId = 0;
    ULONGLONG _pendingCommitId = 0;
    // Memory undo never edits document text. Native Undo/Backspace remains with
    // the app; an observed, verified rollback may retract this commit's receipts.
    ITfContext* _lastCommitContext = nullptr;
    ITfRange* _lastCommitRange = nullptr;
    ULONGLONG _lastCommitId = 0;
    enum class LearningReceiptKind { Parse, Word, Bigram };
    struct LearningReceipt {
        LearningReceiptKind kind;
        py::memory::Receipt receipt;
    };
    std::vector<LearningReceipt> _lastLearningReceipts;
    unsigned long _nextUndoToken = 0;
    unsigned long _lastUndoToken = 0;
    unsigned long _pendingUndoToken = 0;
    std::string _undoResult;
    ITfSource* _learningEditSource = nullptr;
    IUnknown* _learningEditObserver = nullptr;
    DWORD _learningEditCookie = TF_INVALID_COOKIE;
    ITfRange* _autoRollbackRange = nullptr;
    unsigned long _autoRollbackToken = 0;
    ULONGLONG _autoRollbackTick = 0, _autoRollbackArmedTick = 0;
    ULONGLONG _autoRollbackHash = 0, _autoRollbackPrefixHash = 0, _autoRollbackRestoreHash = 0;
    ULONG _autoRollbackLength = 0, _autoRollbackRestoreLength = 0;
    unsigned _autoRollbackIntent = 0; // 1: actual Backspace deletion; 2: verified Ctrl+Z restoration.
    bool _autoRollbackRestoreKnown = false, _autoRollbackVerified = false;
    bool _stepLearningAllowed = true;
    bool _stepExplicitSelection = false;
    unsigned _stepSegments = 0;
    bool _memoryReloadPending = false;
    bool _learningStorageReady = true; // Activate replaces this with actual Load result.
    bool _learningBlocklistReady = true;
    std::unordered_set<std::string> _learningBlockedText;
    struct MemoryIoState;
    MemoryIoState* _memoryIo = nullptr; // worker owns Store copies only, never this/COM.
    ULONGLONG _memoryReloadEpoch = 1;

    std::string _compose;                  // 已键入的字母
    size_t _composeCursor = std::string::npos; // Raw ASCII boundary; npos means input end.
    size_t _ComposeCaret() const { return (std::min)(_composeCursor, _compose.size()); }
    std::string _learnPath;                // tip_windows_readings.tsv 路径（用户词学习落盘）
    std::string _userWordsPath;            // tip_windows_words.tsv 路径（用户自造词与记忆词库）
    std::string _userBigramsPath;          // tip_windows_context.tsv 路径（动态用户二元搭配库）
    std::wstring _dllDir;                  // DLL 所在安装目录（如 C:\Program Files\NemesisIME\）
    std::wstring _dataDir;                 // 可写用户数据目录（安装目录只读时落盘至 %LOCALAPPDATA%\MMfreeIME\；隔离测试目录保持原地）
    ULONGLONG _lastLearnSave = 0;          // 学习表上次合并回写时刻（节流用）
    ULONGLONG _lastUserWordsSave = 0;      // 用户词库上次合并回写时刻（节流用）
    ULONGLONG _lastUserBigramsSave = 0;    // 用户二元库上次合并回写时刻（节流用）
    std::wstring _stepCommittedText;       // 分步/组合打字累计汉字
    std::string _stepCommittedPy;          // 分步/组合打字累计拼音
    std::string _lastCommittedPy;          // 最近一次上屏词的拼音（用于二元上下文转移）
    bool _lexFailed;                       // 词库加载失败 -> 直通模式（只放行按键、不出候选）
    std::vector<std::wstring> _assoc;      // 联想候选（上屏后按二元表算，最多 3 个）
    bool _assocEnabled = false;            // 联想开关（tip_config.ini: assoc=1 才开；默认关闭）
    std::vector<std::wstring> _clip;       // 剪贴板面板完整文本（非空即面板打开）
    int _clipSel = 0;                      // 剪贴板面板当前选中（全局下标）
    bool _clipEmpty = false;               // 面板只显示“暂无记录”占位（不可上屏）
    std::wstring _clipboardPathOverride;   // 测试用：覆盖历史文件路径，避免读取真实历史
    bool _keyLog = false;                  // 按键全量日志开关（tip_config.ini: keylog=1 才开；默认关闭）
    bool _enMode = false;                  // 中英模式（Shift 短按切换；英文模式全键放行）
    InputModeIndicator* _inputModeIndicator = nullptr;
    ShortcutKeys _shortcutKeys;
    bool _shiftHold = false;               // Shift 按下中（短按判定）
    bool _shiftDirty = false;              // Shift 按住期间按过其它键/鼠标 -> 不算短按
    bool _shiftComboPending = false;       // 物理 Shift 按住时按过别的键 -> 本次抬起不算短按
    ULONGLONG _shiftDownTick = 0;          // Shift 物理按下时刻（用于严格短按判定：40ms~450ms）
    bool _shiftDownSeen = false;           // 该宿主是否投递过 Shift KeyDown（宿主分类用）
    bool _shiftNoDownLogged = false;       // "[host] shift-keydown=no" 每进程只记一次
    bool _testKeySeen = false;             // 宿主是否调过 OnTestKeyDown/OnTestKeyUp（新版记事本=不调）
    bool _staleImage = false;              // 版本自检：本进程映像比安装目录文件旧（等宿主重启）
    bool _staleNoticeShown = false;        // 该提示每进程只弹一次
    ULONGLONG _lastStaleCheck = 0;         // 运行期复检节流（宿主使用中被换文件的场景）
    ULONGLONG _lastShiftToggle = 0;        // 上次实际切换时刻（去抖：300ms 内不连切）
    ULONGLONG _lastOtherKey = 0;           // 最近一次非 Shift 按键按下时刻（KeyUp-only 路径判 dirty）
    bool _quote1Open = false;              // 单引号成对状态（‘ ’）
    bool _quote2Open = false;              // 双引号成对状态（“ ”）
    bool _smartPunct = true;               // 智能成对标点与光标置中（默认开启）
    FILETIME _lastCfgTime = { 0, 0 };      // tip_config.ini 修改时间（热重载用）
    ULONGLONG _lastCfgCheck = 0;           // 热重载检测节流
    void _CheckConfigReload();             // 检测并自动热重载配置
    std::vector<std::wstring> _candsAll;   // 全部候选（可分页）
    std::vector<std::string> _candPy;      // 对应拼音串（学习用；前缀候选=其消费的那段）
    std::vector<std::string> _candRemain;  // 前缀候选的剩余拼音（非空=分步选择：只上屏该段，剩余继续打）
    int _page;                             // 当前页（0 起）
    int _sel;                              // 页内高亮下标

    winpinyin::Converter _windows{&g_cRefDll};
    py::ReadingMemory _engine; // Compatibility receipts only; never a decoder.
    py::PersonalMemory _lexicon; // Personal choices only; no base lexicon.
    py::CandidateWindow _candWin;
};

// 编辑会话：往焦点上下文写文本
class CEditSession : public ITfEditSession
{
public:
    CEditSession(ITfContext* pContext, const std::wstring& text);

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj);
    STDMETHODIMP_(ULONG) AddRef();
    STDMETHODIMP_(ULONG) Release();

    // ITfEditSession
    STDMETHODIMP DoEditSession(TfEditCookie ec);

private:
    HRESULT _DoEditSessionBody(TfEditCookie ec);
    ~CEditSession();

    LONG _cRef;
    ITfContext* _pContext;
    std::wstring _text;
};

// 取屏幕矩形用的编辑会话（读事务）：ITfContextView::GetTextExt 只能在 edit session 里调
class CTextExtSession : public ITfEditSession
{
public:
    CTextExtSession(CTextService* pService, ITfContext* pContext, RECT* pOut, BOOL* pOk);

    STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj);
    STDMETHODIMP_(ULONG) AddRef();
    STDMETHODIMP_(ULONG) Release();
    STDMETHODIMP DoEditSession(TfEditCookie ec);

private:
    HRESULT _DoEditSessionBody(TfEditCookie ec);
    ~CTextExtSession();

    LONG _cRef;
    CTextService* _pService;
    ITfContext* _pContext;
    RECT* _pOut;
    BOOL* _pOk;
};

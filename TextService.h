// TextService.h - TIP 主体 与 编辑会话 声明
#pragma once

#include "Globals.h"
#include "PinyinEngine.h"
#include "Lexicon.h"
#include "CandidateWindow.h"

#include <string>
#include <vector>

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
    HRESULT _OnTestKeyDownBody(WPARAM wParam, BOOL* pfEaten);
    STDMETHODIMP OnTestKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten);
    STDMETHODIMP OnKeyUp(ITfContext* pic, WPARAM wParam, LPARAM lParam, BOOL* pfEaten);
    STDMETHODIMP OnPreservedKey(ITfContext* pic, REFGUID rguid, BOOL* pfEaten);

    // ITfCompositionSink（对齐微软拼音内联组合串）
    STDMETHODIMP OnCompositionTerminated(TfEditCookie ecWrite, ITfComposition* pComposition);

private:
    friend class CCompositionSession;
    friend class CTextExtSession;

    ~CTextService();

    // 组合串（纯 a-z）
    void _UpdateCandidates();
    void _ShowLexFailedNotice(ITfContext* pic);   // 直通模式提示（候选窗首行「词库未加载」）
    void _ShowCandidatesWindow(ITfContext* pic);
    void _HideCandidatesWindow();
    void _ShowAssocWindow(ITfContext* pic);        // 联想：上屏后给下一词候选（默认关闭，tip_config.ini 可开）
    void _ClearAssoc();
    void _TryShiftToggle(ITfContext* pic, const char* phase, WPARAM vk);   // Shift 短按 -> 中英切换
    void _KeyLog(const char* phase, WPARAM vk);            // 按键全量日志（tip_config.ini: keylog=1）
    void _ShiftNote(WPARAM vk);                            // Shift/组合键记账（OnTestKeyDown 与 OnKeyDown 双入口）
    void _NoteTestPath();                                  // 宿主是否走 OnTest* 回调（每进程只记一次）
    bool _DllFileNewerThanImage();                         // 版本自检：安装目录 DLL 比本进程映像新？
    void _ResetComposition();
    void _RetryLexiconLoad();
    void _UpdateComposition(ITfContext* pic);              // 光标处内联显示/更新拼音（微软拼音标准）
    void _EndComposition(ITfContext* pic, const std::wstring& text, int cursorOffset = 0); // 汉字替换组合串并完成上屏
    void _CancelComposition(ITfContext* pic);             // 取消并清空组合串
    void _CommitGlobal(ITfContext* pic, int globalIdx, bool explicitSel);
    void _OnCandidatePicked(int pageIdx);                  // 候选窗被鼠标点选（页内下标）
    void _CommitText(ITfContext* pic, const std::wstring& text, int cursorOffset = 0);
    BOOL _QueryCaretRect(ITfContext* pic, RECT* prc);      // 主路径：ITfContextView::GetTextExt
    void _CaretRectFallback(RECT* prc);                    // 兜底：GetGUIThreadInfo
    int  _PageCount() const;
    void _FlipPage(int delta);
    std::vector<std::wstring> _PageItems() const;

    LONG _cRef;
    ITfThreadMgr* _pTIM;
    TfClientId _tid;
    ITfComposition* _pComposition = nullptr;               // TSF 内联组合串对象
    ITfDocumentMgr* _pSavedDocMgr = nullptr;               // 菜单弹出前保护的当前文档管理器句柄

    std::string _compose;                  // 已键入的字母
    std::string _learnPath;                // tip_learn.tsv 路径（用户词学习落盘）
    std::string _userWordsPath;            // tip_user_words.tsv 路径（用户自造词与记忆词库）
    std::string _userBigramsPath;          // tip_user_bigrams.tsv 路径（动态用户二元搭配库）
    std::wstring _dllDir;                  // DLL 所在目录（tip_csc.log 等落盘位置）
    ULONGLONG _lastLearnSave = 0;          // 学习表上次合并回写时刻（节流用）
    ULONGLONG _lastUserWordsSave = 0;      // 用户词库上次合并回写时刻（节流用）
    ULONGLONG _lastUserBigramsSave = 0;    // 用户二元库上次合并回写时刻（节流用）
    std::wstring _stepCommittedText;       // 分步/组合打字累计汉字
    std::string _stepCommittedPy;          // 分步/组合打字累计拼音
    std::string _lastCommittedPy;          // 最近一次上屏词的拼音（用于二元上下文转移）
    bool _lexFailed;                       // 词库加载失败 -> 直通模式（只放行按键、不出候选）
    std::vector<std::wstring> _assoc;      // 联想候选（上屏后按二元表算，最多 3 个）
    bool _assocEnabled = false;            // 联想开关（tip_config.ini: assoc=1 才开；默认关闭）
    bool _keyLog = false;                  // 按键全量日志开关（tip_config.ini: keylog=1 才开；默认关闭）
    bool _enMode = false;                  // 中英模式（Shift 短按切换；英文模式全键放行）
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

    py::Engine _engine;
    py::Lexicon _lexicon;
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

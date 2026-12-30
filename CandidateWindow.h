// CandidateWindow.h - 候选窗（WS_POPUP + GDI 双缓冲，不抢焦点）：多主题 + 全动效 + 分页 + 屏幕夹取 + 横竖排 + 字号自由缩放
#pragma once

#include <windows.h>
#include <functional>
#include <string>
#include <vector>

namespace py {

// 分页项数：唯一真源，支持从 tip_config.ini 配置（5 / 7 / 9 项自适应，默认 7）
__declspec(selectany) int kCandPerPage = 7;

inline void SetCandPerPage(int n) {
    if (n >= 3 && n <= 9) kCandPerPage = n;
}

// 主题模式：支持跟随系统（Auto）、浅色（Light）、深色（Dark）
enum class ThemeMode {
    Auto = 0,
    Light = 1,
    Dark = 2
};

__declspec(selectany) ThemeMode g_themeMode = ThemeMode::Auto;
inline void SetThemeMode(ThemeMode m) { g_themeMode = m; }

// 主题风格与动效全套预设（一套预设 = 风格化UI + 风格化专属动态效果，无需拆分）
// 编号与网页预设 id 一一对应（网页显示为 1–14，内部 id 为 0–13）
enum class UIStyle {
    Holo = 0,          // 0 → 显示 1. 琉璃幻彩 (WebUI)
    Raycast = 1,       // 1 → 显示 2. 极简磁吸
    Monet = 2,         // 2 → 显示 3. 莫奈睡莲 (WebUI)
    Glitch = 3,        // 3 → 显示 4. 故障艺术 (WebUI)
    Flow = 4,          // 4 → 显示 5. 生成式·流场 (WebUI)
    Fluent = 5,        // 5 → 显示 6. 现代原生
    LiquidGlass = 6,   // 6 → 显示 7. 苹果玻璃
    NeoBrutalism = 7,  // 7 → 显示 8. 新野兽派
    RetroCRT = 8,      // 8 → 显示 9. 赛博终端
    Nebula = 9,        // 9 → 显示 10. 生成式·粒子星云 (WebUI)
    GenPulse = 10,     // 10 → 显示 11. 生成式·分形脉冲 (WebUI)
    GenClassic = 11,   // 11 → 显示 12. 生成式·经典 (WebUI)
    Paper = 12,       // 新设计：纸白
    Ink = 13,         // 新设计：墨色
    // 以下为已删除的旧风格，仅为兼容旧绘制代码保留，不出现在菜单中
    Muji = 18,         // 已删除：旧原生绘制兼容值，避开正式网页预设
    BorderBeam = 14,
    Linear = 15,
    Spotlight = 16,
    MicroSlats = 26,
    LiquidOptics = 27,
    EInk = 28,         // 28 → 电子墨水屏（WebUI）
    Swiss = 29,        // 29 → 瑞士网格（WebUI）
    MfNeedles = 30,    // 30 → 磁针场（WebUI 响应式微场）
    MfBayer = 31,      // 31 → 有序抖动场（WebUI 响应式微场）
    MfCaustic = 32,    // 32 → 水下焦散（WebUI 响应式微场）
    MfTopo = 33,       // 33 → 测绘等高线（WebUI 响应式微场）
    MfHalftone = 34,   // 34 → 半调印刷（WebUI 响应式微场）
    HeliosEther = 35,  // 35 → 赫利孔极光液（默认 WebUI 皮肤）
    Aura = 17
};

__declspec(selectany) UIStyle g_uiStyle = UIStyle::HeliosEther;
__declspec(selectany) bool g_animEnabled = true;

// 动效风格预设系统（兼容层：每套预设现已原生绑定其专属动效物理管线）
enum class AnimPreset {
    Jelly = 0,     // 🌊 灵动水润：水波纹微光 + 果冻过冲回弹 + 多米诺级联视差
    Tactile = 1,   // ⌨️ 机械触感：触底阻尼下沉 + 瞬发微阻尼快弹 + 惯性拉伸横扫
    CyberWarp = 2, // 🚀 景深穿梭：指示条高光闪 + 景深膨胀展开 + 3D 穿梭视差
    ZenBreeze = 3  // 🍃 禅意气泡：不可压缩形变 + 气泡轻升漂浮 + 整页过冲摆动
};

__declspec(selectany) AnimPreset g_animPreset = AnimPreset::Jelly;

inline void SetUIStyle(UIStyle s) { g_uiStyle = s; }
inline UIStyle GetUIStyle() { return g_uiStyle; }
inline void SetAnimEnabled(bool en) { g_animEnabled = en; }
inline bool IsAnimEnabled() { return g_animEnabled; }
inline void SetAnimPreset(AnimPreset p) { g_animPreset = p; }
inline AnimPreset GetAnimPreset() { return g_animPreset; }

// 排版方向：横排 (默认) 与 竖排 (经典纵向单列)
enum class CandLayoutDir {
    Horizontal = 0, // 横排
    Vertical = 1    // 竖排
};

__declspec(selectany) CandLayoutDir g_layoutDir = CandLayoutDir::Horizontal;
inline void SetCandLayoutDir(CandLayoutDir d) { g_layoutDir = d; }
inline CandLayoutDir GetCandLayoutDir() { return g_layoutDir; }

// 候选词基准字号：紧凑精致 14px (对齐微软拼音与展厅标准，绝不臃肿)
__declspec(selectany) int g_fontSize = 14;
inline void SetFontSize(int sz) {
    if (sz >= 12 && sz <= 36) g_fontSize = sz;
}
inline int GetFontSize() { return g_fontSize; }

bool IsDarkModeActive();
bool IsSystemDarkMode();

// 候选总数 -> 页数；0 个候选返回 0，否则至少 1 页
int CandPageCount(int total);

// 当前页切片 [page*per, ...) -> 页内项数（page 0 起；超界返回 0）
int CandPageItemCount(int total, int page);

struct CandSpec {
    std::vector<std::wstring> items;   // 当前页候选项（≤ kCandPerPage）
    std::string compose;               // 当前输入的拼音字母串（如 "nihao"），非空时在候选框顶部显示回显
    int cur = 0;                       // 页内高亮下标
    int page = 1;                      // 当前页（1 起）
    int pages = 1;                     // 总页数
    bool staleNotice = false;          // 版本自检：本进程跑的是旧映像 → 页脚显示一次性"请重启本程序"
    std::wstring mode;                 // 模式指示（中/英），为空则不显示
    bool noIndex = false;              // true: 不画 "1." 数字前缀（联想候选：数字键不接管）
    bool clipboard = false;            // true: 剪贴板历史面板（竖排 + 剪贴板角标）
    bool clipboardEmpty = false;       // true: 剪贴板暂无记录占位（降低不透明度，不可上屏）
    bool undoAvailable = false;         // Explicitly retract memory only, never the committed text.
    unsigned long undoToken = 0;        // Owner-local receipt, checked again by the TSF service.
    std::string undoResult;             // Static result code; no learned text enters status messages.
    std::vector<bool> partial;         // 与 items 平行：true=前缀候选（只上屏前半段，剩余继续打）
};

// 布局结果：窗口矩形（已夹取在工作区内）+ 候选项行Y坐标 + 每项左边距 + 每项宽度 + 拼音胶囊 + 页脚基线
struct CandLayout {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    float dpiScale = 1.0f;             // 测量时绑定的物理 DPI 缩放比（唯一真源）
    float wordSize = 18.0f;            // 汉字测量高度
    float idxSize = 13.0f;             // 序号测量高度
    float compSize = 13.5f;            // 拼音测量高度
    int slotH = 30;                    // 槽位总高度
    int itemY = 0;                     // 候选项顶部 y 坐标（横排使用）
    std::vector<int> itemX;            // 页内每项槽位左边界（客户区绝对坐标）
    std::vector<int> itemW;            // 页内每项槽位精确宽度 (数学杜绝字体重叠)
    std::vector<int> itemYList;        // 页内每项顶部 y 坐标（竖排单列时使用）
    int compX = 0;                     // 拼音回显胶囊左边界
    int compW = 0;                     // 拼音回显胶囊宽度 (0 表示无回显)
    int hintY = 0;                     // 页脚文字顶部 y
    int hintX = 0;                     // 页脚左边界（右对齐到窗口右内边距）
};

// 纯布局计算：measure 用调用方给的 DC（屏幕 DC 或内存 DC 均可）。
//   ax/ayAnchor 为锚点（插入符）屏幕矩形；work 为可用工作区（显示器 rcWork，已含多屏/负坐标）。
//   返回的矩形一定落在 work 内（宽高超出 work 时收缩到 work 尺寸）。
CandLayout CandLayoutFor(HDC hdc, const CandSpec& spec, const RECT& caret, const RECT& work);

// 取某点所在显示器的工作区；失败回落主显示器 / 虚拟屏幕
bool CandWorkAreaForPoint(int x, int y, RECT* out);

// 页脚文案（对齐微软拼音）：多页时只有翻页箭头 ◀ ▶
std::wstring CandHintText(const CandSpec& spec);

// 翻页箭头（页脚唯一内容）：◀ 上翻 / ▶ 下翻；到头的那一侧画成灰色（不可用态）
extern const wchar_t* const kPageArrowLeft;
extern const wchar_t* const kPageArrowRight;

// 纯命中测试：客户区坐标 (x,y) -> 页内下标（-1=没点中任何候选）。
int CandHitTest(HDC hdc, const CandSpec& spec, const CandLayout& layout, int x, int y);

class CandidateWindow {
public:
    CandidateWindow();
    ~CandidateWindow();

    // 在插入符矩形附近显示当前页候选（位置由 CandLayoutFor 夹取，绝不出屏）
    void Show(HWND owner, const RECT& caret, const CandSpec& spec);
    void Hide();
    // Hidden IPC endpoint also schedules bounded memory persistence outside key callbacks.
    void ScheduleIdleFlush(unsigned delayMs = 1500);
    std::function<void()> onIdleFlush;
    std::function<void()> onMemoryReload;
    bool IsVisible() const {
        HWND hWeb = FindWindowW(L"MMfreeWebUICandClass", nullptr);
        if (hWeb != nullptr && IsWindowVisible(hWeb)) return true;
        return _hwnd != nullptr && IsWindowVisible(_hwnd);
    }

    // 鼠标点选（对齐微软拼音：点击候选即上屏）。参数＝页内下标；调用方负责上屏语义。
    std::function<void(int)> onPick;
    std::function<void(int)> onPage;
    std::function<void(unsigned long)> onUndoLearning;

    // 菜单即将打开：通知上层服务抓取并保护当前活动的 TSF 文档管理器与焦点上下文
    std::function<void()> onBeforeMenu;

    // 预设切换或右键菜单操作关闭通知：通知上层服务安全归还焦点
    std::function<void()> onMenuClosed;

    // 自测用：最近一次实际应用的布局（已验证落在工作区内）
    const CandLayout& LastLayout() const { return _layout; }

    // 动态应用当前风格的 DWM 圆角与深色模式属性
    void ApplyCornerPreference() { _ApplyCornerPreference(); }

private:
    static LRESULT CALLBACK _WndProc(HWND, UINT, WPARAM, LPARAM);
    void _Paint();
    void _Pick(int x, int y);          // 命中测试 -> onPick(页内下标)
    void _OnMouseMove(int x, int y);
    void _OnMouseLeave();
    void _OnTimer(UINT_PTR timerId);
    void _StartAnimIfNeeded();
    void _ApplyCornerPreference();
    void _ShowContextMenu(int x, int y);
    bool _SendWebUIShow(HWND hWebUI, const RECT& caret);

    HWND _hwnd;
    unsigned long _session = 0;
    bool _shown = false;
    bool _idleFlushScheduled = false;
    bool _pendingWebShow = false;
    RECT _pendingCaret = { 0, 0, 0, 0 };
    int _pendingWebRetries = 0;
    CandSpec _spec;
    CandLayout _layout;

    // 动效引擎状态量（12ms ~83 FPS 弹性物理插值，收敛后立即销毁定时器，待机 0% CPU）
    bool _timerRunning = false;

    // ① 高亮指示胶囊平滑滑动 (Sliding Pill) - 物理弹簧模型 (Critically Damped Spring)
    float _animCapsuleX = -1.0f;
    float _animCapsuleW = 0.0f;
    float _targetCapsuleX = 0.0f;
    float _targetCapsuleW = 0.0f;

    float _animCapsuleY = -1.0f;
    float _animCapsuleH = 0.0f;
    float _targetCapsuleY = 0.0f;
    float _targetCapsuleH = 0.0f;

    // ② 击键微脉冲物理量 (水波纹扩散 / 触底阻尼下沉 / 面积守恒形变 / 高光指示条微瞬闪)
    float _stretchW = 0.0f;
    float _pulseScale = 1.0f;
    float _pulseVel = 0.0f;
    float _pulseOffsetY = 0.0f;     // 机械触底下沉位移
    float _pulseVelY = 0.0f;
    float _pulseGlow = 0.0f;        // 指示条瞬闪亮度增益
    float _rippleRadius = 0.0f;     // 水波纹扩散半径
    float _rippleAlpha = 0.0f;      // 水波纹透明度

    // ④ 呼出弹性微升与淡入微动效 (果冻过冲回弹 / 景深展开 / 气泡轻升 / 瞬发快弹)
    float _alpha = 255.0f;
    float _targetAlpha = 255.0f;
    float _popOffsetY = 0.0f;
    float _popVelY = 0.0f;
    float _popScale = 1.0f;         // 景深缩放比例

    // ⑤ 鼠标交互悬停跟随 (Interactive Hover)
    int _hoverIndex = -1;
    float _hoverAlpha = 0.0f;
    float _targetHoverAlpha = 0.0f;

    // ⑥ 窗口尺寸弹性形变 (Width & Height Morphing)
    float _animW = 0.0f;
    float _targetW = 0.0f;
    float _animH = 0.0f;
    float _targetH = 0.0f;

    // 物理弹簧动效速度 (Spring-Damper Dynamics)
    float _capsuleVelX = 0.0f;
    float _capsuleVelW = 0.0f;
    float _capsuleVelY = 0.0f;
    float _capsuleVelH = 0.0f;
    float _widthVel = 0.0f;
    float _heightVel = 0.0f;
    ULONGLONG _lastAnimTick = 0;

    // ⑦ 翻页视差冲击系统 (多米诺级联视差 / 3D穿梭 / 惯性拉伸横扫 / 果冻整页摆动)
    int _lastPage = 1;
    float _pageSlideOffset = 0.0f;
    float _pageStretchW = 0.0f;     // 翻页惯性横扫拉伸
    float _pageScale = 1.0f;        // 3D 穿梭缩放
    float _itemOffsets[7] = {0};    // 多米诺级联视差：每个候选项独立位移偏移

    // ⑧ 殿堂级专属动效状态 (Stylized Master Kinetics)
    float _beamProgress = -1.0f;      // 路径激光脉冲进度 (0.0 -> 1.0)
    float _spotlightFocus = 0.0f;     // Spotlight 焦点聚光灯激发强度 (0.0 -> 1.0)

    // ⑨ 持久常驻动效 + 交互叠加系统 (Living Ambient + Keystroke Superposition)
    float _ambientAngle = 0.0f;       // 60fps 常驻流光轨道角度 (0.0° ~ 360.0°)
    float _surgeSpeed = 0.0f;         // 敲键能量叠加暴增角速度 (°/s)
    float _ambientPhase = 0.0f;       // 呼吸与全景漫游相位
    float _shimmerX = 0.0f;           // Linear Shimmer 45° 扫光进度
};

} // namespace py

# 最小 TSF TIP 骨架（P3 自研输入法 · 第 1 步）

自研文本服务（TIP）最小可用骨架：**注册后在记事本里可切换、a–z 按键原样上屏、可注销卸载**。
本轮**不做拼音**（拼音引擎按交接文档 §二十一 的"移植对照清单"在下一步接进来）。

---

## 1. 文件清单（10 个，全部新建）

| 文件 | 作用 |
| :--- | :--- |
| `Globals.h` | 全局声明：CLSID/Profile GUID、模块句柄、TIP 名称、LANGID(zh-CN) |
| `TextService.h` | `CTextService`（ITfTextInputProcessorEx + ITfKeyEventSink）与 `CEditSession` 声明 |
| `TextService.cpp` | 主体实现：挂键盘事件接收器、a–z 键判定与大小写、经 `ITfEditSession` 写入焦点上下文；**GUID 唯一出处** |
| `DllMain.cpp` | `DllMain` + `IClassFactory` + `DllGetClassObject` / `DllCanUnloadNow` |
| `Register.cpp` | `DllRegisterServer` / `DllUnregisterServer`：COM 注册 + `ITfInputProcessorProfiles` + `ITfCategoryMgr` |
| `tip.def` | 导出表（4 个标准导出） |
| `build.bat` | 载入 `vcvars64.bat` 后 `cl /LD` 编译出 `tip_x64.dll` |
| `register.bat` | 注册（需管理员） |
| `unregister.bat` | 注销（需管理员） |
| `README_TSF_验证.md` | 本文件 |

---

## 2. 编译

```
cd tsf_tip
build.bat
```

产物：**`tsf_tip\tip_x64.dll`**

`build.bat` 里写死的 vcvars 路径（如你环境不同请改这一行）：

```
C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat
```

依赖库：`ole32 oleaut32 advapi32 user32 uuid msctf`（SDK `um\x64` 下应有 `msctf.lib`）。

---

## 3. 注册 / 注销（给用户抄的原文）

**注册**（必须以**管理员**运行；写 `HKCR\CLSID` 与 CTF 键需要管理员）：

```powershell
# 管理员 PowerShell
cd "C:\Users\24122\Desktop\AIITEMS\SAVAGE\matmul_free_input_poc\tsf_tip"
regsvr32 "tip_x64.dll"
```

等价的裸命令（任意目录）：

```powershell
regsvr32 "C:\Users\24122\Desktop\AIITEMS\SAVAGE\matmul_free_input_poc\tsf_tip\tip_x64.dll"
```

**注销**：

```powershell
regsvr32 /u "C:\Users\24122\Desktop\AIITEMS\SAVAGE\matmul_free_input_poc\tsf_tip\tip_x64.dll"
```

或直接跑现成脚本：`register.bat` / `unregister.bat`（同样要管理员）。

> 注销需要 DLL 仍在原路径（regsvr32 要加载它执行 `DllUnregisterServer`）。

---

## 4. 亲手验证清单

1. **注册**：管理员 PowerShell 跑上面的 `regsvr32`（无弹窗即成功；有错误会弹框）。
2. **切换**：打开**记事本** → 点进编辑区 → 按 <kbd>Win</kbd>+<kbd>空格</kbd> 循环切输入法，列表里应看到 **"MMfree TSF TIP (a-z passthrough)"**（中文输入法组下）。
3. **确认生效**（关键判据：不是"能打字"，而是"是它在打字"）：
   - 切到本 TIP 后，输入 `abc` → 应上屏 `abc`。
   - 按住 <kbd>Shift</kbd> 输入 `abc` → 应上屏 `ABC`；开 CapsLock 再试一次 → 大小写相反。
   - 输入 `a1b2` → 数字 `1`/`2` **放行给应用**（本骨架只吃 a–z），字母仍上屏 → 说明只有 a–z 被本 TIP 接管。
   - 按 <kbd>Ctrl</kbd>+<kbd>A</kbd> / <kbd>Alt</kbd>+<kbd>F4</kbd> 等组合键应**照常生效**（带 Ctrl/Alt 的键已放行）。
   - 切回微软拼音/英文键盘，输入 `abc` 也正常 → 说明没把系统搞坏。
4. **看它是否真被加载**（可选，最硬的证据）：任务管理器搜 `notepad`，或注册后用
   `Get-Process notepad | Select-Object -ExpandProperty Modules | Where-Object {$_.ModuleName -like 'tip_x64*'}`
   应能看到 `tip_x64.dll` 被记事本进程加载。
5. **卸载**：先切回别的输入法 → `regsvr32 /u ...`（管理员）→ 再 <kbd>Win</kbd>+<kbd>空格</kbd>，列表里应不再有它。
   若仍显示，注销/重登一次即可（TSF 会缓存 profile）。

---

## 5. 已知限制（本轮范围外）

- **只做 a–z 原样上屏**，无拼音、无候选窗、无组合串显示（`ITfCandidateListUIElement` 等未实现）。
- **只打 x64 DLL**：64 位应用（记事本等）可用；32 位应用需要另编 `tip_win32.dll` 并同样注册。
- **语言挂在 zh-CN**（`TIP_LANGID 0x0804`），便于在中文输入法列表里找到。
- 未实现 `ITfThreadMgrEventSink` / 输入模式隔间（compartment）管理，属下一步。

---

## 5.5 候选窗定位：已知失效场景清单（先记录，暂不修）

当前定位做法：`GetGUIThreadInfo(0)` 取 `rcCaret` → `ClientToScreen` → 窗口贴光标下方。
`rcCaret` 是 **Win32 经典插入符**的信息，凡是"不画经典插入符"的宿主就会失准：

| # | 场景 | 现象 | 根因 |
| :--- | :--- | :--- | :--- |
| 1 | UWP / WinUI3 应用（记事本新版、设置、商店应用） | 窗口停在左上角或旧位置 | UWP 不创建 Win32 caret，`rcCaret` 为空/为 0 |
| 2 | 浏览器内输入框（Chrome/Edge 的 `<input>`/`contenteditable`） | 位置偏到页面左上或窗口边缘 | 浏览器自绘光标，不暴露 caret 矩形 |
| 3 | Electron 应用（VS Code、Slack、Notion 等） | 同上 | 同上（自绘） |
| 4 | Office / WPS 文档区 | 位置大致对但偏移一格字宽 | 用的是自己的光标模型，caret 只在部分模式下有效 |
| 5 | 全屏 / 无边框窗口、多显示器负坐标 | 窗口跑到主屏原点 | `ClientToScreen` 走的是 `hwndCaret`，多屏 DPI 混合下换算不一致 |
| 6 | 高 DPI 缩放（125%/150%） | 候选窗偏移、字发虚 | 进程未做 Per-Monitor DPI 感知 |
| 7 | 终端（Windows Terminal / conhost） | 位置对但可能被盖住 | 终端在最顶层重绘 |
| 8 | 输入焦点在无窗口的 TSF 上下文（如某些 IME-aware 控件未提供 caret） | 落在 (100,100) 默认位 | `gti.hwndCaret == nullptr` → 走兜底坐标 |

**正确修法（下一步，不在本轮）**：改用 TSF 自己的 `ITfContextView::GetTextExt` 取组合串的屏幕矩形——
这是框架认可的唯一可靠路径，上表 1/2/3/7 都能覆盖。代价是要在 composition range 上做，且要处理 `TF_E_NOCONTEXT` 等失败分支。

---

## 5.6 Shift 短按切中英：根因修复 + 宿主分类（2026-09-26 下午，本轮）

### 5.6.1 根因（实测，不是推断）

真机日志证据（修复前，新版记事本）：

```
[12:50:09.230 pid=21128] [shift] keyup vk=0x10 no-hold-or-dirty (hold=0) -> passthrough   （大量重复）
```

用 `keylog=1` 逐事件埋点后定死：**新版记事本这类宿主只调 `ITfKeyEventSink::OnKeyDown/OnKeyUp`，
从不调 `OnTestKeyDown/OnTestKeyUp`**。而旧代码把 Shift 记账（`_shiftHold`）全放在 `OnTestKeyDown` 里，
于是这类宿主里 `hold` 永远是 0，"先见过按下才算短按"的判定必然全部失败 → 怎么按都不切。

### 5.6.2 修法（3 处）

1. **记账双入口**（`_ShiftNote`）：`OnTestKeyDown` 与 `OnKeyDown` 都记，谁被调用都能成立；
   同时记录"非 Shift 键按下时物理 Shift 是否正按住"→ 组合键（Shift+字母/Shift+点击）抬起绝不算短按。
2. **KeyUp-only 回退路径**：宿主连修饰键 KeyDown 都不送时（更极端的宿主），
   抬起侧在满足"无 hold / 无 dirty / 距上次切换 >300ms / 距最近一次别的按键 ≥300ms"时仍判短按
   （与微软拼音一致）。
3. **300ms 去抖**：双击 Shift / 长按连发只切一次；日志给出 `debounce (n ms since last toggle)`。
4. 顺带加固：修饰键判定 `GetKeyState` 之外补 `GetAsyncKeyState`（实测新版记事本下 Ctrl+C 的 `c`
   曾被误当字母吃进组合串）。

### 5.6.3 宿主分类表（按"是否投递修饰键 KeyDown / 是否走 OnTest*"）

| 宿主 | OnTest* 回调 | 修饰键 KeyDown | Shift 短按 | 证据 |
| :--- | :--- | :--- | :--- | :--- |
| **新版记事本**（10.0.26100，新 Notepad） | **否**（只走 OnKeyDown/OnKeyUp） | 送（OnKeyDown 里） | ✅ 已修好 | `[host] shift-keydown=yes` + `[shift] down` + `[mode] EN (… keyup/down-up)`；修复前只有 `keyup … hold=0` |
| **Chromium 系**（Edge，新进程/新 profile） | **否**（只走 OnKeyDown/OnKeyUp） | 送（OnKeyDown 里） | ✅ 已修好 | 同上（`[klog] keydown vk=0x10 … hold=0` → `[host] shift-keydown=yes`） |
| **传统 Win32**（自建 USER32 EDIT 控件宿主，与旧版记事本同路径） | **是**（OnTestKeyDown/Up 都调） | 送 | ✅ 未受影响 | `[klog] testdown` + `[host] ontestkey=yes` + `[mode] EN (… testup/down-up)` |
| **Electron** | 未单独实测 | — | — | 与 Chromium 同源（同一套 Chrome TSF 集成）；本轮为避免干扰正在使用的宿主，未单独跑，按 Chromium 类推 |
| **Office（Word）** | 未取得有效测量 | — | — | 起始屏无编辑面 + 前台被其它进程抢占，两次尝试均未拿到事件；需要时打开一个文档再复验一次 |

> 复测方法：`tip_config.ini` 里写 `keylog=1`（重启宿主）→ 在目标宿主里按一次 Shift →
> `%LOCALAPPDATA%\MMfreeIME\tip_debug.log` 里看 `[host] ontestkey=…` / `shift-keydown=…` / `[mode] …`。
> 默认 `keylog=0`（关闭，零成本）。

### 5.6.4 回归（本机，新版记事本，自动化探针）

| 项 | 证据 |
| :--- | :--- |
| 单按 Shift → 切中英 | `[mode] EN (shift tap keyup/down-up)` |
| EN 下打字母半角直通、不出候选 | 文档得到 `a`；日志 0 条 `[key] compose` |
| Shift+H 组合不误切 | `[shift] dirty by vk=0x48` + `… no-hold-or-dirty (hold=1) -> passthrough`；文档得到 `H` |
| 再按 Shift 回中文、正常上屏 | `nihao` + 空格 → 文档 `你好` |
| 双击 Shift（150ms）只切一次 | 1 条 `[mode]` + `debounce (219 ms since last toggle)` |

---

## 6. 许可与出处声明

- 本目录**全部代码为自写实现**，参照的是微软公开文档与官方示例的**设计思路**：
  - MS Learn: Text Services Framework（TSF）文档
  - `microsoft/Windows-classic-samples`（**MIT 许可**）中的 TSF 示例（TextService / Register 模式的通用写法）
- **未复制任何 GPL 代码**；言泉（cassotis，GPL-3.0）的源码**未被参考、未被引入**，仅作为对照验证机存在。
- GUID 为本项目新生成（非复用他人标识）：
  - `CLSID_TextService` = `{3C914C65-C118-4EF8-B2D6-1A1C62312406}`
  - `GUID_TEXTSERVICE_PROFILE` = `{9F28DB9E-83AB-4B36-86C5-89CC5C01F58E}`

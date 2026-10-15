# MMfreeIME 输入法工程交接与开发说明

本文件夹（`C:\Users\24122\Desktop\输入法`）是自包含的完整输入法工程根目录，所有源码、依赖 SDK、词库、编译脚本、前端展示页及部署工具均已就绪，脱离原有深层目录即可独立编译与运行。

---

## 一、 系统架构与运行机制

整个输入法系统采用 **TSF 核心引擎 + WebView2 独立进程透明渲染** 的现代双进程架构：

```
[用户宿主应用 (如 记事本/微信/浏览器)]
        │ (通过 Windows Text Services Framework 加载)
        ▼
   tip_x64.dll (TSF COM 扩展)
   ├── TextService.cpp       : TSF 接口生命周期、按键拦截、拼音输入缓冲管理
   ├── PinyinEngine.cpp      : 拼音全拼/简拼切分、候选匹配排序
   ├── Lexicon.cpp           : 词库加载与二叉检索 (tip_lex.dat 核心词库)
   └── CandidateWindow.cpp   : 候选窗口逻辑控制器
        │
        │ (Windows 消息 IPC: WM_COPYDATA / 命令行启动)
        ▼
   MMfreeWebUI.exe (独立透明渲染进程)
   ├── 窗口特性: WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE (绝不抢占宿主焦点)
   ├── 宿主容器: Microsoft Edge WebView2 运行时
   └── UI 页面: cand_web.html
        ├── 接收 IPC 候选词数据 (JSON)、高亮序号、拼音字母串
        ├── CSS 样式渲染与动画过渡 (支持 11 套展厅级预设)
        ├── 纯 Web 自定义右键菜单 (无焦点丢失，可右键快速切换样式)
        └── DOM 尺寸监测与自适应回传 (ResizeWindow 动态适应内容宽高)
```

---

## 二、 当前进度与用户重点反馈（交接核心）

### 1. 核心目标：完全复刻 `master_presets_showcase.html`
- **参考母版**：当前根目录下的 `master_presets_showcase.html` 是用户认可的视觉基准展厅。
- **用户诉求与已知问题**：
  1. **完全一致**：彻底移除早期简陋的老旧预设，只保留展厅中的 11 套预设样式，排版、光晕、阴影、微动画、质感要与母版保持高度一致。
  2. **避免输入法消失/不弹出**：之前切换预设后打字偶发不出现候选框，原因是 WebUI 窗口在特定样式切换后尺寸上报为 0 或超出屏幕、或者窗口失焦；切换宿主窗口后又被激活。在调整预设时注意维持 `WS_EX_NOACTIVATE` 并且确保每次样式切换或数据更新后必须上报合法的宽和高（例如最小高 40px，最小宽 120px）。
  3. **右侧截断修复**：由于发光特效（BorderBeam/LiquidGlass/Glow/Shadow）会有外溢，如果容器设置了 `overflow: hidden` 或者没有预留足够的安全 padding，会导致最右侧候选词被切断。需要在外层预留至少 16px~24px 的发光安全余量。
  4. **去除冗余元素**：左侧不需要显示输入的英文拼音字母（由输入光标处直接内联或紧凑排布），动画避免生硬，保持轻盈丝滑。
  5. **右键切换**：支持纯 Web 右键菜单快速切换预设并持久化到本地存储/配置中。

---

## 三、 核心文件清单

| 类别 | 文件名 | 职责说明 |
| :--- | :--- | :--- |
| **TSF 源码** | `TextService.cpp / .h` | TSF 核心实现，处理按键输入与组合文本上屏 |
| | `CandidateWindow.cpp / .h` | 候选框生命周期管理，与 MMfreeWebUI 进程建立通信并同步坐标 |
| | `PinyinEngine.cpp / .h` | 拼音分词、候选项提取、模糊音处理 |
| | `Lexicon.cpp / .h` | 词典检索，加载 `tip_lex.dat` 数据 |
| | `tip.def`, `DllMain.cpp`, `Register.cpp` | COM 组件导出与系统注册定义 |
| **WebUI 源码** | `MMfreeWebUI.cpp` | WebView2 宿主 C++ 源码，透明分层窗口与 IPC 交互 |
| | `cand_web.html` | 候选框当前正式渲染页面（包含 11 套展厅预设与右键菜单） |
| | `master_presets_showcase.html` | **设计基准展厅页**，双击可在浏览器直接预览全部 11 套完美效果 |
| **SDK 依赖** | `webview2_sdk/` | 微软官方 WebView2 C++ 头文件与 x64 静态库 `WebView2LoaderStatic.lib` |
| **词库与配置**| `tip_lex.dat` | 核心拼音词库文件 (~10MB) |
| | `tip_config.ini` | 默认配置文件 (样式序号、字体、候选词数量等) |
| **构建脚本** | `build.bat` | 一键编译所有组件 (tip_x64.dll、MMfreeWebUI.exe、MMfreeSetup.exe 等) |
| | `build_webui.bat` | 专用于单独极速编译 `MMfreeWebUI.exe` |
| | `sync_bin.ps1` / `deploy.bat` | 一键热部署：杀掉旧进程，将最新 DLL/EXE/HTML 复制到 `%LOCALAPPDATA%\MMfreeIME` 并自动备份旧文件 |
| | `register.bat` / `unregister.bat` | 管理员权限注册/反注册 TSF 输入法 |

---

## 四、 常用开发与调试工作流

### 1. 修改与编译
- 若修改 C++ 代码（如 `CandidateWindow.cpp` 或 `MMfreeWebUI.cpp`）：
  - 运行根目录下的 `build.bat` 或 `build_webui.bat`。
- 若修改前端 UI（`cand_web.html`）：
  - 无需编译 C++，直接编辑 `cand_web.html` 即可。

### 2. 部署到系统运行环境
双击运行 `deploy.bat`（或在 PowerShell 中执行 `./sync_bin.ps1`）：
- 脚本会自动结束运行中的 `MMfreeWebUI.exe`；
- 自动备份可能被占用的 `tip_x64.dll`；
- 将最新的文件全量推送到系统的 `%LOCALAPPDATA%\MMfreeIME\` 目录生效。

### 3. 前端独立快速调试
- 直接在浏览器中双击打开 `cand_web.html`，可以在控制台模拟发送数据：
  ```javascript
  window.updateCandidates({
      pinyin: "ceshi",
      candidates: ["测试", "侧室", "策士", "测试版", "测算"],
      highlight: 0
  });
  ```
- 也可以通过页面空白处右键呼出预设切换面板，即时验证各套预设的边距、发光与动画效果。

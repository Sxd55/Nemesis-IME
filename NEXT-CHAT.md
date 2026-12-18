# Mnemosyne 项目交接

整理日期：2026-11-24  
项目目录：`C:\Users\24122\Desktop\输入法`

## 项目

Mnemosyne 是面向 Windows 的 TSF 中文拼音输入法。工程包含 C++ 输入服务、Windows 本地拼音转换适配、WebView2 候选窗口、Win32 设置中心、个人记忆、已审视觉预设和构建/发布工具。

## 当前发布

交接资料内包含 `package/MMfreeIME-Setup.exe`。项目版本记录为 **2026.10.24.1 / native-taskbar-inputmode-1**，安装包 15,263,368 字节，SHA256 `9cd61306bb412c1f2499992bebac9bf076900e0c453c5143eb4452054725584a`。最新状态报告在 `docs/release/TASKBAR-INDICATOR-20261024.md`。发布 DLL、设置、候选宿主、候选 HTML、词库和安装脚本的源码清单与 SHA256 位于 `source/release-source-final/manifest.json`。

## 源码目录

| 文件组 | 入口文件 |
|---|---|
| TSF 与编辑事务 | `TextService.cpp`、`TextService.h`、`InputModeIndicator.h`、`CandidateWindow.cpp`、`CandidateWindow.h`、`Register.cpp` |
| Windows 拼音适配 | `WindowsPinyin.cpp`、`WindowsPinyin.h`、`WindowsDesktopPinyin.h`、`WindowsCandidateData.h` |
| WebView2 候选宿主 | `MMfreeWebUI.cpp`、`cand_web.html`、`candidate-placement.h`、`build-ui.cjs` |
| 记忆 | `LocalMemoryStore.h`、`PersonalMemory.h`、`memory-manager.h`、`learning-privacy.h` |
| 设置与品牌 | `tip_settings.cpp`、`approved-settings*.h`、`assets/brand/`、`mnemosyne-brand.rc` |
| 构建与发布 | `build.bat`、`build-ui.cjs`、`build-version.h`、`package-installer.ps1`、`setup.ps1` |
| 自动化验证 | `tests/`、`build-*-test.cmd`、`tools/` |

## 交接资料

- `docs/release/`：最新已发布版本、原生任务栏状态按钮及部署记录。
- `docs/typing/`：Windows 转换入口、候选质量、输入兼容、按键与标点处理记录。
- `docs/ui-brand/`：候选窗接入、预设、设置中心和九音·泉影品牌资料。
- `docs/memory/`：个人记忆的学习、撤销、忘记、跨渠道和后台处理实现。
- `docs/research/`：REA 的 Windows 输入法观察和相关分析材料。
- `docs/operations/`：更新服务与诊断实现说明。
- `evidence/`：最近发布、打字和记忆相关的汇总验证文件。
- `source/release-source-final/`：与 2026.10.24.1 发布验证关联的源文件快照。
- `archive/NEXT-CHAT-2026-10-24.md`：上一版阶段交接记录。

## 当前进度速览

1. 原生任务栏中/英状态按钮已接入 TSF，和 Shift 模式切换同步，复用九音·泉影品牌资源。
2. Windows 本地拼音转换路径已接入，候选生成及拼音消费边界有独立证据记录。
3. 候选编辑、选词、焦点切换、提交、成对标点和本地记忆相关实现有独立回归报告。
4. 已审预设、设置中心、候选窗及品牌实施记录归档在对应文档目录。
5. 交接包内的证据 JSON、日志、发布快照和安装包可用于查看本轮项目状态。

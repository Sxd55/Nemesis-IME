# Mnemosyne 输入法（Windows 10 / 11）

<p align="left">
  <img src="assets/brand/mnemosyne-light-256.png" width="72" height="72" alt="Mnemosyne Twin Springs Logo" />
</p>

现代双架构 Windows TSF 中文拼音输入法，采用 **TSF 原生核心（x64 + x86）+ WebView2 硬件透明候选窗 + 原生 Win32/GDI+ 深曜极光（Helios Obsidian）设置与图形安装向导**，内置 **17 套风格化动态皮肤（默认：赫利孔极光液）**、加密剪贴板历史与 **微信/QQ 式一键在线自动更新**。

> 品牌标识灵感取自古希腊典故 **「双泉（Lethe & Mnemosyne）」**（Pausanias《希腊志》9.39.8）：几何定案为 **旋流双滴 × 赫利孔极光**。

---

## 核心特性

### 1. 17 套风格化实时动态皮肤（Canvas 2D / WebGL2）
- **赫利孔极光液（Helios Ether · ID 35 · 默认）**：呼应「双泉 · 旋流双滴 × 赫利孔极光」徽标，采用 WebGL2 多频域扭曲流体 + 速度尾迹 + 双泉轨道微光 + 1px 旋流描边，搭配全套深曜极光（Helios Obsidian）设置中心、安装向导、卸载器与更新弹窗。
- **液态玻璃（Apple iOS 26/27）**：32 位浮点多通道 WebGL2 物理光学着色器（FBO 预模糊 + Apple 凸超椭圆 SDF + 斯涅尔折射 + 柯西色散 + `Dark Edge` 白底暗边 + 凸出晶莹气泡），直连宿主实时桌面采景并按桌面亮度自动反色。
- **响应式微场系列（5 套）**：`磁针场 (Magnetic Needles)`、`有序抖动场 (Bayer Dither)`、`水下焦散 (Caustic Pool)`、`测绘等高线 (Topo Contour)`、`半调印刷 (Halftone Screen)`。
- **重做精选与经典系列（10 套）**：`字符故障 (React Bits LetterGlitch)`、`分形脉冲 (WebGL2 Iridescent Silk)`、`酸性切片`、`波普艺术 (沃霍尔丝网刮墨)`、`合成波 (超空间星轨)`、`Dot Field`、`Micro Slats`、`液态光学 (Glass Surface)`、`电子墨水屏 (reMarkable 电泳局刷)`、`瑞士网格 (Swiss Kinetic Grid)`。
- 所有皮肤均在隐藏/切走时自动停帧（0 CPU），全面支持横排拼音、中英混输等宽与竖排剪贴板面板。

### 2. 微信 / QQ 式一键自动更新
- 默认连接官方 GitHub Releases（`https://github.com/Sxd55/Nemesis-IME`；过渡期暂保留原仓库路径以确保旧版 `v2026.12.18.3` 客户端无缝一键升级至 **Mnemosyne**），后台每天静默检查一次（绝不上传输入原文、个人词库或设备标识）。
- 发现新版本时自动弹出原生「发现新版本」卡片（展示版本号、体积与更新日志），也可随时在「设置中心 → 关于与更新」手动检查。
- 点击 **「立即更新」** 后自动在界面内实时显示下载进度与速度，严格限定 GitHub 官方 HTTPS 域名，执行 **流式 SHA256 + `MMFREE03` 封包结构双重校验**，校验通过后自动以 `/update` 模式静默覆盖升级并重新拉起新版候选窗，全程保留个人词库与设置。

### 3. 混合候选引擎、加密剪贴板与智能输入体验
- **Windows 原生拼音引擎优先 + 本地词库后台补位**：支持全拼、简拼、中英混输（组合内 `Shift` 保留大写）、`V` 模式进制/百分数/单位换算与本地个人记忆管理（可随时撤销上次学习）。
- **加密剪贴板历史（`Ctrl + Shift + V`）**：遵守 Windows 隐私排除标记，使用 Windows DPAPI 本机用户加密保存最近 20 条文本记录，支持竖排悬停选择、删除与一键清空。
- **原生任务栏中/英切换图标（`GUID_LBI_INPUTMODE`）**：与 `Shift` 切换双向同步；支持智能成对标点与空成对符号单次退格删除。
- **现代双架构图形安装器**：支持自由选择安装目录、覆盖升级迁移、AppContainer / UWP 现代应用权限配置、控制面板卸载集成与独立图形卸载器。

---

## 下载与安装

前往本仓库右侧 **[Releases](https://github.com/Sxd55/Nemesis-IME/releases/latest)** 页面下载最新的 **`Mnemosyne-Setup.exe`**，双击运行点击「立即安装」即可（老版本直接运行或在设置中心点击「立即更新」即可一键覆盖升级至 Mnemosyne，保留全部词库与配置）。

### 常用快捷键
| 快捷键 | 功能 |
| :--- | :--- |
| `Win + Space` | 切换至 Mnemosyne 输入法 |
| `Shift` | 中 / 英输入模式切换 |
| `←` / `→` | 选择候选词 / 跨页 |
| `Shift + ←` / `→` | 移动拼音组合内光标 |
| `Ctrl + Shift + V` | 呼出 / 关闭加密剪贴板历史 |
| 右键候选窗 | 快速切换皮肤、字号或打开设置中心 |

---

## 从源码构建与发布新版

### 环境要求
- Windows 10 / 11（x64）
- Visual Studio 2022 Build Tools（MSVC v143 + Windows 10/11 SDK）
- Node.js（用于构建单文件 `cand_web.html`）
- Python 3（用于安装包校验与缩略图内嵌）

### 编译与打包安装包
```powershell
# 1. 构建单文件候选窗页面并编译 x64 + x86 全套发布产物与自解压安装器
powershell -NoProfile -ExecutionPolicy Bypass -File package-installer.ps1

# 2. 校验 10 文件 MMFREE03 封包逐字节完整性与清单
python tools/validate-release-installer.py
```
产出安装包位于 `artifacts/release/Mnemosyne-Setup.exe`（并可同步至 `dist/Mnemosyne-Setup.exe`）。

### 发布新版本触发全员一键更新
修改 [build-version.h](build-version.h) 中的版本号后，执行一键发版脚本：
```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/publish-release.ps1 -Notes "本次更新说明"
```
脚本将自动完成编译、校验并通过 `gh release create` 上传 `Mnemosyne-Setup.exe` 与 `Mnemosyne-Setup.json`（并同步附带兼容桥接文件 `Nemesis-Setup.exe` 与 `Nemesis-Setup.json`，确保旧版 `v2026.12.18.3` 客户端可平滑升级至 **Mnemosyne**）；所有客户端随后即可检测到新版本并一键下载升级。

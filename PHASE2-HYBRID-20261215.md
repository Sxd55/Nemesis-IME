# 阶段二：Route B+ 混合引擎、中英混输与 VMode 增强（2026-12-15）

## 改动
- `WindowsPinyin.cpp/.h`：Windows 转换优先（受支持的桌面版本走原生转换，否则走公开 `TextConversionGenerator`），本地离线引擎（`PinyinEngine` + `Lexicon` + `tip_lex.dat`）在独立线程后台加载，用于补位。
  - Windows 成功：Windows 完整候选顺序不变；本地引擎最多补 4 个 Windows 没有的整串候选，排在 Windows 完整候选之后、前缀候选之前（`Source::LocalHybrid`）。
  - Windows 失败（如隔离桌面 CoreUI `0x87B20809`）：进入 30 秒冷却期，期间不再调用公开接口；候选由本地引擎给出，返回 `S_OK`，并标记 `hybridFallback`/`windowsStatus`。
  - 本地候选一律经 `Align` 读音校验，保证消费长度与剩余拼音和原始输入完全一致。
  - 中英混输：组合内大写字母开启英文片段（隔音符/空格结束片段），拼音片段取整串首选，英文保持原样大小写；第二候选为原文（`Source::MixedInput`）。
- `TextService.cpp`：组合进行中按 Shift 输入的字母保留大写；首字母、空组合、Shift 短按切换的行为不变。
- `VMode.h`：进制（`v0xff`/`v0b1010`/`v0o17`）、百分数（`v200*15%`=30，`v10%3` 仍为取模）、单位（`c/f/km/mi/kg/lb/cm/in`）、整数附加十六进制/二进制形式。原有算式、人民币大写、日期指令不变。
- `Lexicon.cpp`：词库与参照表路径按 UTF-8 解码（安装/仓库路径含中文时可加载），非法 UTF-8 时回退 ANSI。
- 构建脚本：发布、TSF、阶段一、Windows 引擎/桌面测试链接 `PinyinEngine.cpp Lexicon.cpp`；新增 `build-phase2-test.cmd`、`tests/native-phase2-hybrid.cpp`、`tests/native-phase2-tsf.cpp`。

## 融合策略依据（heldout 仅作评测，未写入代码或词库）
| 策略 | v1 首选 /500 | v2 首选 /160 |
|---|---|---|
| 当前融合（Windows 优先 + 英文拼写 + 本地补位） | 441 | 142 |
| 仅 Windows 首选 | 438 | 142 |
| 本地首选 | 311 | 107 |
| 本地否决（Windows 首选不在本地前 20 时改用本地首选） | 393 | 141 |

结论：本地首选上提只会降低准确率，因此本地只补位、不抢首选。本环境中公开接口可用，原生桌面转换因 2026-11-11 系统 DLL 哈希不匹配未启用（`desktopUsed=0`）。

## 验证
- 阶段二：混合 66、强制本地回退 66（模拟 `0x87B20809`，ASan p95 11.22ms）、TSF 端到端 78，全部通过。
- 证据：`artifacts/phase2/regression/`（各套件日志与 `summary.txt`）。

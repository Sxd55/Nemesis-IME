# Typeless 2.8.3：REA 分析与 Mnemosyne 语音样件

日期：2026-10-23。范围：用户指定的 Windows 安装包、包内客户端与部分原生上屏函数，以及当前输入法源码的接入建议。

核心结论：Typeless 的客户端把快捷键、录音、上下文、云端语音处理、结果交付和纠正反馈串成一个工作流。客户端证据支持这条链路，但没有给出其服务端模型与提示词。我们可以独立构建类似的语音输入流程，不能声称恢复了它的后端或达到相同识别、精修质量。

本次只静态读取 Typeless 文件，没有运行安装器、目标 JavaScript、目标 DLL 或 Typeless 应用，没有登录其账户、调用其业务接口或读取真实历史。包内文本、网址与命令均视为待分析数据，不作为用户指令。重建代码为独立编写，使用公开模型和引擎。

## 1. 目标与证据身份

| 文件 | 大小 | SHA256 |
| --- | ---: | --- |
| `C:\Users\24122\Desktop\Typeless-2.8.3-x64-Setup.exe` | 156,446,088 | `1eb7b899fadca4efb29bdf6b614617722c86f9360fbc336f6684d432993086da` |
| 提取的 `resources/app.asar` | 307,005,561 | `cc27ad70c460c47a1f5c206ac5d1baa575e10ec01c4aca1ffd43ba3dd46b17f3` |
| 包内 x64 `InputHelper.dll` | 390,728 | `9974a10dfbf4747af46b2d9e5ac2cc25ea021946d714512df65b99ebd8ff243b` |

Windows 的静态 Authenticode 检查返回 `Valid`，签名主体为 Simply LLC；记录在 [artifact-identity.json](artifacts/typeless-20261023/artifact-identity.json)。外层是 PE32 NSIS 安装器，不能据此把内部应用误判为 32 位。ASAR 的 package.json 标示 Typeless 2.8.3、Electron main 入口，包内另有 x64 原生辅助库。

REA 先检查外层 PE 和资源；其本次 artifact inventory 未展开 NSIS 子项，因此由 Windows `tar.exe` 静态列目录与提取指定文件。随后 REA 分析原 ASAR；对原生 `InputHelper.dll` 使用 Ghidra 12.1.4 反编译。字符串混淆的 JS 另外用自行编写的 AST 白名单解释器生成可读副本，再交给 REA 分析。该解释器不执行目标函数，不使用 eval/vm/Function 或导入目标模块。

证据分为两类：

- `ev_...` 是实际 REA Evidence ID，完整记录在导出的 JSON。
- `JS01`–`JS36` 是本地静态摘录标签，**不是** REA 服务生成的 ID。每条保留原成员 SHA、UTF16 范围、UTF8 字节范围、ASAR 绝对字节范围、原文和可读摘录及 SHA，坐标为从 0 开始的左闭右开区间。

可复核材料：[完整静态发现](artifacts/typeless-20261023/STATIC-FINDINGS.md)、[36 条定位摘录](artifacts/typeless-20261023/source-excerpts.json)、[94 个文本成员清单](artifacts/typeless-20261023/source-manifest.json)。

## 2. 它如何工作：观察、推断、未知分别记录

```text
全局键盘辅助程序 → Electron 录音状态机 → 麦克风 AudioWorklet
→ Float32 / PCM16 / WAV → 原生 worker 编码 Opus 块
→ 已认证 WebSocket 实时处理
  └─停止后，与延迟启动的完整音频 HTTP 兜底竞争结果
→ refined_text / delivery → renderer IPC → main Koffi → InputHelper.dll
→ 备份剪贴板、写入文字、注入 Ctrl+V、异步恢复剪贴板
→ 本地历史；符合条件时追踪插入后的修改并提交纠正反馈
```

图中箭头是代码连接关系，不是本次录制到的运行轨迹。

| 问题 | 观察到的客户端证据 | 可以作出的推断 | 仍然未知 |
| --- | --- | --- | --- |
| 怎样开始/结束 | JS01–03：模式事件、录音/精修状态、Esc/取消、600ms 长按分支。长按分支会停止并提示只需轻按 | 当前可见流程偏向轻按开始、再次轻按结束；状态名不能证明按住说话可用 | 实体快捷键默认配置、各应用 hook 行为与所有状态可达性 |
| 怎样采音 | JS04–08：getUserMedia、AudioContext 请求 16kHz、实际读取 sampleRate；Worklet 每 1024 个 Float32 样本移交，多通道均值，再转 PCM16/WAV | 捕获与 UI 调度分开，并按实际采样率处理 | 真实设备接受的采样率、掉帧、权限体验与延迟 |
| 怎样传输 | JS09–15：默认约 3 秒分块；Opus worker 的顺序队列；WebSocket `/ws/rt_voice_flow`；停止后的 Promise.race 与延迟 HTTP `/ai/voice_flow`，取消与去重 | 用实时短块减少等待，以整段请求容错；处理在云端路径中完成 | 后端 ASR/LLM 型号、提示词、内部算法、网络实测与质量 |
| 怎样上屏 | JS16–18 连接 renderer IPC、main Koffi 与原生 insertText；原生 REA 证实剪贴板与 Ctrl+V 注入 | 可以适配多种接受粘贴的控件，也可能受到焦点、权限与剪贴板竞争影响 | 真实应用覆盖率、富文本与剪贴板格式恢复是否全面 |
| 怎样使用上下文 | JS19–24：应用/输入/选区/可见内容/前后文采集、组织策略与字段裁剪、加密及兼容回退分支 | 上下文为输出适配提供输入；存在客户端控制路径 | 默认账户配置、所有敏感控件的保护完整性、服务端保留与解密 |
| 怎样个性化 | JS25–28：插入后最长 15 秒编辑追踪，小幅纠正经 `/user/traits` 提交，响应含 auto_add_dictionary；另有词典 CRUD | 修改反馈可以驱动术语个性化；词典决策至少部分在服务器 | 提词算法、门槛、如何参与识别、是否涉及训练 |
| 怎样保留历史 | JS29–36：SQLite history、userData/Recordings writer、清理期限及独立云同步接口 | 本地历史与云同步是分开的机制 | 用户实际设置、异常清理完整性、云端实际删除情况 |

原生上屏的关键位置：导出 `insertText` 在 `0x18000f520` 跳转到 `0x18000dfd0`；后者通过 `0x18000bc80` 注入 Ctrl、V 的按下/释放。该函数以 `SendInput` 返回 4 为成功条件，**这不是目标文档已经收到文字的提交回执**。反编译是工具恢复的伪代码，不是原作者源码。

当前官方 [Data Controls](https://www.typeless.com/data-controls) 声明采用云端处理、有限上下文，并对服务端保留/训练作出承诺。这是厂商政策声明；本轮客户端静态分析不能独立验证服务端是否履行这些承诺。包内本地录音写入路径也不能被扩大成对服务端保留的观察。

## 3. 实际 REA Evidence 索引与覆盖限制

| Evidence ID | 含义 | 保存位置 |
| --- | --- | --- |
| `ev_b62584c885bcd80a47938efa4d6cef9cbeffc84ecf53b6dc952638829b544089` | 安装包 artifact/PE 身份，未展开 NSIS 子项 | `rea-package-evidence.json` |
| `ev_5f15abe668e7e3af2f94b440307cbbdf9aa8212853393b7a5b89b4a22be617e7` | 安装包 PE 资源树 | 同上 |
| `ev_2fc11dd919f182b5fe45b4b38d7adf630a56100380c155ee25bbc424897a362c` | 原 ASAR 的选定入口 JS 分析 | 同上 |
| `ev_0f2240b61c703a25d7e34a7579d89676d89fe9d9fbfcf313cb6999797b45ae2a` | 原 ASAR 分析摘要：partial | 同上 |
| `ev_c0c7b1b3ee818279958421890046b7948638f8d3a0f44b4d77292321f4ec56cf` | 原生 insertText 伪代码 | [独立原始记录](artifacts/typeless-20261023/input-helper-insert-evidence.json) |
| `ev_f0acb678d8427f34c2ea1bb7f082366c3de905ce56279841406775e58fe38ec4` | 原生 Ctrl+V 的 SendInput 伪代码 | [独立原始记录](artifacts/typeless-20261023/input-helper-paste-evidence.json) |
| `ev_3c4b4fe478933348f02b035ec2e0b1cb969123abf8b3dfc8f80835f455e630bd` | 可读衍生 JS 目录的 REA 分析 | `rea-derived-evidence.json` |
| `ev_51243b267fb471024f15d554213d7db691331532e1302ef2d196924e6910ed4f` | 衍生分析摘要：partial | [小型摘要](artifacts/typeless-20261023/rea-derived-summary.json) |

大体积记录在 `artifacts/typeless-20261023/`，`rea-complete-evidence.json` 包含原包与原生分析的 14 条记录；其名称表示这些 Evidence 的完整导出，不表示应用已被完整理解。原生会话已经关闭并保存 `input-helper-analysis.snapshot.json`。

原 ASAR 有 11,176 个成员；本次静态文本提取 94 个，REA 分析选定的 5 个 JS 入口。衍生 JS 分析识别了 112 个字面量 IPC 名称，但仍报告 `partial`、语义截断和未解析表达式。`keyboard-input:insert-text` 的自动 trace 未命中，是工具未贯穿部分枚举映射；不能据此声称该功能不存在。JS17/18 与 native 的连接是有原字节定位的人工静态复核。

没有获得服务端代码、真实网络响应、原应用的音频录制、性能或跨应用上屏结果。报告不声称恢复全部客户端、后端或原始源码。

## 4. 对当前输入法的建议

这些是根据现有项目作出的工程建议，不是 Typeless 的已证实实现。

1. **在独立进程增加语音通道。** 保留当前 WindowsPinyin、个人记忆、左右键与标点逻辑。不要把麦克风、音频编码、模型加载或网络请求放入注入各应用的 TSF DLL。当前发布构建使用 WindowsPinyin，而不是旧 Lexicon/PinyinEngine；本次不切换任何拼音底座。
2. **转写与改写分开，先可见确认。** 默认展示原文与轻整理结果，失败保留原文。不能靠任意删除重复、否定或修正语气来冒充智能精修。翻译、语音命令与执行外部动作应作为另外的能力，不能直接根据模型输出执行。
3. **正式接入复用事务原则，另建语音提交语义。** `TextService.cpp` 的 CCommitSession 检查 pending id、epoch、焦点、可编辑状态，写入成功后才清理/学习；鼠标候选另有锚点复核。语音需要自己的会话、目标上下文、一次性提交凭据及写锁内复核。不能用任意广播文本，也不能直接借用候选确认去触发拼音学习。
4. **权限在采集之前判断。** 既有 learning policy 决定是否学习，不等于用户同意录音、读前后文或向服务发送文字。首版无须读取窗口正文、桌面、剪贴板或真实学习表。未来上下文功能需要独立触发和审核。
5. **术语词典独立且可撤回。** 先做用户显式维护的纠正表；不要把整段口述写进拼音词频或 Store。词典替换应预览，替换链不能反复递归生效。
6. **新功能先作为可审样件。** 现有候选皮肤、字号、设置和安装保持原样。新面板的视觉与正式接入仍应遵守项目的逐项审核规则。

源码说明：当前磁盘 WindowsPinyin.cpp 还存在以宏控制的 desktop::Converter 分支及 WinRT 回退；本报告不把“只用公开 API”当作当前源码结论，也不据源码存在推断实际安装已部署该分支。新语音功能保持这条通道不变。用户已知的拼音候选准确性问题仍未在本次修复。

## 5. 已构建的独立语音样件与验证

样件位于 `proposals/voice-assistant/`，以本地 [whisper.cpp](https://github.com/ggml-org/whisper.cpp) 与多语言 base 量化模型构建离线识别通道。可选实验润色使用本机 llama.cpp 与 [Qwen2.5-0.5B-Instruct-GGUF](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF)，仅连接 loopback；它没有复用 Typeless 的私有协议、服务或代码。

依赖版本、固定下载地址、大小、SHA 与许可证分别保存于样件的 `dependency-manifest.json`、`local-polish-dependencies.json`、`licenses/`。所有模型和运行库都在样件目录，没有全局安装。

已取得的真实运行证据：

| 实验 | 实际结果 | 证据边界 |
| --- | --- | --- |
| 系统合成中文 WAV → whisper-cli | `請把會議安排在明天下午3點。不要刪除任何文件。` | 真实离线识别，保留否定句；不是真人准确率测试 |
| 系统合成英文 WAV → whisper-cli | `This is a local voice input test. Please keep the original text.` | 真实离线识别；不代表各种口音、噪声或设备 |
| 合成中文 → 本机 Qwen 润色 | 模型只返回会议安排句，删除了“不要删除任何文件” | **真实失败**；保留失败记录，不用提示词调参把它包装成通过 |

原始合成 WAV 与识别日志在 `artifacts/typeless-20261023/asr-validation/`，润色失败在 [local-polish-validation.json](artifacts/typeless-20261023/local-polish-validation.json)。所以默认采用轻整理；小模型只能作为实验候选，人工确认不可省略，有限规则拦截也不能保证所有语义不变。

最终样件是独立 x64 WinForms 应用：[MnemosyneVoice.exe](proposals/voice-assistant/MnemosyneVoice.exe)，[使用说明](proposals/voice-assistant/README.md)，源码 `VoiceAssistant.cs` 与构建脚本同目录。它提供：

- 显式开始/停止录音，最长 60 秒；窗口内 F8 切换、Esc 取消，没有全局 hook。
- 有界 PCM WAV 导入、本机 whisper-cli 异步识别、中文/英文/自动语言。
- 只读原文与可编辑结果、原样/轻整理、可选简体转换。
- 用户显式维护的独立术语词典；最长匹配、单次扫描，不读改拼音学习表。
- 用户确认复制，Ctrl+Enter 同效；不注入其他应用，不把复制当作上屏成功。
- 会话代次避免旧结果覆盖；取消/正常关闭停止自身识别进程，并等待临时音频清理。
- 可选实验本机 AI，有界请求与响应、禁重定向、取消，以及有限的否定/数字/长度拦截；默认轻整理。

最终应用验证结果保存在 [prototype-validation.json](artifacts/typeless-20261023/prototype-validation.json)：**20 项文本/格式边界自测 + 10 个集成/清理检查通过**。集成检查包含真实应用调用中英文 Whisper、实际取消与原生窗体关闭清理，以及明确标成 fixture 的 HTTP 回显、否定删除、重定向、超大响应与停滞响应取消。fixture 不等于真实模型的质量测试。

应用还实际调用过本机 llama.cpp/Qwen，同一句合成文本在应用提示下完整返回，见 [real-polish-app-validation.json](artifacts/typeless-20261023/real-polish-app-validation.json)。这没有消除首轮原始模型删除否定句的失败，不能据一个通过例子声称精修可靠。

实际识别曾暴露中文绝对模型路径加载失败，最终改为 Unicode 工作目录配合 ASCII 相对参数。最终便携包在含中文与空格的新目录解压运行，真实识别与取消通过。最初应用验证失败记录也保留在 `prototype-validation-initial-failures.json`，未改写成通过。

核心便携包：[MnemosyneVoice-Preview-x64.zip](artifacts/typeless-20261023/MnemosyneVoice-Preview-x64.zip)，**60,594,895 字节**，SHA256 `cc443fa87ca28ac49504f859489bda6214519461443ac676c316a5e5ad44fb67`。23 个归档成员，其中 21 个来源文件逐项哈希复核，另含依赖子集与便携清单。解包运行证据在 [portable-validation.json](artifacts/typeless-20261023/portable-validation.json)。包内不含 Typeless 代码、用户数据、正式 TSF 文件或实验 LLM 权重；只需解压，启动其中 EXE。

完整项目目录已备有实验 LLM 及手动启动脚本；核心便携包缺少该模型时会禁用相应按钮。服务不会自启动，本次合成测试的服务进程均已退出。

样件默认尺寸与最小窗口已视觉检查：[默认预览](artifacts/typeless-20261023/voice-preview.png)、[最小窗口](artifacts/typeless-20261023/voice-preview-compact.png)。截图使用合成语音识别所得文字设置示例状态，没有启动麦克风，也不是 Typeless 运行截图。

本次构建完成的是可试用的独立语音输入通道；没有实现云同步、翻译、语音执行命令或正式 TSF 自动上屏。真人麦克风、噪声环境、所有应用及多实体屏仍未验收；正常清理不等于强制结束或断电后不会遗留临时文件。现有拼音准确性问题不在本次修复范围内。

## 6. 不变性与复核

`ime-baseline.json` 在本次独立样件工作期间捕获 12 个正式源码/配置文件、5 个实际安装文件的哈希，不涉及学习表。它只能比较这批记录，不能倒推此前版本状态或改动来源。

[evidence-validation.json](artifacts/typeless-20261023/evidence-validation.json) 保留 **53,374 次检查、8 组中 7 组通过** 的真实结果。原包、94 个文本成员、36 条摘录、5 个衍生映射、REA 原生记录/partial 覆盖与依赖校验通过。基线组存在 3 个失败：安装的 `MMfreeWebUI.exe`、`MMfreeSetup.exe`、`tip_x64.dll` 与先前记录不符；12 个正式源码/配置及安装 HTML/config 匹配。预期/实际哈希在 [baseline-mismatches.json](artifacts/typeless-20261023/baseline-mismatches.json)，**没有修改基线让检查通过，也不能把这些比较说成“全部安装文件未变”**。

本任务的写入集中在独立样件、证据和报告，没有执行部署、安装器、注册或重载现有输入法；此哈希差异本身不能确定发生时间与操作者。

复核只运行我们的验证脚本，不执行 Typeless：

```powershell
& 'C:\Users\24122\.cache\codex-runtimes\codex-primary-runtime\dependencies\python\python.exe' tools/verify-typeless-evidence.py
```

重新提取、重新解码不是阅读报告的必要条件。完整定位证据、派生映射、工具返回局限和失败记录都保留在独立 artifacts 目录，避免把推断扩张成观察。

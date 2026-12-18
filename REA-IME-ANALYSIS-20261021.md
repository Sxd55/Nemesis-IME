<!-- WINDOWS-TYPING-FOUNDATION-20261021 -->

2026-10-21：用户要求放弃旧打字基础，正式构建已转 Windows 公有 `TextConversionGenerator(zh-Hans)` + 本机 `MsSpell` 英文识别。`PinyinEngine.cpp/Lexicon.cpp` 和项目基础词库退出正式候选路径；旧源码/原词库/包保留归档，新扩容库未启用。单字读音表仅做消费边界验证，完整覆盖优先，同组保留系统顺序；个人强偏好独立。新三表 `tip_windows_readings.tsv / tip_windows_words.tsv / tip_windows_context.tsv`，旧三表未读改或自动迁移。V1 首选294→441/500（整句55→134/150、简拼46→59/75、混拼31→59/75），V2有效不重合100→134/148，均已见合成回归；15条首选退步保留。查询p95变慢，不声称端到端或完整微软拼音等效。159后端、17接入、50提交、63编辑、15焦点、32标点、16撤销观察、6后台ASan及发布DLL30轮通过。新包 `2026.10.21.4 / windows-conversion-preview-1`，15234184字节，SHA256 `37d62826adfbb2c0d8b0bb4a347a0ea669b098d427019d341c900d5ddece0e06`；8文件/manifest/许可资源通过。28视觉源不变，保留预设、设置布局、九音·泉影。**未安装/部署新包；安装目录当前为.3 / rea-caret-sync-1，5文件前后不变**；真实第三方应用、实体多屏、长期自然学习与完整Windows状态承接继续待验。详见 `WINDOWS-TYPING-FOUNDATION-20261021.md` 与 `artifacts/windows-engine-20261021/results.json`。

以下保留原阶段记录；与本节冲突的旧引擎/版本状态以本节为准。

# REA 安装、微软拼音证据与 Mnemosyne 修复

2026-10-21。新增 build `rea-caret-sync-1` / 文件版本 `2026.10.21.3` 已完成源码修复、隔离测试和封包；未执行安装器或部署。现已完成三份微软组件26个函数的专项静态分析，40条Evidence经当前REA MCP校验。详细地址、行为、限制和本轮鼠标光标修复见 `REA-NATIVE-FINDINGS-20261021.md`；不声称完整重建微软引擎。

## 1. 已接入 Codex 的 REA

- 安装并核对 `rea-agents 6.7.0`，入口 `C:\Users\24122\AppData\Roaming\npm\node_modules\rea-agents\scripts\rea.mjs`。
- REA 官方 setup 已添加 `C:\Users\24122\.codex\config.toml` 的独立 `mcp_servers.rea` 项，保留其他配置并生成 `.rea.backup`；配套技能安装在 `C:\Users\24122\.agents\skills\reverse-engineer-anything`。
- `rea doctor --client codex --skill` 返回 healthy；本地 MCP 客户端实际连接到 REA 6.7.0 并枚举 **207** 个工具。此处健康结论只覆盖客户端配置与技能，不表示反编译引擎已可用。
- 当前已打开的 Codex 会话不会自动补入新 MCP 工具；新会话/重新连接后加载。为继续本轮，使用 `tools/rea-mcp-evidence.mjs` 直接连接同一个本地 REA MCP 服务，没有伪造工具结果。

安装记录：`artifacts/rea-20261021/install/setup-plan.json`、`setup-applied.json`、`doctor-codex.json`；实际 MCP 工具清单为 `artifacts/rea-20261021/mcp-tools.json`。

依据：[REA 官方仓库](https://github.com/morluto/rea)、[Codex MCP 官方说明](https://developers.openai.com/codex/mcp)。没有安装来源不明的替代反编译器，没有修改 Codex 审批策略。

## 2. 本机 Windows 自带输入法在哪

简体中文组件目录为 **`C:\Windows\System32\InputMethod\CHS`**，共享组件目录为 **`C:\Windows\System32\InputMethod\SHARED`**。

| 实际文件 | 本机版本 / 证据 | 能确认的事实 |
|---|---|---|
| `CHS\ChsIME.exe` | 10.0.26100.9278，892,928 字节 | 本机微软中文输入法可执行组件；Microsoft Windows 签名有效 |
| `CHS\ChsPinyinDS.dll` | 10.0.26100.9549，749,568 字节 | 本机拼音组件；Microsoft Windows 签名有效 |
| `SHARED\ChxUserDictDS.dll` | 204,800 字节 | 本机共享用户词典组件；Microsoft Windows 签名有效 |

`ChsPinyinDS.dll` SHA256 为 `9c339330fd989784ae0b9809f9f587fcfbff0833532c3b2d0c7878c373b95f60`。完整十个 CHS 文件的版本与哈希见 `artifacts/rea-20261021/windows-components.json`，签名核验见 `windows-signatures.json`。

语言配置含 Microsoft Pinyin 的 TIP/profile：`{81D4E9C9-1D3B-41BC-9E6C-4B40BF79E35E}` / `{FA550B04-5AD7-411F-A5AC-CA038EC515D7}`，也含本项目。语言列表首项是 en-US，默认输入法 override 为空；这些记录不能证明当前前台软件正在用微软拼音，因此本报告称其为“Windows 自带微软拼音”，不把它说成已经核实的当前活动输入法。原始记录为 `windows-languages.json`、`windows-profile.json`。

## 3. REA 已取得的原始证据与尚缺的部分

REA `inspect_pe_resources` 已直接读取本机 `ChsPinyinDS.dll`，识别为 x86-64 PE32+，取得完整资源目录。其 RT_VERSION 资源的文件偏移为 **737376**，长度 **948**，资源内容 SHA256 为 `d64ad43bf92f63e083c613f1d9054cd4b62e7e93ea36208a17f5e051c108232d`。

- 原始结果：`artifacts/rea-20261021/chs-pinyin-resources.json`。
- REA Evidence ID：`ev_b0c512e1cb948f01b08aecce2ed95c4975b9b0a7fccc5e0ad0c3db971f4ed983`。
- provider：`rea-pe-resources`，authority：`shipped-artifact`，confidence：`observed`。

这证明分析对象和资源位置可复核，**不证明候选召回、排序、学习公式或按键调用链**。另有 MSVC 导入/导出表留档；普通工具的输出没有冒充 REA Evidence。

Ghidra 12.1.4现已完整取得569,649,598字节，官方SHA256 `ddac49f903da9d5bac833e5cc79395098b9c33cfd3279be5f31bd00387d2d4db`一致；微软JDK21.0.12.1亦通过完整官方摘要。两者仅解压到调查目录，REA独立配置已备份并写入环境路径，其他Codex设置解析后不变。

早期 `provider_unavailable` 和受限临时目录权限失败是历史诊断。续传及独立原生分析成功后，REA已实际分析 `ChsPinyinDS.dll` 11个、`ChxUserDictDS.dll` 8个、`ChsIME.exe` 7个函数；三包共40条记录已由当前连接的REA MCP导入验证。所有自建原生会话已关闭，未执行目标组件。

已观察到有界多路径解码、条件上下文重排、历史分支、词条插入/索引、映射文件刷新及选区处理。微软公开PDB仅辅助按RVA标注名称；GUID/DBI age匹配而Info age不同，未假称完整PDB身份相同。26函数索引、逐项Evidence及未知边界见 [函数级证据报告](C:/Users/24122/Desktop/输入法/REA-NATIVE-FINDINGS-20261021.md)。这些静态结果不证明完整私有评分、实际调用路径或长期准确率。

## 4. 本轮对齐的打字操作

微软[简体中文输入法官方说明](https://support.microsoft.com/en-us/windows/hardware/input-devices/microsoft-simplified-chinese-ime)规定上下键移动候选、左右键移动输入插入位置、空格确认高亮候选、Enter 保留字母、Esc 取消。原项目把左右键用于横排候选切换，而且只能在拼音末尾追加/删除。

本轮独立实现：

- **左右键编辑拼音位置，上下键选候选**，跨页行为一致，不再随皮肤的横竖排版变化。
- 在拼音中间插入字母/隔音符，Backspace 删前字、Delete 删后字；补齐 Home/End。后三键是本项目的一致性选择，不称为该网页逐项规定。
- 自动分隔符与用户原始输入的位置分别映射；只移动光标时不读正文、不重写组合串，保留焦点/代次/失败复核。候选窗仍不增加拼音栏。
- 方向键或翻页选中非全局首选后按空格，正确记为**主动改选**；直接接受首选仍为弱证据。修复与已有精确撤销联动。

同一组七个新增行为用例：冻结旧源码 **0/7**，修正后全部通过；扩展为 **45/45 ASan**。另有15焦点、50提交、32标点 ASan 回归。详见 `REA-TYPING-KEYS-20261021.md`、`artifacts/rea-20261021/typing-keys/final-verification.json`。

续阶段补修：先成功显示 `ni'hao`，鼠标点在 `n` 后输入 `w`，旧版仍在尾部插入。现在只在同一上下文、代次、已发布原始/显示映射及折叠选区可核对时同步内部位置。自动隔音符前后映射到同一原始边界，显式隔音符保留；同步只读范围几何，普通末尾输入不逐字符遍历。冻结同52项45过7败，最终63项ASan通过；见新专项报告。

## 5. 其他输入法的本地记忆研究与实际修复

研究对象为 Rime `librime`，固定提交 `1b3417d2b6a11b5e50e0e1fa9dc396056aa11dce`。原始五份文件、BSD 许可证和 SHA256 清单保存在 `artifacts/rea-20261021/memory/rime/`。

- 提交路径收集片段后进入 `CommitEntry::Save` / `Memorize`。
- 用户项保存提交次数、动态权重和 tick，查询按使用事件差衰减；tick 不是经过的天数。
- 删除可用负提交数表示；部分后端支持短期事务撤销，不能泛化为所有配置。

源码位置、限制及固定链接见 `REA-MEMORY-20261021.md`。没有运行 Rime、读取其用户词库或复制实现代码进正式产品。

以此检查本项目已有的“主动纠正优先”策略，复现**容量保留与候选排序不一致**：默认5000条容量满时，许多高次数默认接受记录能把刚主动纠正的词挤掉。现按主动证据、最近主动时间，再按原次数/时间保留；原有老化、弱证据门槛、计分及文件格式保留。

同一容量测试从 **5/12 → 12/12**；含管理/快照/跨渠道忘记/实际候选排名共 **50组 ASan** 通过。2/4/8实际子进程合计 **70,000事件** 精确合并通过。隔离候选轨迹仍是“诗”第13→主动选择后第1→撤销/忘记/清空后第13。这证明指定闭环，不是自然长期平均改善或真实全应用验收。

## 6. 最终回归与安装包

| 检查 | 本轮结果 |
|---|---|
| 最终打字编辑 / 焦点 / 提交 / 标点 / 观察撤销 | 63 / 15 / 50 / 32 / 16 ASan，通过 |
| 本地记忆专项及相关回归 | 上一阶段50组ASan及70,000事件通过；本续阶段Store未改，未冒充新跑结果 |
| 新发布 DLL | 30次加载/卸载与实际按键回调通过 |
| 已见冻结 V1/V2 | 上一阶段500+160条排名不变；本续阶段未改引擎评分，未重算为新收益 |
| 已审外观、设置、品牌、原词库等 | 28份文件哈希不变 |
| 安装包 | 8个内含文件与发布文件逐字节一致，管理员清单通过 |
| 实际安装 | 5个安装文件及3个白名单选项前后不变；未部署 |

当前原库 V1 首选仍294/500；本轮不把既有提升算作新的 REA 收益。此次1500/480次纯引擎查询 p95 为8.12/7.58ms，受轮次环境影响，不宣称提速或端到端响应达标。两个冻结集合已见，只作回归；新词库仍未晋级。

新包：`dist/MMfreeIME-Setup.exe`，公开版本 **2026.10.21**、文件版本 **2026.10.21.3**、build **rea-caret-sync-1**，15,798,408字节，SHA256 **`3a0bf6abe648b7a872e89076b2d51371a9bc6ef93565622572e563748b8715ab`**。旧`.2`包保存在 `artifacts/rea-20261021/caret-sync/release-before/`，更早包仍在原留档目录。

最新核验为 `artifacts/rea-20261021/caret-sync/results.json`、同目录安装包/manifest/发布DLL日志与 `runtime-before.json` / `runtime-after.json`；此前根目录JSON保留原阶段含义。测试不打开真实学习表、不采集实际输入、不联网发送输入内容。

## 7. 下一步必须继续验证

Ghidra依赖和26函数专项已完成。下一阶段应补真实软件输入基线，必要时沿现有Evidence继续跟进具体函数；未观察到的私有评分与记忆机制保留未知，不据静态分析宣称商业准确率一致。

新包尚未部署，真实记事本/浏览器/抖音/Word、富文本鼠标预编辑定位、实体多屏与长期自然学习仍未完成本轮验收；已有合成 COM 和进程测试不能代替。已批准的预设、设置中心和九音·泉影 Logo 保留，云模型和公共热词未加入。

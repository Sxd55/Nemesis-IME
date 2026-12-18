# 微软输入法函数证据与本项目对照

2026-10-21，REA 6.7.0 / Ghidra 12.1.4。已完成本机三份微软组件的 **26个函数专项静态分析**，不是微软整个输入法的重建，也没有运行微软输入法做候选准确率或长期学习比较。当前项目包为 **2026.10.21.3 / rea-caret-sync-1**，源码与受控测试完成，未安装部署。

## 可直接核对的证据

输入法目录：`C:\Windows\System32\InputMethod\CHS`；共享词典组件：`C:\Windows\System32\InputMethod\SHARED`。

| 对象 | SHA256 | Ghidra发现的函数数 / 本次分析数 |
|---|---|---:|
| ChsPinyinDS.dll | `9c339330fd989784ae0b9809f9f587fcfbff0833532c3b2d0c7878c373b95f60` | 2295 / 11 |
| ChxUserDictDS.dll | `4e3a9fd39dc5ae42dc9f1c506de41be7c26981683f685acbae1731fc80c79fc9` | 811 / 8 |
| ChsIME.exe | `5e0d708abada311f3b501a658d6b382877146ce2eb4f6270411833b97146aff9` | 1050 / 7 |

“发现的函数数”是该分析器的静态函数库存，包含外部/桩等条目，不是所有真实功能的数量。26份函数记录均含地址、分析体范围、反编译、汇编和静态引用；虚调用、恢复类型与实际运行路径仍有限制。

- [完整函数索引](C:/Users/24122/Desktop/输入法/artifacts/rea-20261021/native/function-index.json)：每个函数的地址、辅助符号别名、Evidence ID和所属证据包。
- [拼音证据包](C:/Users/24122/Desktop/输入法/artifacts/rea-20261021/native/pinyin-evidence-bundle.json)：21条记录。
- [用户词典证据包](C:/Users/24122/Desktop/输入法/artifacts/rea-20261021/native/userdict-evidence-bundle.json)：10条记录。
- [按键与编辑证据包](C:/Users/24122/Desktop/输入法/artifacts/rea-20261021/native/ime-final-evidence-bundle.json)：9条记录。

这40条记录已通过当前连接的 **REA MCP `import_evidence_bundle`** 验证，结果见同目录 `connected-*-validation.json`。工具导出的 unknowns=0 只是没有额外注册的 unknown 记录，不表示微软算法没有未知部分。

函数名来自微软官方符号服务器的公开PDB，按PE的RVA关联到Ghidra地址；Ghidra仍保留自己的 `FUN_...` 名，没有注入PDB或修改分析数据库。三份PDB的GUID和DBI age均匹配PE声明，但Info age=3、PE/DBI age=1，因此没有标成完整PDB身份逐字段一致。编译器折叠到同一地址的多个符号全部保留，不能把一个短桩解释成唯一功能。原始PDB身份、哈希和URL见 `artifacts/rea-20261021/symbols/manifest.json`。

## 实际看到的工作方式

下表中的地址是分析装载地址，不是任意正在运行进程的地址。DLL基址为 `0x180000000`，EXE基址为 `0x140000000`。表中的友好名称是上述公开PDB的辅助别名，行为结论来自同地址的代码观察。

| 环节 | 本次代码观察 | 地址 / 原始记录 |
|---|---|---|
| 输入转候选 | `UpdateCandidate` 先更新匹配/增量状态，逐位置生成和过滤候选；在条件分支内调用格网解码、路径合并、英文合并，最后调用排名入口。不是只查一次整串词典 | `0x18003bea0`；[pinyin-update-candidate.json](C:/Users/24122/Desktop/输入法/artifacts/rea-20261021/native/pinyin-update-candidate.json) |
| 整句多路径 | `DecodeLattice` 对两个解码器传入的路径预算分别夹到15；`Decoder::GetPath` 将节点、连接和累计浮点评分结合，用有界队列保留路径。15是这些调用的路径参数上限，不能说成输入法只给15个候选 | `0x180036a78`、`0x180042a44`；`pinyin-decode-lattice.json`、`pinyin-lattice-paths.json` |
| 上下文重排 | `RerankCandByContext` 只有在输入长度、上下文及候选标志满足条件时进入；比较浮点评分和阈值后修改所选候选标记。具体特征、词典内容和完整评分意义未还原 | `0x18003b128`；[pinyin-rerank-context.json](C:/Users/24122/Desktop/输入法/artifacts/rea-20261021/native/pinyin-rerank-context.json) |
| 选词历史 | `ChsPinyinDS::AddHistory` 检查初始化/开关及候选属性，依据两字节元数据分到 `LearnFromSentence` 或 `AddWordToHistory`；没有证据把这两个字节直接等同于本项目的主动/默认强弱分类 | `0x18000f5f0`；[pinyin-add-history.json](C:/Users/24122/Desktop/输入法/artifacts/rea-20261021/native/pinyin-add-history.json) |
| 字与读音对齐 | `AddWordToHistory` 逐个解析空格分隔的读音，检查有效ID及数量是否对应文字长度，再依模式进入相应历史/词条处理。失败可提前返回 | `0x18004cf7c`；`pinyin-add-word-history.json` |
| 新增与已有项 | 共享词典 `AddHistory` 查询文字及读音ID后，依据结果数量进入新增或已有项虚调用分支；具体运行时虚调用目标仍未完全解析。`UserDictionary::AddLemma` 则实际调用新增、索引维护及刷新入口，失败分支恢复部分计数 | `0x1800071a0`、`0x18000da40`、`0x18000ff78`；`userdict-add-history.json`、`userdict-add-lemma.json`、`userdict-insert-lemma.json` |
| 何时保存 | `UserDictionary::Flush` 调用 `FileMapping::FlushAll`；后者直接调用 `FlushViewOfFile`，失败取得 `GetLastError`。该函数不能证明整个记忆系统断电耐久、三表原子或不存在其他保存路径 | `0x18000efc0`、`0x180017f8c`；[userdict-delayed-write.json](C:/Users/24122/Desktop/输入法/artifacts/rea-20261021/native/userdict-delayed-write.json)（历史文件名，实际为同步映射刷新，不是延迟任务） |
| 删除的范围 | 本共享DLL的 `RemoveLemma` 所在折叠入口返回 `0x80004001`；但拼音DLL另有 `SetDeletedCand` 分支处理删除标记。因此不能说“微软没有忘记功能”，也不能混同所有词典的删除语义 | `0x180010c20`、`0x180050958`；`userdict-remove-lemma.json`、`pinyin-delete-candidate.json` |
| 按键与选区 | `OnKeyPressed` 整理修饰键并转交输入接口，再根据结果设置是否处理按键；`OnSelectionChange` 单独转交选区变化。`SetSelectionFromCaretPosition` / `SetSelectionToComposition` 各有范围构建与失败分支，不把候选导航和文档选区当成一个状态 | `0x1400153f0`、`0x1400157f0`、`0x1400162f0`、`0x1400164a0`；`ime-on-key-pressed.json`、`ime-on-selection-change.json`、`ime-selection-*.json` |

`GetCandidates` 的完整函数报告超过MCP单条响应预算；结果没有被截断丢弃。已按工具提供的 retained Evidence 读取完整58,582字符伪代码，覆盖 exhausted=true，并导入完整证据包。原Evidence为 `ev_5bf64020eedefb7830978ce461e2fac6f2dc161ec61d6187fd0947d6154eeff1`，分页记录为 `pinyin-get-candidates-page.json`。

关键Evidence：多路径 `ev_5e3c0d23599da87c500471d8c71f00456be8b94ca3037c40a67d5d9197de1482`；上下文 `ev_9434a556a389a9be520e89f1da33bb6837abf9ae21064c79e4c88cc566551e62`；历史 `ev_e8df761aed96d4e12f3eba95f68f1f6a4438072b5bbcb0c8a265d554206884b8`；映射刷新 `ev_dcb90500126e2095ef1f665809a6ff410db707e2b7fb3102a0834f0faebc8e85`。其余见函数索引。

## Mnemosyne怎样对齐

| 可用的工程原则 | 本项目现状与本轮结果 |
|---|---|
| 按键、文档光标、候选高亮分别管理 | 已在上一build完成左右移动拼音位置、上下选候选、中间插删。本轮再修复鼠标改变正文拼音光标后，下一键仍使用旧内部位置的问题 |
| 组合输入需要多路径与预算 | 已有有界简拼/混拼召回、词组合DP、7/105请求预算及不可变基础缓存。没有照搬微软的15路径常量或未知评分参数；本次未改引擎评分或词库 |
| 重排不能不加条件覆盖基础匹配 | 本项目已有完整词/混拼/组合分层和上下文不跨模糊层级提升；微软观察说明存在条件重排，但未证明其采用同样分层公式 |
| 学习、查询、删除、保存要有各自边界 | 保留成功上屏后才学习、主动/默认强弱、精确receipt撤销、generation/epoch防复活和后台快照。上一build已按Rime公开源码研究修正容量保留，当前继续保留该修复 |

本轮没有把微软反编译代码复制进产品，也没有更换预设、设置中心、九音·泉影Logo或568,707词原库。微软的完整私有权重、学习次数阈值、退化/纠错行为和跨应用自然学习效果仍未知，不能据这些函数声称整体准确率相同。

## 本轮新增修复和测试

复现：先输入 `nihao`，正文显示 `ni'hao`；鼠标把插入点放在 `n` 后，再输入 `w`。旧实现得到 `nihaow`，期望 `nwihao`。在自动隔音符前后点击、显式隔音符、Backspace、Delete和从Home回到末尾也有同一缺口。

现在只在已成功显示的本地组合串上保存原始/显示位置映射。在下一键前的同步只读TSF会话中，确认同一焦点、可编辑上下文、代次、折叠选区和范围长度，再把选区映射到原始输入。自动隔音符前后对应同一原始边界，显式隔音符保留为原始字符。只走范围几何，不读正文或邻文；普通末尾连续输入不逐字符遍历。

这不是鼠标命中全应用的实测。非折叠选区替换、范围不可用或范围/原始输入不同步时不采纳该映射，沿用既有处理；外部改写了相同长度组合文字的情形未由几何校验覆盖。

| 检查 | 结果 |
|---|---|
| 同样52项，冻结旧源码 | 45通过，新增7项失败；保存了源码、独立EXE及可重建入口 |
| 修复后及边界/隐私/末尾路径，ASan | **63/63** |
| 焦点 / 实际生产提交 / 成对标点 / 文档观察撤销，ASan | **15 / 50 / 32 / 16** 通过 |
| 新发布DLL | **30**次加载卸载和实际修饰键回调通过 |
| 包内容 | **8**项内容哈希一致，管理员manifest通过 |
| 已批准资源 / 实际安装目录 | **28**份文件哈希不变；**5**个安装文件及设置白名单前后不变 |

本地记忆上一阶段的50组ASan、70,000多进程事件及V1/V2候选回归仍是上一build的结果。本续阶段没有改评分/记忆Store，不重新把旧结果算成新收益。真实记事本、浏览器、抖音、Word以及多实体屏和自然长期学习仍未完成验收。

测试记录：[caret-sync/results.json](C:/Users/24122/Desktop/输入法/artifacts/rea-20261021/caret-sync/results.json)。旧源码固定在 `caret-sync/baseline/`，`build-caret-sync-baseline.cmd` 可重现7项失败；当前测试入口为 `build-composition-editing-test.cmd`。这些测试使用生产TSF代码和合成COM文档，真实IPC/启动被隔离。

安装包：[dist/MMfreeIME-Setup.exe](C:/Users/24122/Desktop/输入法/dist/MMfreeIME-Setup.exe)，公开版本2026.10.21，文件版本 **2026.10.21.3**，build **rea-caret-sync-1**，15,798,408字节，SHA256 **`3a0bf6abe648b7a872e89076b2d51371a9bc6ef93565622572e563748b8715ab`**。旧 `.2` 包留档在 `caret-sync/release-before/`。本轮没有运行安装器、部署、关闭用户软件或读取真实学习表。

## REA依赖和接入结果

Ghidra官方包完整569,649,598字节，SHA256 `ddac49f903da9d5bac833e5cc79395098b9c33cfd3279be5f31bd00387d2d4db`；微软JDK21.0.12.1完整官方摘要通过。两者保存在 `artifacts/rea-20261021/install/runtime/`，未改变系统Java或代理设置。首次受限分析进程无法创建专用ACL快照，改在获准的独立分析进程中成功，未修改REA支持边界。

`C:\Users\24122\.codex\config.toml` 的REA独立环境项已写入这两个目录并备份为 `.toml.rea-runtime-20261021.backup`，其他设置解析后相等。新连接读取该环境；本轮辅助MCP已实际完成上述Ghidra分析，当前连接的REA工具也完成了三包40条Evidence导入校验。全部自建原生会话已关闭，目标二进制未执行。

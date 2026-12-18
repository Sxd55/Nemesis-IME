# 候选准确性：2026-10-23 实施与部署证据

**2026.10.23.1 / windows-desktop-conversion-1 已完成源码、受控测试、封包和实际安装目录更新。** 本轮接入当前 Windows 版本的桌面拼音本地转换入口，补齐候选正文、已消费输入及规范读音的读取。冻结 V1 首选从 441/500 提升到 443/500，V2 不变；这次改善有限，没有完成全部候选问题或微软输入法整体等效验收。

当前安装目录为 `C:\Users\24122\AppData\Local\MMfreeIME`。8 个文件与新包一致，仅重启项目候选辅助程序；没有运行安装器、修改注册或关闭用户应用。已经打开的应用可能仍持有旧 DLL，正常重开后才能加载新版。本轮未完成真实 Mnemosyne 应用输入、第三方富文本或实体多屏验收。

## 可复核的候选变化

同一冻结输入、相同预期答案、无个人测试偏好时：

| 输入 | 上一版公有接口底座 | 新版桌面入口 | 本轮结论 |
| --- | --- | --- | --- |
| `feiduichengjiami` | 首选“非堆成加密”，105 个候选中没有目标 | 首选“非对称加密” | 目标恢复并成为首选 |
| `zidchongs` | 首选“自动冲水”，“自动重试”第 2 | 首选“自动重试” | 混拼首选改善 |
| `lingzhishizhengming` | 首选“零只是证明”，105 个候选中没有目标 | 首选仍为“零只是证明”，“零知识证明”第 2 | 恢复目标，首选问题仍在 |

微软自带输入法的真实窗口观察与原始截图已保留：

- [非对称加密：微软候选窗口](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/native-windows-evidence/feiduichengjiami-0.jpg>) 显示带注音的“非对称(chèn)加密”。
- [零知识证明：微软候选窗口](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/native-windows-evidence/lingzhishizhengming-0.jpg>) 同样将“零只是证明”放在首位，“零知识证明”在第二位。
- [请等我重新登录输入的微软窗口观察](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/native-windows-evidence/qingdengwochongxindenglu-0.jpg>) 仍显示“卿等我重新登陆”等错误，不能把微软底座理解为每句都正确。

这些是自建空白 Win32 EDIT 测试窗口中的微软 profile 观察：只输入合成拼音，按 Escape 取消，没有选择候选提交。配套 JSON 用来核对窗口和活动输入法，实际候选内容以 `-0.jpg` 为证；`-1.jpg` 只含预编辑区域。它们不是新版 Mnemosyne 的真实应用输入验收。用户实体 Esc 中止桌面自动化后，本阶段未继续操作桌面或发送按键。

## REA 如何定位缺失能力

本机微软拼音组件目录为 `C:\Windows\System32\InputMethod\CHS`，转换框架为 `C:\Windows\System32\mtf.dll`。REA / Ghidra 分析与原始查询发现，公有 `TextConversionGenerator(zh-Hans)` 并未暴露相同的桌面候选集合。关键证据如下；地址仅用于静态定位，正式代码没有按 RVA 执行系统函数。

| 静态函数 / 地址 | 证据及结论 |
| --- | --- |
| ChsEM `GetMtfContextProp` / `0x180080f60` | [上下文证据](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/chsem-candidate-evidence.json>)，Evidence `ev_e11b76d9607a24eaa61c9cac2e94889d6bd3214a4ccd8b2927f7304e742370fd`；定位桌面转换上下文构造。 |
| ChsEM `ProcessorContext::GetCurrentInputMethodGuid` / `0x18001aeb0` | [输入类型证据](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/chsem-input-type-evidence.json>)，Evidence `ev_87550445a7e385da32f20cc7d81987c68aa1e25374a5d8e6a4bcb3d6302bd9d2`；拼音类型是 `{6035EA3F-3752-4739-B313-75B9FFC4B245}`，此前硬件布局 GUID 进入了不同模式。 |
| ChsPinyinDS `SetContextProperty` / `0x18001b060` | [本地拼音源证据](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/pinyin-candidate-evidence.json>)，Evidence `ev_2b9d4d62a55349d9e0b698a67f69c4438e6fe76d9ab91bf207cc8a09d6efd7d7`；验证输入类型在数据源中的模式分支。 |
| ChsEM `ResultHandlerPinyin::CreateExcerptListFromMtfSuggestionList` / `0x18007d090` | [候选数据证据](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/chsem-custom-data-evidence.json>)，Evidence `ev_c2fd6bb0b283f50d7808b725d48b4ec6e136208501a95233456097e416b94e71`；显示文本与 FE02/FE0A 中实际提交文本、已消费拼音分别处理。 |
| ChsAdvancedDS `GetCandidates` / `0x180014520`、`QueryConversionCandidates` / `0x180018928` | [补充本地候选证据](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/advanced-candidate-evidence.json>)；配合 PinyinDS 观察本地候选来源。 |

本轮共导出 10 份证据包、63 条 Evidence 记录；这不代表 63 个独立函数，更不代表完整私有排序或学习算法已还原。PDB GUID 与 DBI age 的匹配及 Info age 的差异继续保留在原始记录。REA 分析会话已关闭，Ghidra 12.1.4 / JDK 21 已就绪，不需重新下载安装。

## 正式实现范围

[WindowsDesktopPinyin.h](<C:/Users/24122/Desktop/输入法/WindowsDesktopPinyin.h>) 通过已分析的 COM 接口调用本机 PinyinDS 与 AdvancedDS。只在四个磁盘 DLL 的完整 SHA256 均匹配时启用；版本变化、初始化或查询失败回退既有公有接口。该保护针对磁盘文件身份，未声称验证所有进程已加载映像。

| 文件 | 当前允许的 SHA256 |
| --- | --- |
| `mtf.dll` | `59719a4f59c902f09ef7083ca237da93d72f340648f0a4fb1fd206cd2e932ddb` |
| `InputMethod\CHS\ChsEM.dll` | `582ebcc4a2292f65f9b015d87088af32e599d811439f7c57a35d7b818b1b2f18` |
| `InputMethod\CHS\ChsPinyinDS.dll` | `9c339330fd989784ae0b9809f9f587fcfbff0833532c3b2d0c7878c373b95f60` |
| `InputMethod\CHS\ChsAdvancedDS.dll` | `26a9a655614aecc1a8a6ca51cac8f514a41a6adfb59a0b3087f46ff12ab52815` |

[WindowsCandidateData.h](<C:/Users/24122/Desktop/输入法/WindowsCandidateData.h>) 有界解析 FE02/FE0A：WORD@8 为已消费原始拼音偏移，WORD@10 为真实正文偏移，WORD@12 为完整原始拼音偏移，WORD@14 为规范音节表偏移。实际提交“非对称加密”，不把显示注音当正文，也不依赖删除括号猜正文。验证 magic、对齐、偏移、终止符、UTF-16、汉字与音节数量，再将消费位置绑定到本次原始查询；剩余显式隔音符保留。规范音节还允许处理“输出字数多于简拼字母数”的系统补全。

[WindowsPinyin.cpp](<C:/Users/24122/Desktop/输入法/WindowsPinyin.cpp>) 的持久 MTA worker 拥有转换对象；借用的候选指针在 COM owner 存活时复制，不跨请求持有或错误释放。查询最多 256 个原始字符、复制最多 105 项；内部包含空格的输入因原生消费计数不同，继续走公有入口。现有覆盖分组、同组系统顺序、系统英文识别和独立个人偏好保留。基础缓存保持 2 秒、64 项/约 2 MiB，个人排名不缓存。

新路径的受控集成测试曾复现第二次创建 worker 时的 C++/WinRT 工厂缓存悬空崩溃。[失败日志](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/native-desktop-integration-before-factory-fix.log>) 保留，没有删除失败证据。现改为 worker 自有、无全局缓存的激活工厂，在 MTA 结束前释放；原崩溃场景与原生/公有各 30 次生命周期回归通过后才封包、部署。

没有恢复退休的解析器、词频或整句评分，没有把测试答案写入产品。原词库文件保持原样归档，未将质量门槛未通过的新词库上线。项目没有激活词库下载源、云源，或调用反馈、历史、SetResult 接口；未直接读取、修改或导出用户真实学习表。PersonalMemory、LocalMemoryStore、TextService 和成对标点源码本轮不变。

## 冻结质量与响应观察

使用原有、此前已见的合成 V1 500 条和 V2 160 条，不改输入或答案；V2 中有效不重合部分为 148 条。旧公有底座一次 660 条，新版重复三次共 1,980 条；新版 1,980 条均实际访问原生入口，无缓存命中。首次新结果共核对 62,049 条候选的原始输入消费和剩余串，三轮输出与边界一致。

| 冻结集合 | 首选：旧 → 新 | 前五：旧 → 新 | 105 项内找到：旧 → 新 |
| --- | --- | --- | --- |
| V1 500 条 | 441 → 443 | 456 → 458 | 457 → 459 |
| V2 全部 160 条 | 142 → 142 | 150 → 150 | 150 → 150 |
| V2 有效不重合 148 条 | 134 → 134 | 139 → 139 | 139 → 139 |

相对上一版 `.2`，没有原先正确首选变错，也没有原本存在的目标丢失。V1 整句仍 134/150、多字简拼仍 59/75；混拼 59→60/75、技术词 20→21/25。不能把这两项首选改善说成普遍的整句或简拼突破，也没有据此宣称之前相对退休引擎的 15 条退步全部恢复。

另有三个首选发生变化，但按冻结答案前后都仍错误，保留披露：

| 输入 | 旧首选 → 新首选 | 冻结目标 |
| --- | --- | --- |
| `yaoyaoanshichibuyaowang` | 要要按时吃不要往 → 要要按时吃不要忘 | 药要按时吃不要忘 |
| `dancchuangk` | 但此窗口 → 但从窗口 | 弹出窗口 |
| `qingbangwoliuyixia` | 请帮我留意下 → 请帮我留一下 | 请帮我留意一下 |

查询时间中位数 18.13→3.90 ms，p95 22.71→14.45 ms；最高值反而 94.49→131.89 ms。两边采样量不同，且只测转换查询、不含 TSF、候选绘制、文档提交，不能作为端到端手感或冷启动提升结论。266 条合成单字母/逐步前缀/删除回放无错误和新增空候选，前后空结果均 3 条；这也不是实体打字测试。

原始数据：[质量结果](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/quality/results.json>)、[入口来源与缓存计数](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/quality/provenance.json>)、[前缀回放](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/typing-prefix-results.json>)。旧诊断 EXE SHA256 为 `452beaccb9d0199741575358627bbdad972e1c2947ee8dd7dc67f8f82bfdf834`，新诊断 EXE 为 `00547ea62ac8d7678843e18ffbe25b4210ac3c2ab56454a568999e31e2596dbb`。

## 本轮测试与记忆结果

以下均为本轮执行通过的受控回归，原有测试和预期未为新结果改写：

- 280 项 TSF ASan：45 成对退格、22 候选导航、63 编辑、50 提交、15 焦点、32 标点、16 撤销观察、6 后台记忆、17 既有 Windows 接入及 14 新桌面入口接入。
- 26 项候选 payload 断言及 20,000 次畸形/截断输入；175 项既有 Windows 后端断言。
- 原生入口与强制公有回退各 30 个独立 worker，合计 242 项生命周期断言。
- 发布 DLL 30 次加载/卸载及实际 TSF 组合键回调，宿主异常处理保留。
- 8 项封包内容逐字节/版本核对、管理员 manifest 和读音许可资源；28 份已批准外观/设置/品牌源不变。

独立合成记忆存储配合新版真实 Windows 转换入口得到：“诗”第 15 → 主动选择后第 1 → 撤销回第 15；两个独立 owner 中只撤自己的贡献，另一份贡献仍使其第 1；忘记后恢复第 15。自造词、错误读音隔离和短词不能挤掉完整句子也通过。**记忆功能保留，未恢复或迁移旧记录；本轮结果不等于长期自然使用或真实跨应用验收。**

日志：[后端、payload 与生命周期](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/desktop-and-payload-asan.log>)；汇总：[results.json](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/results.json>)。30 次发布 DLL 安全检查与查询 worker 生命周期是分开的证据，不将前者误说成 30 次完整原生转换。

## 发布、实际安装和继续工作

安装包：[dist/MMfreeIME-Setup.exe](<C:/Users/24122/Desktop/输入法/dist/MMfreeIME-Setup.exe>)，版本 **2026.10.23.1**，build **windows-desktop-conversion-1**，**15,252,616 字节**，SHA256 **`31d826faa1f775cac7804d54665bf6be8c4c9080eac05685b801262a90735629`**。`artifacts/release` 同名包与 dist 一致。

实际安装更新 3 个二进制：`tip_x64.dll`、`MMfreeSetup.exe`、`MMfreeWebUI.exe`。HTML、原词库、ref10k、tip_enable 和安装脚本未变。安装 8 文件与包一致。完整配置 SHA256 前后均为 `f29074f8b83597bf9529f5932c8f20f63ce5b364071103b93fd2355c72ac0827`，仍为 25 号 / 14px / 成对标点开启。10 套已批准预设、设置中心及九音·泉影 Logo 保留。

部署前备份：[installed-backup-20261023-030003](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/installed-backup-20261023-030003>)。证据：[部署记录](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/deployment.json>)、[磁盘及辅助程序状态](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/runtime-after.json>)、[不可静默改写的发布源快照](<C:/Users/24122/Desktop/输入法/artifacts/candidate-accuracy-20261022/release-source/source-manifest.json>)。辅助程序本次重启 PID 为 54396；这只是记录时状态，不保证之后 PID 不变。

最终复核命令：

```powershell
& 'C:\Users\24122\AppData\Local\Python\pythoncore-3.14-64\python.exe' tools/verify-desktop-release.py --deployed
```

继续工作的边界：当前桌面入口只允许本次检查的 Windows DLL 字节；系统升级后会回退公有接口，届时不保证这些候选收益仍在。实际微软 UI 的全部顺序、上下文状态和学习并未完整承接，部分非首选候选顺序也不完全相同。下一阶段应核对正常重开后的实际 Mnemosyne 输入与鼠标选词、网页单键、富文本和焦点，再继续定位剩余候选差异；实体多屏、长期自然学习仍待验证。继续保持旧解码器退役、新词库不晋级、已批准视觉不变。

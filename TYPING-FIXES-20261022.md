# 成对退格修复与候选问题核查

2026-10-22。用户同意重新积累记忆、不要求迁移旧记录，并授权修复另外两项。**成对退格已修复、测试、封包并部署；候选准确性尚未修复。**

## 已交付的修复

中文模式、成对标点开启、没有拼音组合且选区折叠时，光标正处于 `（）`、`【】`、`《》`、`‘’`、`“”` 两个相邻符号之间，Backspace 一次删除整对。嵌套括号由内向外删除，只修改两个符号，周围富文本属性保留。

有内容、左右不匹配、非折叠选区、ASCII括号、英文模式或修饰键组合继续交给应用。密码等敏感范围及无法核实范围不读取邻文。拒绝编辑、读取失败或写入失败时保留应用原有退格；已写入后光标更新失败不再重放退格。测试回调只读取，实际按键在写锁内重新核实，避免两次回调重复删除；删除符号不新增个人学习事件。

实现入口：`ime-punctuation.h::EmptyPairRange`、`TextService.cpp::CPairedBackspaceSession`。裸左右选词、Shift＋左右移动拼音光标保持上一版行为。

## 候选核查：仍未解决

正式底座仍是 Windows 公有 `TextConversionGenerator(zh-Hans)` 和 `MsSpell`，不是完整微软默认输入法。先前对旧底座的15条首选回退记录包含重复输入和有多种合理展开的简拼，不能等同15个独立确定错误。

本轮直接调用Windows接口处理13条合成拼音，共104条服务观察记录。它们主要来自已见失败样例和少量对照，**不是新盲测集**。

| 已复现输入 | 原始返回 | 请求上限1024后的返回 |
|---|---|---|
| `feiduichengjiami` | 首项「非堆成加密」，无「非对称加密」 | 实际89项，首项相同，目标仍无 |
| `lingzhishizhengming` | 首项「零只是证明」，无「零知识证明」 | 实际434项，首项相同，目标仍无 |
| `qingdengwochongxindenglu` | 首项「卿等我重新登陆」，无「请等我重新登录」 | 实际398项，首项相同，目标仍无 |
| `dancchuangk` / `shisyul` / `kaishihuiy` | 原目标不存在 | 扩大数量仍无原目标 |

这些错句直接出现在系统原始返回，非适配层漏掉已有目标。`zgyz` 的「中国邮政」原始第2项、`bksy` 的「不可思议」原始第5项，属于本来有多个展开的简拼，不为命中既定答案强制改成首选。

尝试结果：

- 默认、7、105、512、1024数量和隔音符、空格对照未修正所列错句。
- `TextPredictionGenerator(zh-Hans)` 普通及纠正选项对这13个拼音均返回空列表。
- `MSIME.China` 公开IFELanguage可创建和Open，但GetConversion及五种GetJMorphResult模式均返回 `E_NOTIMPL (0x80004001)`。
- IMM转换查询所需字节均为0。TSF直接COM接口尝试得到E_NOINTERFACE；另用独立无窗口线程、仅对该线程启用微软profile和空文档、泵送消息后，GetFunctionProvider仍返回 `TF_E_NOPROVIDER (0x80040503)`。受限与获准普通桌面探针结果相同。未为其他应用切换输入法、未启用全进程/会话/注册配置选项，未发送键盘输入或调用SetResult。
- 固定位置分段重查虽能改善部分文字，也会把正确的「今天」改成「金天」等，未达到可发布门槛，**不接入**。

本机这些公开入口暂未取得完整微软候选状态。后续需要解决底座能力及可靠入口；扩大数量、手写测试答案或混回退休词频/句子评分都不能当作准确性修复。正式转换、个人记忆、Store和读音表源码未改，沿用上一版候选质量，不计新增提升。

原始证据在 `artifacts/typing-fixes-20261022/`：`candidate-investigation.json`、`options-with-imm.jsonl`、`morphology-getconversion.log`、`search-provider-document-unsandboxed.log`、`consensus-options.json`。独立探针源码在 `tools/probe-windows-*.cpp`，未进入正式构建；此前失败尝试保留，不充作功能验证通过。

公开约定：[TextConversionGenerator](https://learn.microsoft.com/en-us/uwp/api/windows.data.text.textconversiongenerator.getcandidatesasync?view=winrt-26100)、[TSF搜索候选](https://learn.microsoft.com/en-us/windows/win32/api/ctffunc/nn-ctffunc-itffnsearchcandidateprovider)、[Profile激活作用范围](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfinputprocessorprofilemgr-activateprofile)。文档不代替本机探针结果。

## 回归与发布

| 检查 | 本轮结果 |
|---|---|
| 同45项成对退格断言，冻结旧实现 | 25通过、20失败；独立重建再次25/45 |
| 修复后成对退格，ASan | 45/45 |
| 左右选词 / 拼音编辑 / 提交 / 焦点，ASan | 22 / 63 / 50 / 15通过 |
| 原有标点 / 自动观察撤销 / 后台记忆 / Windows接入，ASan | 32 / 16 / 6 / 17通过 |
| 本轮受控TSF断言合计 | 266通过 |
| 发布DLL加载/卸载和修饰键回调 | 30轮通过 |
| 封包与安装组件 | 8文件逐项哈希、管理员manifest及读音许可资源通过 |
| 已审视觉/设置/品牌等冻结源 | 28份哈希不变 |

回归入口 `tools/run-typing-fix-regressions.ps1`，旧实现重建入口 `build-paired-backspace-baseline.cmd`，发布验收 `tools/verify-typing-fix-release.py --deployed`。这些使用受控合成COM文档，本轮未完成Word、浏览器等真实软件或实体多屏验收。

安装包 `dist/MMfreeIME-Setup.exe`：**2026.10.22.2 / paired-backspace-1**，15,240,328字节，SHA256 `8b3220b8cd696aecd2a379e63e878bc5c2775edfaa04f71d9e046b4922ce615a`。上一`.1`包和修复前源冻结在本轮 `release-before/`、`source-before/`。

实际安装目录 `C:\Users\24122\AppData\Local\MMfreeIME` 已更新。完整配置哈希保持 `f29074f8b83597bf9529f5932c8f20f63ce5b364071103b93fd2355c72ac0827`，25号 / 14px / 成对标点开启。备份 `artifacts/typing-fixes-20261022/installed-backup-20261022-005955/`。只重启MMfreeWebUI辅助进程52312→77972，未运行安装器、改注册或关闭用户应用；已开应用可能保留旧DLL，应正常重开后加载修复。

记忆继续用现有Windows命名空间重新累积；未迁移、清空、直接读取或修改真实个人学习表。已审预设、设置中心、九音·泉影Logo保留，原词库未替换，云端模型和公共热词未接入。

完整验收 `artifacts/typing-fixes-20261022/results.json` 中 `candidate_accuracy_fix_delivered=false`，后续不得总结为两项都已完成。

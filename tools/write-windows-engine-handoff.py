from pathlib import Path
import json,re
root=Path(__file__).resolve().parents[1];out=root/'artifacts/windows-engine-20261021'
def read(path):return json.loads(path.read_text('utf-8-sig'))
result=read(out/'results.json');quality=read(out/'quality-results.json');package=result['package']
def link(label,path):return f'[{label}]({(root/path).as_posix()})'
v1=quality['runs']['v1'];v2=quality['runs']['v2']['novel148'];latency=v1['new_query_latency'];old_latency=v1['old_query_latency']['all_queries_p95_ms']
title='WINDOWS-TYPING-FOUNDATION-20261021.md'
text=f'''# Mnemosyne：更换 Windows 打字底座的实测记录

2026-10-21，文件版本 **{package['fileVersion']} / {package['build']}**，本轮为接入验证版。用户要求放弃旧打字基础后，正式候选路径已改用 Windows 的公开转换能力。候选皮肤、设置布局及九音·泉影 Logo 保留，28 份视觉源文件哈希前后相同。

**源码已经替换，受控测试和封包已通过，实际安装目录仍为 2026.10.21.3。** 本轮未运行安装器、注册新 DLL、关闭用户应用或部署。安装目录的三个程序均报 `rea-caret-sync-1`；磁盘版本不能证明每个已打开应用加载的映像版本。5 个安装文件哈希和外观选项已前后核对。新包：{link('MMfreeIME-Setup.exe','dist/MMfreeIME-Setup.exe')}，{package['bytes']:,} 字节，SHA256 `{package['sha256']}`。

**新底座具体做什么。** 中文词、整句及基础候选顺序来自微软文档支持简体中文的 [TextConversionGenerator](https://learn.microsoft.com/en-us/uwp/api/windows.data.text.textconversiongenerator?view=winrt-26100)。源调用位于 {link('WindowsPinyin.cpp','WindowsPinyin.cpp')}，真实调用结果保存在 {link('三轮完整候选输出','artifacts/windows-engine-20261021/adapter-final-run-1.jsonl')}。本机英文识别调用 [ISpellChecker](https://learn.microsoft.com/en-us/windows/win32/api/spellcheck/nf-spellcheck-ispellchecker-check)，实际 provider 为 `MsSpell`，见 {link('能力实测','artifacts/windows-engine-20261021/spelling-probe.log')}。英文词不抢占 `can`、`shanghai` 等完整拼音。

该转换接口面向文字转换/搜索，返回候选文字，没有公开消费拼音长度。适配层使用已锁定版本的 MIT `pinyin-data` **单字读音表**验证消费边界；这张表没有词频或整句模型，不生成中文候选。完整覆盖输入的候选排在前缀候选前，同组保持系统顺序；不能可靠对齐的候选被跳过，原输入可通过 Enter 原样提交。`ni'hao` 选“你”后精确保留 `'hao`；整句中选“输入法”后保留 `zhendehenhaoyong`。来源、哈希及用途见 {link('读音表来源','artifacts/windows-engine-20261021/reading-source.json')}；MIT 许可已验证嵌入发布 DLL 的 `WINDOWS_READING_LICENSE` 资源。

正式构建已经移除 `PinyinEngine.cpp`、`Lexicon.cpp`，不加载 `tip_lex.dat`，旧切词、词频、黄金首字、混拼搜索、手写英文表和小型整句评分不参与新候选。旧源码、原词库文件和 .3 包保留归档；未通过门槛的扩容词库未启用。安装封包暂保留原词库及回查文件供旧工具兼容，二者不在新运行路径中。

**同一冻结数据重新比较。** 两个集合均已见，只作原创合成回归，不代表自然打字或市场准确率。V2 排除原作者事先指出的错拼一条及与 V1 重合的 11 条，保留原文件、标签和哈希。

| 首选命中 | 旧底座 | 新底座 |
|---|---:|---:|
| V1 全部 500 例 | {v1['before']['top1']}/500 | {v1['after']['top1']}/500 |
| 日常整句 | {v1['categories']['daily_sentence']['before']['top1']}/150 | {v1['categories']['daily_sentence']['after']['top1']}/150 |
| 多字简拼 | {v1['categories']['multi_initial']['before']['top1']}/75 | {v1['categories']['multi_initial']['after']['top1']}/75 |
| 混拼 | {v1['categories']['mixed_pinyin']['before']['top1']}/75 | {v1['categories']['mixed_pinyin']['after']['top1']}/75 |
| 英文完整词 | {v1['categories']['english']['before']['top1']}/5 | {v1['categories']['english']['after']['top1']}/5 |
| V2 有效且不重合 | {v2['before']['top1']}/148 | {v2['after']['top1']}/148 |

V1 前五命中 {v1['before']['top5']}→{v1['after']['top5']}/500；三轮 1,980 次查询无转换错误、同输入候选无轮次变化。共 {len(quality['regressions'])} 条记录由原首选退步（含集合重合），全部列入 {link('质量报告与退步清单','artifacts/windows-engine-20261021/quality-results.json')}，逐例结果在 {link('660 条结果','artifacts/windows-engine-20261021/quality-cases.json')}。例如“请等我重新登录”变为“卿等我重新登陆”、“你准备得很充分”变为“你准备的很充分”，没有逐词补答案或修改测试。

V1 三轮共 1,500 次**候选查询** p95：旧底座 {old_latency:.2f} ms，新底座 {latency['p95_ms']:.2f} ms；新底座本轮最大 {latency['max_ms']:.2f} ms。质量明显提升，纯查询变慢；这些耗时不含 TSF、界面绘制及文档上屏，不能称端到端手感已经对齐。每次固定查询 105 个系统候选，7 项与完整列表首屏一致；TSF 的 STA 线程通过专属 MTA 调用 WinRT，等待有上限，过时返回不能覆盖后续输入。

旧基准目录的程序哈希与其旧报告不同，本轮没有把两者当成同一件证据。已核对旧解码/评分源哈希，并冻结 .3 使用的 Store 和诊断源后**明确重建独立旧基线**；重新执行复现 294/500 与 100/148。原始差异和重建来源见 {link('基线清单','artifacts/windows-engine-20261021/baseline-source/source-manifest.json')}。基线和新引擎都未直接打开真实个人学习表。

**本地记忆独立于系统候选基础。** 新版使用 `tip_windows_readings.tsv`、`tip_windows_words.tsv`、`tip_windows_context.tsv`。旧三表保留原位，未自动迁移旧排序。持久化、回执撤销、忘记和备份清空继续使用事务 Store；默认接受的弱统计不覆盖系统顺序，主动改选可提升完整匹配词，已记短词不能压过长句。主动确认的自造整词可以作为个人候选补入。设置中的导入/导出、词条管理和清空已指向新三表。

实际 Windows 候选中“诗”的合成隔离测试：第 **{result['memory_rank']['before']}** →主动选择第 **1** →撤销回第 **{result['memory_rank']['undo']}**；另一 writer 的贡献在撤销自身后仍使其第 **1**；忘记后回第 **{result['memory_rank']['forget']}**。这是两个隔离 writer 与受控提交的证明，尚不代表长期自然学习或真实跨应用验收。未调用微软输入法/拼写词典的历史写入、Add 或 Ignore 接口。

**已跑的检查。**

| 检查 | 本轮结果 |
|---|---|
| Windows 后端、消费边界、英文冲突、内存/生命周期、个人排序 | 159 项断言，ASan 通过 |
| 新 Windows 候选接入实际项目提交代码 | 17 场景，ASan 通过 |
| 提交 / 拼音编辑 / 焦点 | 50 / 63 / 15，ASan 通过 |
| 标点 / 文档撤销观察 / 后台记忆 | 32 / 16 / 6，ASan 通过 |
| 发布 DLL 加载卸载及组合键回调 | 30 轮通过 |
| 安装包 | 8 文件逐字节、管理员 manifest、版本及许可资源通过 |
| 视觉与部署隔离 | 28 视觉哈希相同，安装 5 文件未改变 |

真实 Windows API 提供候选；上述文档写入、焦点和错误注入使用隔离 COM 文档，未冒充真实 Word/浏览器。ASan 覆盖自有代码，不能检查 Windows 闭源实现。完整证据索引：{link('最终校验结果','artifacts/windows-engine-20261021/results.json')}。可复现入口：`build-windows-engine.cmd`、`build-windows-engine-test.cmd`、`build-windows-tsf-test.cmd native-windows-typing-integration`、`tools/compare-windows-engine.py`、`tools/verify-windows-engine-release.py`。旧 `test_engine/test_coverage` 是归档工具，不用于证明新底座。

**还没有完成的验收。** 此版本直接复用了 Windows 公有转换与拼写能力，尚不等于完整微软拼音。消费边界来自独立读音校验，部分纠错/特殊输入及 Windows 内部学习行为并未通过公有接口完整承接。仍需真实记事本、Word、浏览器/contenteditable、抖音快捷键、鼠标快速选词、实体多屏缩放及自然长期输入回归；继续核对新 DLL 是否真正加载。云端模型和公共热词未接入。本轮原生 REA 证据仍见 {link('三组件 26 函数与 40 条 Evidence','REA-NATIVE-FINDINGS-20261021.md')}，静态分析与本轮公有 API 实测分别留证。
'''
(root/title).write_text(text,encoding='utf-8',newline='\n')
summary=f'''2026-10-21：用户要求放弃旧打字基础，正式构建已转 Windows 公有 `TextConversionGenerator(zh-Hans)` + 本机 `MsSpell` 英文识别。`PinyinEngine.cpp/Lexicon.cpp` 和项目基础词库退出正式候选路径；旧源码/原词库/包保留归档，新扩容库未启用。单字读音表仅做消费边界验证，完整覆盖优先，同组保留系统顺序；个人强偏好独立。新三表 `tip_windows_readings/words/context.tsv`，旧三表未读改或自动迁移。V1 首选294→441/500（整句55→134/150、简拼46→59/75、混拼31→59/75），V2有效不重合100→134/148，均已见合成回归；15条首选退步保留。查询p95变慢，不声称端到端或完整微软拼音等效。159后端、17接入、50提交、63编辑、15焦点、32标点、16撤销观察、6后台ASan及发布DLL30轮通过。新包 `{package['fileVersion']} / {package['build']}`，{package['bytes']}字节，SHA256 `{package['sha256']}`；8文件/manifest/许可资源通过。28视觉源不变，保留预设、设置布局、九音·泉影。**未安装/部署新包；安装目录当前为.3 / rea-caret-sync-1，5文件前后不变**；真实第三方应用、实体多屏、长期自然学习与完整Windows状态承接继续待验。详见 `{title}` 与 `artifacts/windows-engine-20261021/results.json`。'''
def top_block(name):
    path=root/name;old=path.read_text('utf-8');marker='<!-- WINDOWS-TYPING-FOUNDATION-20261021 -->'
    if marker not in old:path.write_text(marker+'\n\n'+summary+'\n\n以下保留原阶段记录；与本节冲突的旧引擎/版本状态以本节为准。\n\n'+old,encoding='utf-8',newline='\n')
for name in ['NEXT-CHAT.md','README.md','REA-IME-ANALYSIS-20261021.md']:top_block(name)
path=root/'AGENTS.md';old=path.read_text('utf-8')
if '<!-- WINDOWS-TYPING-FOUNDATION-20261021 -->' not in old:
    path.write_text(old+'\n\n<!-- WINDOWS-TYPING-FOUNDATION-20261021 -->\n- '+summary+'\n- 后续继续更换后的底座，不得悄悄接回旧解析、词频、黄金首字、整句评分或旧英文表。旧数据保留，禁止未授权删除或自动迁移。真实使用验收和公有接口缺失能力应继续单独验证；不把Windows API可调用说成完整微软拼音已接管。\n',encoding='utf-8',newline='\n')
path=root/'UI-INTEGRATION.md';old=path.read_text('utf-8')
if '<!-- WINDOWS-TYPING-FOUNDATION-20261021 -->' not in old:
    path.write_text(old+'\n\n<!-- WINDOWS-TYPING-FOUNDATION-20261021 -->\n'+summary+'\n',encoding='utf-8',newline='\n')
path=root/'proposals/mnemosyne-review/IMPLEMENTATION-STATUS.md';old=path.read_text('utf-8')
if '<!-- WINDOWS-TYPING-FOUNDATION-20261021 -->' not in old:
    old=old.replace('## 结果应如何解读','## 历史阶段结果应如何解读',1)
    path.write_text('<!-- WINDOWS-TYPING-FOUNDATION-20261021 -->\n\n'+summary+'\n\n下表保留原审核实施过程；本轮L04–L06已整体更换，当前状态和验收边界以本节及新报告为准。旧三表70,000事件是原Store历史检查，不冒充新底座重跑；本轮另有新writer排名闭环、后台与提交回归。\n\n'+old,encoding='utf-8',newline='\n')
print(title)

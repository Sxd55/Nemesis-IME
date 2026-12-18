"""Update current handoff state while keeping previous-phase documents as evidence."""
from pathlib import Path
import shutil

root = Path(__file__).resolve().parents[1]
archive = root / 'artifacts/rea-20261021/caret-sync/docs-before'
archive.mkdir(exist_ok=True)
files = ['REA-IME-ANALYSIS-20261021.md', 'NEXT-CHAT.md', 'UI-INTEGRATION.md',
         'proposals/mnemosyne-review/IMPLEMENTATION-STATUS.md', 'AGENTS.md']
for name in files:
    target = archive / Path(name).name
    if not target.exists():
        shutil.copyfile(root / name, target)

old_hash = '333fb6eb491a5bbaf6a9093aac51c46e4bedf806665c2389dc51a4f573ace95a'
new_hash = '3a0bf6abe648b7a872e89076b2d51371a9bc6ef93565622572e563748b8715ab'
def metadata(text):
    return text.replace('2026.10.21.2', '2026.10.21.3').replace('rea-alignment-1', 'rea-caret-sync-1').replace('15,796,872', '15,798,408').replace(old_hash, new_hash)

path = root / 'REA-IME-ANALYSIS-20261021.md'
text = path.read_text(encoding='utf-8')
text = metadata(text)
text = text.replace('微软输入法函数级分析目前尚未完成，不能把下面的公开操作说明或资源解析称为已还原微软引擎。',
    '现已完成三份微软组件26个函数的专项静态分析，40条Evidence经当前REA MCP校验。详细地址、行为、限制和本轮鼠标光标修复见 `REA-NATIVE-FINDINGS-20261021.md`；不声称完整重建微软引擎。')
start, end = text.index('完整函数分析需要 Ghidra 与 JDK。'), text.index('## 4. 本轮对齐的打字操作')
text = text[:start] + '''Ghidra 12.1.4现已完整取得569,649,598字节，官方SHA256 `ddac49f903da9d5bac833e5cc79395098b9c33cfd3279be5f31bd00387d2d4db`一致；微软JDK21.0.12.1亦通过完整官方摘要。两者仅解压到调查目录，REA独立配置已备份并写入环境路径，其他Codex设置解析后不变。

早期 `provider_unavailable` 和受限临时目录权限失败是历史诊断。续传及独立原生分析成功后，REA已实际分析 `ChsPinyinDS.dll` 11个、`ChxUserDictDS.dll` 8个、`ChsIME.exe` 7个函数；三包共40条记录已由当前连接的REA MCP导入验证。所有自建原生会话已关闭，未执行目标组件。

已观察到有界多路径解码、条件上下文重排、历史分支、词条插入/索引、映射文件刷新及选区处理。微软公开PDB仅辅助按RVA标注名称；GUID/DBI age匹配而Info age不同，未假称完整PDB身份相同。26函数索引、逐项Evidence及未知边界见 [函数级证据报告](C:/Users/24122/Desktop/输入法/REA-NATIVE-FINDINGS-20261021.md)。这些静态结果不证明完整私有评分、实际调用路径或长期准确率。

''' + text[end:]
text = text.replace('## 5. 其他输入法的本地记忆研究与实际修复',
'''续阶段补修：先成功显示 `ni'hao`，鼠标点在 `n` 后输入 `w`，旧版仍在尾部插入。现在只在同一上下文、代次、已发布原始/显示映射及折叠选区可核对时同步内部位置。自动隔音符前后映射到同一原始边界，显式隔音符保留；同步只读范围几何，普通末尾输入不逐字符遍历。冻结同52项45过7败，最终63项ASan通过；见新专项报告。

## 5. 其他输入法的本地记忆研究与实际修复''')
text = text.replace('| 新打字编辑 / 焦点 / 提交 / 标点 | 45 / 15 / 50 / 32 ASan，通过 |',
                    '| 最终打字编辑 / 焦点 / 提交 / 标点 / 观察撤销 | 63 / 15 / 50 / 32 / 16 ASan，通过 |')
text = text.replace('| 本地记忆专项及相关回归 | 50组 ASan，通过；70,000多进程事件精确合并 |',
                    '| 本地记忆专项及相关回归 | 上一阶段50组ASan及70,000事件通过；本续阶段Store未改，未冒充新跑结果 |')
text = text.replace('| 已见冻结 V1/V2 | 500+160条的首选与目标排名逐条等同上一build |',
                    '| 已见冻结 V1/V2 | 上一阶段500+160条排名不变；本续阶段未改引擎评分，未重算为新收益 |')
text = text.replace('旧包保存在 `artifacts/rea-20261021/release-before/`。',
                    '旧`.2`包保存在 `artifacts/rea-20261021/caret-sync/release-before/`，更早包仍在原留档目录。')
text = text.replace('核验文件：`artifacts/rea-20261021/installer-validation.json`、`release-final-checks.json`、`release-dll-safety.log`、`runtime-before.json` / `runtime-after.json`。',
                    '最新核验为 `artifacts/rea-20261021/caret-sync/results.json`、同目录安装包/manifest/发布DLL日志与 `runtime-before.json` / `runtime-after.json`；此前根目录JSON保留原阶段含义。')
text = text.replace('完成 Ghidra 依赖后，使用 REA 打开上述微软组件，沿字符串/引用定位函数并保存反编译、地址和 Evidence；未观察到的私有评分与记忆机制继续标为未知。即使完成静态分析，也不能直接据此宣称商业准确率一致。',
                    'Ghidra依赖和26函数专项已完成。下一阶段应补真实软件输入基线，必要时沿现有Evidence继续跟进具体函数；未观察到的私有评分与记忆机制保留未知，不据静态分析宣称商业准确率一致。')
path.write_text(text, encoding='utf-8')

path = root / 'NEXT-CHAT.md'
text = path.read_text(encoding='utf-8')
top_start, top_end = text.index('更新日期：'), text.index('## 1. 项目与长期要求')
text = text[:top_start] + '''更新日期：2026-10-21。最新包 **2026.10.21.3 / rea-caret-sync-1**，源码、受控测试和封包完成，未部署。Ghidra/JDK完整校验通过；REA已完成三组件26函数专项，40条Evidence导入校验。新增鼠标改变正文拼音光标后的原始位置同步；不能宣称整体达到商业输入法水平。

## 可直接复制到新对话的启动词

> 继续 `C:\\Users\\24122\\Desktop\\输入法` 的Mnemosyne输入法。先读AGENTS.md、NEXT-CHAT.md、REA-NATIVE-FINDINGS-20261021.md和原审核实施状态。最新dist为2026.10.21.3 / rea-caret-sync-1，尚未部署。REA6.7及Ghidra12.1.4/JDK21已接入并验证；三份微软组件26函数和40条原始Evidence已留档，勿重复下载依赖或把26函数说成完整还原。当前拼音内部光标/插删、上下选词、主动证据与容量保留修复保留，新补鼠标点击正文预编辑后下一键位置同步，63编辑/15焦点/50提交/32标点/16观察ASan及发布DLL30轮通过。下一步优先核对实际加载版本并在合成文档中做记事本、浏览器、抖音、Word和实体多屏真实验收。保留10套已审预设、设置中心、九音·泉影Logo及原词库，不读改真实学习表；V1/V2已见只作回归。明确区分源码、测试、封包和实际部署。

''' + text[top_end:]
# Only the current package lines; historical byte/hash records elsewhere remain.
text = text.replace('- 最新包：`dist/MMfreeIME-Setup.exe`，公开版本 **2026.10.21**，文件版本 **2026.10.21.2**，build **rea-alignment-1**，15,796,872字节。',
                    '- 最新包：`dist/MMfreeIME-Setup.exe`，公开版本 **2026.10.21**，文件版本 **2026.10.21.3**，build **rea-caret-sync-1**，15,798,408字节。')
text = text.replace(f'- SHA256：`{old_hash}`；同目录JSON含版本、build、字节数和组件列表。上一 `.1 / typing-experience-1` 留档于 `artifacts/rea-20261021/release-before/`。',
                    f'- SHA256：`{new_hash}`；同目录JSON含版本与组件。上一`.2`留档于 `artifacts/rea-20261021/caret-sync/release-before/`，`.1`仍在原留档目录。')
pos = text.index('## 9. 最新 REA')
text = text[:pos] + '''## 9. 最新REA专项与修复（取代同范围旧状态）

- REA6.7.0 / 207工具、Codex注册和配套技能保留。Ghidra12.1.4完整包SHA256 `ddac49f903da9d5bac833e5cc79395098b9c33cfd3279be5f31bd00387d2d4db`通过，微软JDK21.0.12.1亦验证。路径在 `artifacts/rea-20261021/install/runtime-verified.json`；不要再按历史交接说缺Ghidra或重复下载。
- Codex独立REA环境项已配置Ghidra/JDK及960秒工具超时，先备份 `.codex/config.toml.rea-runtime-20261021.backup`，其他设置解析相等。新连接读取该环境。当前辅助MCP实际成功原生分析，当前连接的REA工具实际导入验证40条Evidence。临时目录ACL创建在受限进程被拒后，使用已获准的独立分析进程成功；不修改REA支持边界。
- CHS/SHARED三组件26函数专项：拼音11、共享用户词典8、IME编辑7；原始包、地址/别名/哈希索引在 `artifacts/rea-20261021/native/`。全部自建原生会话已关闭。公开PDB的GUID/DBI age匹配，但Info age不同；别名保留折叠多义性，未注入Ghidra。见 `REA-NATIVE-FINDINGS-20261021.md`。
- 实际看到有界多路径、条件重排、历史元数据分支、词条插入/索引、FlushViewOfFile及选区事件；不是完整微软算法或运行轨迹。共享DLL的RemoveLemma折叠入口E_NOTIMPL不能泛化成微软没有忘记功能；拼音另有删除标记路径。当前语言配置也不能证明微软是前台活动输入法。
- 生产补修鼠标改变正文拼音光标后下一键用旧位置：成功SetText才发布原始/显示映射；同步只读会话核对焦点/代次/折叠选区/范围，自动隔音符前后同一raw边界、显式隔音符保留，不读正文/邻文。末尾正常连续输入不逐字遍历。非折叠选区或无可靠映射不采纳；等长外部文字改写未由几何验证覆盖。
- 旧源码同52项45过7败，新63/63 ASan；焦点15、提交50、标点32、观察撤销16 ASan及新发布DLL30轮通过。独立旧源码/EXE/重建入口 `build-caret-sync-baseline.cmd`，最终结果 `artifacts/rea-20261021/caret-sync/results.json`。受控COM测试不等于抖音、Word或实体多屏验收。
- 上一阶段Rime容量修复保留，LocalMemoryStore与引擎评分本续阶段未改。50组记忆ASan、70k事件和660条V1/V2是上一阶段结果，不重新计作新提升。新包8文件哈希/管理员manifest通过，28份已审UI/设置/品牌/词库不变；本续阶段安装5文件和3选项不变，未执行安装器/注册/部署、未读改真实学习表。
'''
path.write_text(text, encoding='utf-8')

path = root / 'proposals/mnemosyne-review/IMPLEMENTATION-STATUS.md'
text = metadata(path.read_text(encoding='utf-8'))
text = text.replace('Ghidra多源完整下载失败，实际REA打开组件返回provider_unavailable，函数级分析尚未完成。',
                    '上述原阶段曾缺Ghidra；续阶段已完整下载验证并完成三组件26函数专项、40条Evidence导入校验，详见REA-NATIVE-FINDINGS-20261021.md。')
text += '''
## 2026-10-21 REA依赖完成后的续阶段

最新`.3 / rea-caret-sync-1`补修正文拼音内鼠标定位后仍用旧raw位置：只在成功发布、同一焦点/代次及可靠折叠选区范围下同步，自动/显式隔音符分开映射，不读正文或邻文；末尾输入无需逐字遍历。冻结同52项45过7败→最终63项全过；焦点15、提交50、标点32、文档观察撤销16 ASan及发布DLL30轮通过。8文件和管理员manifest一致，28份已审文件不变，安装5文件/3选项不变。本阶段不改引擎评分/记忆Store，沿用原词库，旧准确率及记忆结果不冒充新跑。本轮没有安装部署；真实应用和多实体屏待验边界继续有效。

Ghidra12.1.4/JDK21已完整校验并配置REA；三组件26函数专项和40条Evidence完成，目标未执行，分析会话已关闭。看到的是局部静态行为，不是微软完整私有算法或准确率一致。新报告 `REA-NATIVE-FINDINGS-20261021.md`，最终验证 `artifacts/rea-20261021/caret-sync/results.json`。
'''
path.write_text(text, encoding='utf-8')

path = root / 'UI-INTEGRATION.md'
text = path.read_text(encoding='utf-8')
text = '> 本文件按历史轮次累积。最新2026.10.21.3 / rea-caret-sync-1已封包，**本轮未部署**。Ghidra依赖已完成，REA取得三组件26函数及40条Evidence；最新范围见 `REA-NATIVE-FINDINGS-20261021.md` 和本文末尾，以下旧轮次不代表当前状态。\n' + text[text.index('\n'):]
text += f'''
## 2026-10-21 REA函数证据与正文拼音光标同步（未部署）

最新dist为2026.10.21.3 / rea-caret-sync-1，15,798,408字节，SHA256 `{new_hash}`。Ghidra/JDK完整官方摘要通过，三组件26函数和40条Evidence已导入校验。新增只读TSF几何同步，使鼠标改变正文拼音位置后下一键在相应raw位置插删；自动与显式隔音符分别映射，普通末尾输入不逐字符遍历。

冻结旧同52项45过7败，最终63编辑/15焦点/50提交/32标点/16观察撤销ASan通过；发布DLL30轮、8内含文件、管理员manifest通过。28份已审UI/设置/品牌/词库文件及安装5文件/3配置值不变。未运行安装器、部署、注册、重载实际宿主或关闭用户软件；合成文档不代表真实抖音/Word/实体多屏验证。此前“.2缺Ghidra”仅为历史阶段。细节和原始证据见REA-NATIVE-FINDINGS-20261021.md与caret-sync/results.json。
'''
path.write_text(text, encoding='utf-8')

path = root / 'AGENTS.md'
text = path.read_text(encoding='utf-8')
text += f'''

- 2026-10-21 REA续阶段已完成Ghidra12.1.4与微软JDK21官方完整摘要校验，便携目录见artifacts/rea-20261021/install/runtime-verified.json。Codex独立REA环境项已配置并备份，其他设置解析不变；三份微软组件26函数专项、40条Evidence已导入校验，全部自建原生会话已关闭，目标未执行。此前缺Ghidra/provider_unavailable为历史诊断，不再是当前阻塞。公开PDB仅RVA辅助，GUID/DBI age匹配、Info age不同，保留折叠别名，不假称完整PDB身份相同。不是完整微软引擎还原或准确率一致。详见REA-NATIVE-FINDINGS-20261021.md。
- 本续阶段新增鼠标改变正文拼音光标后的raw位置同步：成功SetText才发布映射，同步只读TSF会话核对焦点/可编辑/代次/折叠选区及范围几何；自动隔音符前后同raw边界，显式隔音符保留，不读正文/邻文，普通末尾输入不逐字遍历。冻结同52项45过7败，当前63编辑、15焦点、50提交、32标点、16观察撤销ASan与DLL30轮通过。非折叠选区、不可用映射不采纳；等长外部改写及真实应用仍未全面验证。
- 最新包2026.10.21.3 / rea-caret-sync-1，dist/MMfreeIME-Setup.exe为15,798,408字节，SHA256 {new_hash}；上一.2包在artifacts/rea-20261021/caret-sync/release-before。8内含文件/管理员manifest通过，28份已审UI/设置/九音·泉影Logo/原词库不变。本续阶段未改引擎评分或记忆Store，旧记忆/候选评测不冒充新收益。安装5文件及3选项不变，未执行安装器、注册或部署，未读改真实学习表、未关闭用户程序。源码/测试/封包与实际生效继续分别记录。
'''
path.write_text(text, encoding='utf-8')

path = root / 'REA-NATIVE-FINDINGS-20261021.md'
path.write_text(path.read_text(encoding='utf-8').replace('](/C:/', '](C:/'), encoding='utf-8')
print('Updated current reports and handoff; previous-phase documents preserved.')

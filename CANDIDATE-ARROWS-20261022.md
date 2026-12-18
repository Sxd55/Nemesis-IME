# 左右键选词修复与实际部署

用户反馈输入时左右键不能移动选词滑块。原因是上一轮将裸左右键分配给正文拼音光标移动，只让上下键选择候选；这改变了用户原有操作。现已恢复，Windows 公有转换底座继续使用，不接回旧解析和评分。

- 左右键选择上一项/下一项，支持跨页，首尾停住；空格确认当前项，非首项仍算主动学习证据。
- Shift＋左右键编辑拼音内部位置，Home/End 与正文鼠标定位保留；上下选词继续可用。
- 无组合串、英文、只读/不可编辑上下文以及 Ctrl/Alt/Win 组合键沿用应用行为。
- 候选造型、已审设置、九音·泉影 Logo 不变。

## 源码与受控回归

独立 `tests/native-candidate-navigation.cpp` 用生产 TSF 回调和合成文档验证。相同断言修复前 11/22、修复后 22/22；覆盖跨页、边界、原始拼音位置不变、空格仅上屏一次、主动学习、过时鼠标事务失效及原生导航放行。不是网页模拟按键，也不是第三方应用的实际输入验收。

本次另跑 ASan：63 拼音编辑、50 提交事务、15 焦点、32 标点、16 文档观察撤销、6 后台记忆、17 Windows→TSF 接入，均通过。原编辑断言仍验证相同行为，内部光标操作显式改用 Shift＋左右；裸左右键由新的独立测试覆盖。发布 DLL 另有 30 次加载/卸载与组合键回调检查通过。

上一续段尚未发布的基础候选缓存一并完成：每个 Converter 独立，最多 64 项/约 2 MiB，系统候选可复用 2 秒；过期在后续查询/写入时清理，失焦/Deactivate 清空，不声称超时后立即抹除内存。缓存保存完整 105 项基础结果，个人记忆每次重新应用。缓存后端 170 项 ASan 已于上一续段通过，本次核对相同缓存源码，包含立即采纳主动选择、撤销、清空缓存、到期和不同 owner 隔离。没有拿它冒充本次重新运行的第三方输入测试。

重新运行已见 V1/V2 共 660 条、3 轮 1,980 次转换，候选文字、完整顺序、来源和消费/剩余边界逐条与 `.4` 相同；没有转换错误或轮间变化。V1 首选仍 441/500，V2 有效不重合仍 134/148；相对退休底座的 15 条首选退步仍保留，没有宣称修复了准确率短板。

327 次合成输入/退格/重输/刷新轨迹前后候选也完全相同；新缓存命中 278 次。该单次轨迹查询 p95 37.2468→8.2414 ms，退格 p95 33.9247→0.0042 ms。两次采样系统负载不同，不能把全部差值归因于缓存，也不是按键到屏幕端到端延迟或新输入的普遍提速。缓存价值由重复请求实际命中与结果不变支持。

## 封包

- 版本：`2026.10.22.1 / candidate-arrow-fix-1`，公开版本 `2026.10.22`。
- 文件：`dist/MMfreeIME-Setup.exe`，15,237,768 字节。
- SHA256：`7446e3a33fa08328f4fd1fd1400be18dbdd312ae6203b32af3b17af127534d61`。
- 8 个载荷文件逐字节匹配，管理员 manifest、读音数据 MIT 许可资源验证通过；28 份已审视觉源哈希不变。
- 原 568,707 词文件保留；未晋级失败的新词库。正式候选继续由 Windows 公有转换产生，原词库没有悄悄回到候选路径。
- 上一 `.4` 安装包留在 `artifacts/candidate-arrows-20261021/release-before/`，新发布源码另行冻结。

## 实际安装状态

前次已按用户“开始”部署 `.4`，其记录在 `artifacts/windows-experience-20261021/deployment.json`；早先报告中的“`.4` 未部署、实际 `.3`”是封包时的历史状态。本次更新前再次核对安装 DLL，确为 `.4 / windows-conversion-preview-1`。

2026-10-22 本地 00:06（UTC 07:06）已将 `.1 / candidate-arrow-fix-1` 的组件更新到 `C:\Users\24122\AppData\Local\MMfreeIME`，8 文件哈希与新封包一致。只重启候选辅助程序（46016→52312），没有关闭用户编辑器/浏览器、改注册身份或运行安装器。

完整配置哈希前后相同：`f29074f8b83597bf9529f5932c8f20f63ce5b364071103b93fd2355c72ac0827`，仍 style=25、font_size=14、smart_punct=1。未直接读取、导出或修改真实学习表。运行中的输入法正常加载/保存自身状态，不属于测试读取用户档案。

更新前 8 组件备份在 `artifacts/candidate-arrows-20261021/installed-backup-20261022-000652/`。文件被应用加载时仅保留到安装目录内 `component-backup-*`，没有为替换 DLL 强制退出应用。

**源码修复、受控测试、封包和安装目录更新均完成；已打开应用仍可能持有旧 DLL，正常重开对应应用才会加载新代码。** 上次真实记事本自动化被用户实体 Esc 中止，本次没有继续该操作，也没有宣称真实应用已逐项验收。抖音、富文本、实体多屏与自然长期记忆仍按原计划待验。

## 可检查证据

- `artifacts/candidate-arrows-20261021/navigation-before.log`、`navigation-after.log`：相同导航断言的前后结果。
- 同目录 `native-*-asan.log`、`release-dll-safety.log`：本次受控生产回调回归。
- `quality/adapter-final-run-*.jsonl`、`quality/quality-results.json`：新底座逐条候选与耗时。
- `release-checks.json`、`installer-validation.json`：部署前的封包核验；`release-source/source-manifest.json`：冻结源码身份。
- `runtime-before.json`、`runtime-after.json`、`deployment.json`：真实版本、辅助进程、备份与配置保持。
- `results.json`：最终核验，明确 `deployment_performed=true`、`real_application_typing_verified=false`。
- 复核入口：`python tools/verify-candidate-arrow-release.py --deployed`。不要对已经存在的部署记录重复执行更新脚本。

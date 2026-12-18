# 其他输入法本地记忆证据与 Mnemosyne 容量修复

本轮使用 Rime 官方 `librime` 源码研究本地记忆，并修复 Mnemosyne 自身一个已复现问题：记忆达到容量时，大量默认接受记录会挤掉刚刚主动纠正的词。正式默认 5000 行容量也能复现。修正只改变容量淘汰顺序；学习次数、三次弱证据门槛、候选排序、文件格式和界面均未改。本页对应源码与隔离测试，未安装部署。

## 可复核的 Rime 证据

固定提交为 `1b3417d2b6a11b5e50e0e1fa9dc396056aa11dce`。以下链接固定提交；完整原文件、各文件 SHA256 和 BSD 许可证在 [原始证据清单](artifacts/rea-20261021/memory/rime/manifest.json)。普通源码研究直接阅读源文件，没有把字符串搜索称为反编译，也没有运行 Rime 或读取其用户词库。

| 问题 | 源码观察 | 原始位置 |
|---|---|---|
| 何时记忆 | 订阅提交、删除及未处理按键事件；提交时收集可识别片段，交给 `CommitEntry::Save` / `Memorize` | [memory.cc](https://github.com/rime/librime/blob/1b3417d2b6a11b5e50e0e1fa9dc396056aa11dce/src/rime/gear/memory.cc#L78)，`ProcessSegmentOnCommit` 第111行、`OnCommit` 第128行 |
| 如何适应近期习惯 | 用户项保存 commits、dee、tick；正提交增加次数和使用 tick，查询时先按 tick 差衰减 dee，再计算权重 | [user_dictionary.cc](https://github.com/rime/librime/blob/1b3417d2b6a11b5e50e0e1fa9dc396056aa11dce/src/rime/dict/user_dictionary.cc#L425)，第535行 `CreateDictEntry`；[dynamics.h](https://github.com/rime/librime/blob/1b3417d2b6a11b5e50e0e1fa9dc396056aa11dce/src/rime/algo/dynamics.h#L6) |
| 如何删除及重新学习 | 删除写负 commits，查询跳过负项；再次正提交可恢复该项 | 同文件 `UpdateEntry` 第442–453行及 `CreateDictEntry` 第548行 |
| 如何纠正误学 | 支持事务的用户数据库可回滚最近事务；按秒级时钟执行3秒阈值检查，未处理退格可触发 | [事务函数](https://github.com/rime/librime/blob/1b3417d2b6a11b5e50e0e1fa9dc396056aa11dce/src/rime/dict/user_dictionary.cc#L486)；`memory.cc` 第151行 |
| 如何合并导入 | 合并前对齐各自 tick 的衰减值，再取部分字段最大值；导入以最大次数合并，删除另处理 | [user_db.cc](https://github.com/rime/librime/blob/1b3417d2b6a11b5e50e0e1fa9dc396056aa11dce/src/rime/dict/user_db.cc#L208)，`UserDbImporter::Put` 第252行 |

这些是该提交的静态观察，不是微软、搜狗或微信输入法私有算法的证据。Rime 公式中的 tick 是使用事件计数，不能说成“过了多少天”。事务回滚依赖实际后端是否支持事务，不能仅凭接口宣称所有安装配置都可回滚。

由这些观察得到的工程判断是：记忆应同时考虑证据强度与新近性，并提供纠错路径。Mnemosyne 已有主动/默认强弱证据、精确 receipt 撤销、generation/epoch 忘记保护和跨 writer 增量合并，因此没有照搬 Rime 的计分公式、退格入口或最大值合并方式。特别是退格、Ctrl+Z 仍由编辑器处理。

## 本项目的反例与改动

`Lexicon.cpp::PreferUserWord` 原本已经按“主动纠正优先、最近主动时间优先、次数、最近使用”排序；`LocalMemoryStore.h::PruneRows` 却只按 Count 和最后使用时间保留容量。例如5000条默认接受各300次的合成记录，加一次主动选择“诗”，旧代码保存后就删除“诗”的个人偏好及其撤销票据。用户刚纠正的习惯会在保存时消失。

现在容量保留顺序为：存在主动证据优先；有主动证据时按 `strongLast`；其后仍按既有 Count、last、key。纯默认记录仍保持原顺序，默认接受不会刷新主动选择时间。既有60天单次数老化规则仍先执行，并未永久保留单次纠正。跨表容量仍独立。

这是一项参考研究后对本项目既有强弱证据策略的一致性修正，不称为“采用了与 Rime 相同的算法”。没有复制 Rime 实现代码，下载的参考文件与许可证仅留作证据，不参与正式编译或封包。

## 基线与回归

冻结改前头文件 [baseline/LocalMemoryStore.h](artifacts/rea-20261021/memory/baseline/LocalMemoryStore.h)，SHA256 `b8c51428ffc3ba1a6509ccf2f5b8ed4fc230027de81bb6478e24352641a9623e`。同一测试可通过 `build-memory-retention-test.cmd baseline` 编译冻结版本；不从当前源码重新伪造基线。测试仅在工程 `artifacts/` 内新建合成档案，不打开安装目录或实际个人记忆。

| 检查 | 改前 | 改后 | 日志 |
|---|---:|---:|---|
| 新增容量/主动与默认/混合证据/Undo/Forget/clear/三字段/5000行上限，ASan | 5/12，7项失败 | 12/12 | `artifacts/rea-20261021/memory/baseline.log`、`current.log` |
| 既有精确撤销、迁移、过时确认，ASan | 本轮未重编旧版本 | 14/14 | `management-asan.log` |
| 既有后台快照与pending重放，ASan | 同上 | 8/8 | `snapshot-asan.log` |
| 既有跨渠道忘记，ASan | 同上 | 9/9 | `cross-channel-asan.log` |
| 实际候选引擎排名、单次误选撤销、弱证据门槛、跨writer、忘记与清空，ASan | 同上 | 7/7 | `experience-asan.log` |
| 2/4/8实际子进程，各1000轮共70,000学习事件及失败恢复/清空/导入/持久裁剪 | 同上 | 精确合并通过，9.71秒 | `transactions.log` |

专项测试见 [tests/native-memory-retention.cpp](tests/native-memory-retention.cpp)。其中旧版的7项失败是一个容量保留缺口在不同场景的表现，不冒充7个独立产品缺陷。编译所得基线、修正版 EXE 与头文件的哈希见 [verified-hashes.json](artifacts/rea-20261021/memory/verified-hashes.json)。

实际候选排名的既有7组体验检查也已回归：使用原词库，固定 `shi` 的“诗”从第13位经主动改选变为第1位，误选receipt撤销、忘记及全清空恢复第13位；原始轨迹在 `artifacts/memory-experience-20261021/18952-134370649339517557-1/rank-trace.tsv`。这个已见用例证明既有闭环未被容量修复破坏，不是新的独立准确率测试。此处不以独立 owner 或子进程代替浏览器、记事本、Word 中的真实 TSF 输入。

## 尚未证明的事项

本轮没有真实用户长期分布、跨实体屏、真实第三方应用学习或商业输入法同机准确率数据，不能据此宣布整体达到微软/Rime水平。容量满时会有确定淘汰，不承诺无限记忆；现有老化、4096票据保留上限、跨三表非原子事务、未耐久事件崩溃丢失及元数据增长边界仍存在。源码改动和测试通过不表示当前已打开的输入程序加载了新 DLL。

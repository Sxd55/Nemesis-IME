# 后台 I/O 的安全快照接口

`LocalMemoryStore.h` 提供值复制 `CopyForIO()` 与无文件 I/O 的 `AdoptSavedSnapshot(const Store&)`，用于将保存/读取从输入所属线程交给后台线程。Store 本身不变成共享可变对象；调用者只在所属线程复制、在单一工作线程对副本读写、完成后再由所属线程采纳。

`CopyForIO()` 捕获所属实例的 refresh serial。副本成功 `Load`、`Save` 或 `Load→Save` 后保留这一初始基线，普通值复制/移动运输结果不会丢失基线。失败 I/O、不匹配的字段数、writer 或路径会被拒绝。所属实例在副本创建后经过 Load、Save、Clear、Prune 或修改清理策略时 serial 变化，旧结果只能放弃并重新排程，不能覆盖更新的所属实例。

`Record` 与 receipt `Undo` 不改变该 serial。采纳时先移除工作副本已经确认的事件，再以磁盘快照为基底重放所属实例余下 pending。generation 已变化则丢弃旧代事件；字段族忘记的 epoch 同样过滤其他应用尚未保存的新拼写/新搭配键。无关键和保存期间新输入保留。采纳只更新内存，不写盘、不加文件锁；调用者还须确保工作线程不再访问被采纳的副本。

验证 `build-memory-snapshot-test.cmd`：8 组 ASan 通过，覆盖保存中新输入、Load-only、Load→Save、跨值运输、重复采纳、所属线程刷新/清空/裁剪拒旧、磁盘 generation 清空、字段族忘记、失败/不同 writer/字段数拒收、保存期间撤销的重放和再次持久化。只使用 `artifacts/memory-snapshot/` 合成数据。

这份接口验证不代表 TSF 的线程生命周期、工作线程唤醒、DLL 卸载、磁盘故障重试或最终端到端延迟已通过；这些由接入此接口的宿主/TSF 测试单独确认。

# 后台记忆持久化与已验证的原生撤销观察

2026-10-20，继续原审核 L02/L06。没有读取真实用户记忆、操作其编辑器或部署。

## 后台持久化

`TextService.cpp` 的 `MemoryIoState` 从 owner 线程复制三份 Store 纯数据；worker 不持 TextService、Engine、Lexicon、COM 或候选窗指针。第一批仍由 1.5 秒延后计时器启动；保存期间 50ms 轮询只检查 future 是否完成，不等待磁盘、不泵送消息。worker 执行 journal、原子快照、重载和学习阻止表读取。

owner 通过 `CopyForIO` / `AdoptSavedSnapshot` 非 I/O 采纳完成副本，重建排序索引。副本启动后新增的 Record/Undo 增量被保留；主线程已 Load/Save/Clear/Prune 则拒收过时副本。清空、导入或焦点重载的请求代次再防止旧批次替换新状态。磁盘失败保留 live pending，以 2–30 秒退避重试，正常结果过时则立即用新快照重试，不误判为磁盘故障。

worker 有 DLL lease，服务析构等待在途批次，再至多尝试一批新增事件，不能携带 DLL 函数指针越过卸载。这里保证有限批次，不宣称设备故障时 Windows 文件 I/O 总能在固定毫秒内返回；未耐久写入的事件依然可能在进程异常退出时丢失。主线程仍承担内存复制和索引重建，词库首次载入、配置检查以及用户显式管理命令不在本轮后台化范围，不能宣称所有主线程 I/O 为零。

## 自动回滚的严格范围

不吞 Backspace/Ctrl+Z，也不改文档文字。仅追踪最近成功上屏、128 个 UTF-16 单位以内的自有范围，在普通非 transitory 上下文中短期观察。每次访问前核对焦点、上下文和隐私元数据；只保留该范围指纹，不保留周围文档。

需同时满足：上屏后 5 秒内、按键前光标精确在所拥有范围末端且内容指纹仍一致；原生按键后 1 秒内收到外部文字更新且确实触及此范围；Backspace 后只移除最后一个字符或代理对，或 Ctrl+Z 恢复事先已知的空选区/本次拼音内容；光标和剩余范围再次吻合。未观察到真实变化、属性更新、重写、未知恢复内容、失焦、敏感范围、自己发起的编辑均不扣学习。

满足上述条件才通过既有 receipt 事务抵销本次提交自己的增量。自动路径只操作内存，不重新读取三表；worker 最终再验证 generation/字段族 epoch。显式菜单撤销仍可先刷新磁盘。失配即失效，不尝试猜测其他应用的任意撤销历史。

实现遵循 Microsoft [OnEndEdit](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itftexteditsink-onendedit) 的只读观察限制，回执请求不改写文档；不把受控 COM 测试视为真实所有编辑器已支持。

## 验证

- `build-background-memory-test.cmd /fsanitize=address /Zi`：6 组生产调度检查，含 clone 后新增事件、清空优先、原子替换故障/退避/重试、clone 后 receipt 撤销、析构 drain 和过时主线程刷新。
- `build-automatic-rollback-test.cmd /fsanitize=address /Zi`：16 组实际生产观察代码检查，含 live range gravity、强弱事件、Backspace/Ctrl+Z、拼音恢复、无变化/不同改写、超期、隐私、transitory、自己写入、属性更新、失焦和重复通知。所有按键保持原生负责。
- 50 组提交事务、32 组成对标点、572 项隐私检查另行回归；限时诊断基础另有 51 项测试。

所有文件仅在 `artifacts/` 隔离目录，测试文档均为合成。没有把这些结果换算成商业输入法准确率、端到端 p95 或真实全应用兼容。

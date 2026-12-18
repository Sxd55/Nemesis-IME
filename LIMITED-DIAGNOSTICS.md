# 限时元数据诊断

日期：2026-10-20。L03 的限时诊断基础接口，默认关闭。仅处理合成测试数据；未读取原文日志、真实输入或学习数据，未部署。

## 接口

- imeprivacy::StartDiagnostics(unsigned durationSeconds = 300, DWORD targetProcessId = 0)：显式开启 1–300 秒；0 或超过 300 返回 E_INVALIDARG。targetProcessId=0 表示本安装目录、当前 Windows 登录会话；非零时同时绑定 PID 和进程创建时间，避免 PID 重用。
- imeprivacy::StopDiagnostics()：立即撤销共享授权。
- imeprivacy::GetDiagnosticsStatus()：返回 active、appliesToProcess、remainingSeconds、targetProcessId、result。UI 倒计时可由设置进程自己的计时器查询。
- imeprivacy::DiagnosticsEnabled()：兼容 bool 查询，仅本进程适用且尚未到期时为 true。
- imeprivacy::WriteDiagnosticEvent(HINSTANCE, DiagnosticEvent, durationUs, HRESULT)：只接受固定枚举事件、数值耗时与错误码。不得把原文映射到数值字段。
- 原 WriteDiagnosticMetadata(instance, force, format) 保留。只识别固定事件码白名单，全部后缀和 printf 参数不格式化、不写入；未知 [tag] 也拒写。旧环境变量 MNEMOSYNE_DIAGNOSTICS、TIP_DEBUG、keylog、force 均不能开启会话。

调用方不得在传给旧日志接口之前先拼装拼音、候选或上下文字符串；改用强类型事件接口。敏感范围仍遵守单独的学习策略，诊断接口不提供读取文本的方法。

## 跨进程与期限

使用页文件支持的 Windows Local 共享映射，名字只由安装目录哈希和登录 AuthenticationId 构成。遵循进程令牌的默认 DACL；这不是对同一用户恶意本机程序的安全隔离。映射内只有版本、原子发布代次、开始/到期 tick、可选目标 PID 和创建时间。没有持久授权文件，没有环境变量永久开关，也没有按键中的磁盘轮询。

有效期用 GetTickCount64 单调时钟。每次写入前重新核对；到期、无效或部分发布的状态直接拒写。所有持有进程退出后授权自然消失，不会在下次启动自动恢复。读取是无等待的有限重试；写入授权竞争或异常中断返回失败并保持禁写。已进入文件写入的调用可能在 Stop 返回附近结束；后续调用均被拒绝。

元数据日志仍在模块目录 tip_debug.log，最多约 128 KiB 后从头写入。写入会打开磁盘文件，仅显式有效会话下发生；多进程争抢文件时允许丢弃诊断条目，不阻塞输入等待锁。日志不包含词条、拼音、候选、按键字符、上下文或用户路径。没有读取、迁移或删除用户历史日志。

## 验证

build-diagnostic-test.cmd /fsanitize=address /Zi 通过 **51 项**合成检查：默认/环境变量禁用、固定码白名单、原文后缀排除、耗时/HRESULT、未知枚举拒写、实际子进程共享开关、不同安装目录隔离、所有持有者退出后的授权消失、PID/创建时间范围、真实 1 秒自动到期、Stop 后禁止写入、损坏/超时长授权拒绝。

测试只在 artifacts/diagnostic-session/ 的独立目录和子进程内操作，不是实际应用输入、设置 UI 或安装部署验证。集成方须更新旧“环境变量开启诊断”测试预期，并在生产调用点移除提前格式化原文的调试分支。

## 生产接入

TIP 构造时持有此安装的共享映射，设置窗口关闭不会提前终止尚有 TIP 存活的授权。候选计算、提交事务、标点事务和后台记忆保存现记录实际 QPC 微秒耗时及 HRESULT；仍不格式化旧日志参数，不采集输入原文。572 项隐私回归已改为显式限时开启，旧环境变量不能启用。

该调试日志写入只在主动开启的限时诊断内发生，正常打字默认无这些磁盘日志；它不是持续性能追踪或已经测得的市场输入法对比。第二轮设置审定已通过，控制由 `settings-diagnostics.h` 正式接入个人记忆分区，显示默认关闭、倒计时与立即停止；未使用实际输入作诊断验收。


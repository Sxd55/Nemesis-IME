# 本地记忆：输入范围与日志保护（L03）

本轮按已批准的 L03 实施代码基础；未部署，没有读取、导出或清除实际用户学习数据与旧日志。

## 已完成

- `CscLog::Commit/CommitSeq` 保留调用兼容性，但不写任何文件；返回 false，清空旧 sequence/ticks 输出。学习不再依赖外部 CSC 原文通道。
- `TextService` 的 `TipLog` 不解释可变参数；即使原调用使用 `force=true`，也不能落输入原文。旧 `TIP_DEBUG` 和 `keylog` 无法恢复原文记录。
- 仅设置 `MNEMOSYNE_DIAGNOSTICS=1` 时写诊断，内容限固定事件标签、时间、PID，文件上限约 128 KiB。不会写词条、拼音、候选列表、按键、上下文或用户路径。`_KeyLog` 为兼容 no-op。
- `TipCrumb` 为兼容 no-op，不在内存环形缓冲中保存输入内容。崩溃日志只保留时间、PID、异常码、模块文件名及地址/偏移；不写寄存器、栈或进程 minidump，不替换宿主的异常过滤器。
- `learning-privacy.h` 提供 `imeprivacy::ReadLearningPolicy(context, editCookie, insertionRange)`，在调用方已有 TSF 编辑锁内读取 InputScope 元数据，不读取文档文本、不申请新编辑会话。密码、PIN、私人模式、专用身份/联系方式及文件路径输入框禁学；普通文本/聊天/搜索与未提供 InputScope 的正常范围允许。元数据读取失败仅禁本次学习，不阻止上屏。
- 调用方须在成功上屏事务中执行该策略；禁止学习时还须清空分段累计与上一词上下文，避免私人字段的内容通过下一次普通提交间接进入记忆。此接入由提交事务模块负责。

## 验证

运行 `cmd.exe /c build-memory-privacy-test.cmd`，568 项合成检查通过：

- COM 接口形状的模拟范围/属性对象验证密码、private、PIN、普通范围、缺省值和错误路径，检查引用计数与不会隐式申请会话。
- 500 次 CSC 调用不创建原文日志，旧输出 token 被清空。
- 默认关闭与 `TIP_DEBUG=1`/`force=true` 均不能开启原文日志；显式诊断也只含事件代码，合成私密字符串未出现。

测试只使用 `artifacts/memory-privacy/` 的合成数据，不接触安装目录。旧 `test_learn.cpp` 场景 8 已改为无原文文件回归；其旧选择策略场景 9 不作为新排序策略的验收依据。

## 限制

InputScope 取决于应用是否正确提供，不能把它当作对所有隐私文本的内容识别。普通文本框中的姓名/术语可以进入本地词条记忆；不会因日志停写而删除已有词条。旧版本进程可能继续执行旧代码，发布后仍需正常重开相应应用。这里的合成接口测试不代表所有编辑器与浏览器已完成实际输入验证。

## 一手接口依据

- [ITfInputScope](https://learn.microsoft.com/en-us/windows/win32/api/inputscope/nn-inputscope-itfinputscope)：GetAppProperty/GUID_PROP_INPUTSCOPE 获取输入范围。
- [ITfReadOnlyProperty::GetValue](https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfreadonlyproperty-getvalue)：在有效编辑锁读取属性并释放 VARIANT。

所有新增辅助代码均为 header-only，沿用当前构建链接列表，无新编译单元或外部依赖。

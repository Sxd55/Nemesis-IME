# 原生任务栏中英状态：2026-10-24

用户对独立样件直接回复“审核通过”，授权记录为 [approved-selection.json](proposals/taskbar-indicator/approved-selection.json)。已将“中／英＋既有九音·泉影标识”接入原生 TSF，封包并更新已安装组件。网页样件保持冻结，不能用它代替真实任务栏验收。

| 阶段 | 结果 |
| --- | --- |
| 源码 | 完成：原生状态按钮、点击／Shift 共用模式切换、系统模式同步、失焦和不可输入保护 |
| 受控验证 | 51 项新增 ASan；原有 280 项打字／记忆 ASan；15 项真实 Windows TSF ASan；30 轮 DLL 安全与 3 轮封包 DLL 原生激活通过 |
| 封包 | 2026.10.24.1 / native-taskbar-inputmode-1，8 个内嵌文件逐项匹配 |
| 磁盘部署 | 8 个安装文件匹配，配置哈希不变；两个系统能力类别已通过管理员注册并由新进程确认 |
| 真实使用 | 本轮未自动操作真实任务栏或第三方应用；现有应用可能仍保留旧 DLL，正常重开后加载。实体多屏及所有应用输入仍待验 |

## 行为与实现

[InputModeIndicator.h](InputModeIndicator.h) 实现 `ITfLangBarItemButton`、`ITfSource`、模式和焦点订阅，以 `GUID_LBI_INPUTMODE` 提交给 Windows。模式按钮位于品牌图标左侧；品牌图标继续来自现有 DLL 图标资源。位置、间距、系统文字颜色与缩放由 Windows 管理，网页样件的整块任务栏背景不进入正式程序。[微软输入法要求](https://learn.microsoft.com/en-us/windows/apps/develop/input/input-method-editor-requirements)、[语言栏对象](https://learn.microsoft.com/en-us/windows/win32/tsf/language-bar)说明了这条接口路径。

模式同步使用线程级 `GUID_COMPARTMENT_KEYBOARD_OPENCLOSE` 和 `GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION`，只改变 Native 位，保留其余转换标志。对系统修改也订阅通知。`TextService.cpp` 中点击按钮和 Shift 调用同一切换事务：已有拼音先按原字母提交，成功后切换；写入或同步编辑锁失败则保留拼音与模式；光标恢复失败不重复提交；旧输入框的拼音不能写入新焦点。纯模式切换不生成错误学习记录。[微软预定义状态](https://learn.microsoft.com/en-us/windows/win32/tsf/predefined-compartments)说明状态类型与所属范围。

无焦点、空上下文、只读、不可编辑或后台服务时禁用按钮。失活时解除系统订阅并移除按钮；被系统暂时持有的旧按钮不再调用已经销毁的输入服务。生成真实单色 HICON，使用 `TF_LBI_STYLE_TEXTCOLORICON` 让系统适配浅深背景；按系统小图标尺寸生成，不修改宿主的 DPI 感知级别。[GetIcon 约定](https://learn.microsoft.com/en-us/windows/win32/api/ctfutb/nf-ctfutb-itflangbaritembutton-geticon)明确要求此样式使用单色图标、调用方释放句柄。

`Register.cpp` 新增 `SYSTRAYSUPPORT` 和 `INPUTMODECOMPARTMENT` 两项类别。不以显示任务栏为由声明未经验证的 Store 应用支持。当前机器通过专用类别工具更新既有 CLSID 的这两个能力；未修改输入法列表、默认输入法、品牌图标路径或 COM DLL 路径，也未运行完整安装器。[微软类别定义](https://learn.microsoft.com/en-us/windows/win32/tsf/predefined-category-values)允许独立声明系统托盘兼容。

## 测试证据与过程中的失败

完整证据：[results.json](artifacts/taskbar-indicator-native-20261023/results.json)，复核命令：

```powershell
python tools/verify-inputmode-release.py --deployed
```

- `native-input-indicator-asan.log`：51 项，包括实际模式与按键放行、组合串提交失败、跨输入框、回调内取消订阅／断开、40 个生命周期，以及 1,000 次图标请求无 GDI 泄漏。
- 同目录另 10 份 `native-*-asan.log`：原有 280 项，涵盖左右选词、拼音编辑、空成对退格、提交、焦点、标点与隔离记忆撤销。转换和个人记忆源文件未改，未重测或声称候选准确率提升。
- `real-tsf-asan.log`：真实 Windows 线程管理器以 `NOACTIVATETIP` 运行，未选择用户输入法；15 项通过，包括系统 AddItem/GetItem、模式状态写入／事件、上下文禁用／空上下文和移除。
- `release-dll-check.log`：30 轮 DLL 安全检查；将发布 DLL 复制到 `dll-fixture` 后经 COM 激活 3 轮，确认按钮注册、点击后实际英文键放行、外部切回中文、失活与卸载。使用自有隐藏预热占位窗口防止启动候选辅助程序，数据路径限定测试副本，不访问真实学习表。
- [native-mode-icons.png](artifacts/taskbar-indicator-native-20261023/native-mode-icons.png)：生产图标生成器的离屏绘制，16/20/24/32/48px；不是实际任务栏截图。

真实接口初次检查为 13/15：测试错误地用客户端编号 0 写上下文状态，Windows 返回 `E_UNEXPECTED`；移除成功后 Windows 返回 `S_FALSE`，旧测试却要求失败 HRESULT。改用本次激活的客户端编号并按 API 返回语义检查后 15/15。保留 `real-tsf-initial-failure.log` 和 `real-tsf-diagnostic.log`，未把初次失败抹去。

普通权限注册返回 `E_FAIL`，记录在 `registration-without-elevation.json`。随后管理员调用两次 RegisterCategory 返回成功；同进程枚举仍取旧缓存，初版验证器因而返回 1。独立新进程 `registration-fresh-query.json` 已确认两个新增能力，原有两个类别仍在。`registration-applied.json` 合并原调用与新进程证据，保留初版验证退出码；专用工具／脚本已改为要求新进程验证。未反复提权或改用手工注册表写入。

## 发布与保留项

安装包：[dist/MMfreeIME-Setup.exe](dist/MMfreeIME-Setup.exe)，15,263,368 字节。

SHA256：`9cd61306bb412c1f2499992bebac9bf076900e0c453c5143eb4452054725584a`。

部署到 `C:\Users\24122\AppData\Local\MMfreeIME`，备份为 `artifacts/taskbar-indicator-native-20261023/installed-backup-20261024-023909/`。只重启自有候选辅助程序，新 PID 21892；未关闭用户应用。`deployment.json` 的 `registrationChanged:false` 指组件更新脚本没有修改注册；本轮另有两项能力类别更新，以独立 `registration-applied.json` 为准。

配置 SHA256 前后均为 `f29074f8b83597bf9529f5932c8f20f63ce5b364071103b93fd2355c72ac0827`：25 号、14px、成对标点开启。28 个视觉源、10 套已审预设、设置中心、九音·泉影 Logo、原词库、Windows 转换源及个人记忆／Store 源码保持。未直接读取、迁移或修改真实学习表。

`before/` 留存改动前源码／视觉与旧包；最终源码封存在 `release-source-final/manifest.json`。较早 `release-source/` 是提权注册验证器修订前快照，保留作过程证据。不要用上轮的 `verify-desktop-release.py` 验证本轮版本，它冻结的是 2026.10.23.1。

# 公开仓库更新后端

2026-10-20。实现为 `update-service.h` 和 `settings-updates.h`，与输入和个人记忆隔离。用户第二轮审核已同意设置布局、记忆管理、更新功能与名称迁移；Logo 全部要求修订，尚无选定图标。正式版本由 `build-version.h` 提供，当前没有真实发布仓库，不填写虚构地址。新配置默认关闭自动检查，仓库为空时暂停请求。

`mnemosyne::updates::Check(options, installedVersion, manual, nowUnix)` 返回独立结果。`Options` 默认 `automatic=false`、仓库空白。空仓库、非法地址、未知版本、自动检查关闭或一天内重复自动检查均在传输之前结束。用户明确配置公开 GitHub 仓库后，调用方可在后台执行检查；`result.attempted` 为真时记录 `lastAttemptUnix`，避免离线和限流重复请求。字段应由设置端持久化，库本身不读取真实配置。

真实传输只请求固定 `api.github.com` 的 `/repos/{owner}/{repo}/releases/latest`；HTTPS 保留系统证书验证，禁用重定向、Cookie 和自动认证，不使用访问令牌、不上传任何用户输入、记忆或设备标识。每步超时 5 秒，循环总时间检查 20 秒（当前阻塞调用最多再占 5 秒）；响应最多 1MiB。应在设置进程的后台工作线程调用，不能在 TSF 按键线程或 UI 绘制中同步调用。

后端严格比较 SemVer，忽略构建后缀、不降级、不推荐草稿和预发行版。解析具有深度、节点和体积上限，拒绝重复字段、非法 UTF-8 和转义。GitHub 所有者及仓库名按大小写不敏感校验，标签与文件名保持大小写。只接受同一仓库发布页及同一版本的 `Mnemosyne-Setup.exe` / `MMfreeIME-Setup.exe`。可用时提取服务器 SHA256 元数据；这不是独立的发布者签名验证。

失败、私有或缺失仓库、无正式发布、限流、无法连接和格式错误各有明确状态，不会把失败显示为“已是最新版”。发现新版本但没有安装资源时仍返回新版本与验证后的发布页，不能误报当前。这里只检查与提供信息，**没有下载、执行、静默安装或修改真实自动更新配置**。后续正式设置接入应让用户在验证后的发布页自主下载；如果增加应用内执行，还需完整下载校验与明确操作，不能仅凭 JSON 中的 URL 自动执行。

验证：`build-update-test.cmd /Od /Zi /fsanitize=address`，88 项检查加 5000 个有界解析器随机输入，全部在内存中注入 fixture，不连接真实网络。覆盖 URL/域名/路径、SemVer 规则、默认离线、自动周期和时钟倒退、旧版本与新版本、HTTP 错误、响应上限、非法 JSON/Unicode、异源资源、摘要、传输异常。未验证用户未来仓库的真实发布链路；仓库由用户开源后提供。

接口依据：[GitHub Releases API](https://docs.github.com/en/rest/releases/releases#get-the-latest-release)、[WinHTTP 选项](https://learn.microsoft.com/en-us/windows/win32/winhttp/option-flags)。

## 获批后的原生设置接入控制器

用户第二轮导出已同意布局、记忆、更新与名称，Logo 仍需修订。`settings-updates.h` 因而新增实际 `imesettings::UpdateController`，由两份原生设置程序持有；不在 TSF DLL 或候选进程中常驻。`Initialize(g_iniPath, MNEMOSYNE_VERSION)` 读取同一配置的新 `[updates]` 节，当前版本来源为 root 的 `build-version.h`，不代表已有公开仓库。

- `GetSnapshot()` 提供自动检查、仓库、忙碌、结果文字、新版本与发布页按钮状态。
- `SetRepository()` 校验并保存，`SetAutomatic()` 保存开关；仓库空时即使开关开着仍暂停。
- `MaybeCheckAutomatic()` 只在设置窗口打开且主动选择自动检查后调用；`CheckNow()` 为用户显式检查。
- 请求在独立线程执行，线程不持有 HWND、控件或控制器指针。设置用 `kUpdateRepaintTimer` 与 `Poll(HWND)` 读取结果，忙碌结束即停计时。
- `Shutdown()` 或更改仓库/开关使旧结果失效。关闭设置不等网络、不对旧 HWND 发消息；已有有界请求可以收尾，不能解释为可随时中断正在阻塞的 WinHTTP 调用。
- 请求开始前原子保存 `last_attempt_unix`，关闭后重开不能绕过每日自动检查间隔。自动请求使用旧时间判定请求资格，不会因刚写的新时间把自己误判为“尚未到期”。
- 新配置的原子替换保留旧键、未知键与其他 INI 节。原设置的全量 `SaveConfig` 必须调用 `WriteFields(fout)`，避免普通字号/预设保存抹掉更新偏好。
- `OpenReleasePage(HWND)` 只在发现新版本后打开再次校验的同仓库 HTTPS 发布页，不执行任何安装资源。

`build-settings-update-test.cmd /Od /Zi /fsanitize=address` 的 37 项检查通过：合成旧配置迁移、非法保存失败不改原值、其他配置保留、默认离线、真实 fixture 自动到期请求、跨重开限速、全量保存、慢请求不阻塞、重入阻止、仓库变更丢弃迟到结果、关闭无回调、缺版本暂停和清空仓库。只使用 `artifacts/settings-updates/`，没有真实配置、实际 HTTP 或浏览器操作。正式界面集成与安装结果另由主任务验证，不能仅凭控制器测试宣称已部署。

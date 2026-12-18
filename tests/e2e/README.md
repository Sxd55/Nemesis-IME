# Playwright 自动化入口

在项目根目录执行：

```powershell
npm ci
npm test
```

当前 Windows 默认使用已安装的 Microsoft Edge，无需额外下载浏览器。其他系统先执行 `npm run test:install` 安装 Chromium；Linux CI 可执行 `npx playwright install --with-deps chromium`。依赖版本锁定在 package-lock.json。

## 常用命令

```powershell
npm test                  # 无界面执行全部回归
npm run test:headed       # 显示测试浏览器
npm run test:ui           # Playwright 交互测试面板
npm run test:report       # 打开上一次 HTML 报告
npm test -- --grep WebGL  # 只运行实时材质回归
```

测试会自动构建两个独立样件并启动 `127.0.0.1:8877` 测试服务，结束后自动关闭。不会复用 8766 用户审核服务，也不连接用户浏览器配置或保存的审核状态。端口已占用会报错而不是接管其他服务。

可设置环境变量：

```powershell
$env:IME_TEST_PORT = '8878'
$env:PW_BROWSER_CHANNEL = 'chrome' # 默认 Windows 为 msedge；其他系统为 Chromium
# 或指定浏览器路径：$env:PW_EXECUTABLE_PATH = 'C:\...\chrome.exe'
npm test
```

## 覆盖范围

两套 Playwright 测试运行 67 个具名检查，并把逐项结果附入报告：

- 四模块单文件 35 项：五套预设、625 种模块配置组合、五种滑动与翻页效果、九候选时长、高频更新、解码打断、火花清理、减少动态、390px 长词、键盘、模拟 WebView2 消息 / 尺寸 / 单次上屏、file:// 离线运行。
- 实时 WebGL 32 项：三种材质真实像素变化、GPU 错误检查、15Hz 输入复用上下文、暂停停止绘制、减少动态、资源销毁、窄窗布局、双预览和只读审核核验。

625 组合检查验证独立配置值，非 625 种动态的逐像素视觉验收。动态保留实时行为检查与截帧；截图不作为未经用户批准的设计基线，也不自动修改审批结果。现有两份 verify.playwright.js 仍可被 MCP 调用，新增参数仅让 CLI 使用不同端口、相对路径和产物目录。

## 产物

- `artifacts/playwright/report/index.html`：HTML 报告，含具名检查 JSON 与截图附件。
- `artifacts/playwright/results.json`、`junit.xml`：机器可读 / CI 报告。
- `artifacts/playwright/results/**/checks.json`：67 项具名检查详情。
- `artifacts/playwright/results/**/screenshots/`：桌面、手机、预设与动态截帧。
- 失败时保留每个隔离上下文的 `context-*.zip` trace 与当时页面截图；成功时清理 trace，保留普通截图。可用 `npx playwright show-trace <zip路径>` 查看。
- `production-before.json`、`production-after.json`：正式四个 UI 源文件的 SHA-256；如测试期间被修改，整次测试报错。

测试产物在已忽略的 artifacts/ 下，node_modules 也不会进入 Git。测试不修改正式 UI、发布产物或真实审核记录；不替用户选择留用。此入口验证浏览器层，不代替 Windows TSF / HWND 焦点、多屏 DPI 和实际 WebView2 原生接入测试。

实现参考：[Playwright 配置](https://playwright.dev/docs/test-configuration)、[Web server 生命周期](https://playwright.dev/docs/test-webserver)。

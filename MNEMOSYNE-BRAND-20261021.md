# 九音·泉影正式图标接入

2026-10-21。依据用户上传的第四轮原始审定，`chorus-violet=keep` 且 `selectedLogo=chorus-violet`，金冠与藏卷均reject。已逐字备份并校验SHA256，不改写用户浏览器审定。

正式SVG、ICO与PNG位于 `assets/brand/`，只使用获批九音形状与紫色配色；包括16–256px九档、应用底板与两种系统背景的透明标志。设置中心标题栏、任务栏大小图标、个人记忆窗口、EXE文件及安装包均接入；TSF语言配置注册从空图标路径修正为自身DLL的第一组图标。没有新增重复语言栏按钮，不改变输入逻辑、候选皮肤或学习数据。

公开版本升为 `2026.10.21`，为更新比较提供独立版本。内部安装文件名继续保留 `MMfreeIME-Setup.exe`，GUID/CLSID与原数据路径不变。此前2026.10.20安装包保存在 `artifacts/release-history/2026.10.20/`。

最终交付 `dist/MMfreeIME-Setup.exe`，15,762,525字节，SHA256 `3d83ee408d6bcf33591029c00b9b9b05fe0afdd9e6554642ad334339f3cd6344`。8个payload与release逐字节一致，source/release与原词库保持一致，管理员清单已从最终EXE提取核对。5个模块的135个ICO图像匹配、1,535次原生尺寸/Alpha检查、700次生产helper的DPI替换通过，无GDI/USER增长。32张原生设置绘制样本、真实适配器合成动作/保存与30次发布DLL回归通过。

验证包含已审SVG几何一致性、原生图标资源和alpha解码、多DPI窗口图标生命周期、设置原生绘制和动作保存、封包8组件一致性及DLL加载/卸载检查；具体结果见 `BRAND-RESOURCE-VALIDATION.md`、`artifacts/brand-package-validation.json` 与 `artifacts/brand-settings-test.log`。这些检查不等同于实际Windows语言切换列表/任务栏缓存的端到端验收。

本轮只生成安装包，未运行安装器、注册真实系统、部署或读写真实学习数据。安装新版本后图标才会在系统中更新，系统自带“中/英/简体”文字仍由Windows管理。Logo已经选定，原先“尚无选定Logo/图标待审”的状态由本记录取代；输入质量与真实应用兼容的未完成项仍见 `proposals/mnemosyne-review/IMPLEMENTATION-STATUS.md`。

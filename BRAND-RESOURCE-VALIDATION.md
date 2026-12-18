# 九音 · 泉影：原生资源验证

2026-10-21。用户第四轮JSON选定 `chorus-violet`。这里验证正式构建的图标资源，不执行安装或读取实际用户配置、学习数据。

## 验证对象

`build-brand-resources-test.cmd` 编译并运行 `tests/native-brand-resources.cpp`，默认读取 `artifacts/release/` 下的：

- `tip_x64.dll`
- `MMfreeSetup.exe`
- `MMfreeWebUI.exe`
- `installer-stub.exe`
- 最终 `MMfreeIME-Setup.exe`

每个模块须包含三组品牌资源：101为应用磁贴，102为浅色系统背景上的透明紫墨图形，103为深色系统背景上的透明雾紫图形。各组含16/20/24/32/40/48/64/128/256九档；输入指示器所用颜色与应用磁贴分别取自已审稿，不把图标浅深对比度适配扩展成输入法预设配色切换。

## 检查方式

模块使用 `LoadLibraryExW(LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)` 作纯资源映射，**不会运行DLL入口、EXE入口、注册函数或安装器**。

1. 读取三个 `RT_GROUP_ICON`，核对九档尺寸与图像长度。
2. 对每项 `RT_ICON` 与对应源ICO中的图像数据逐字节比较，防止漏资源、旧资源或某一档错配。
3. 用Windows `LoadImageW` 载入指定尺寸，再通过 `GetIconInfo` 和32位像素数据确认真实尺寸、透明角、抗锯齿Alpha及非空图形。64px及以上额外检查已审颜色的实际不透明像素：应用 `#D4C3E1 / #34283F`、浅背景 `#604C76`、深背景 `#CDBBDC`。
4. 使用原生 `DrawIconEx` 把16–64px图标按实际尺寸画在浅深背景上，输出 `artifacts/brand-resources/*-icons.png` 供目视核查；不把大图缩小冒充小尺寸图标。
5. 用自己的隐藏测试窗口执行正式 `brand-icons.h` 的图标生命周期。每模块20轮96/120/144/192/240/288/384 DPI，核对类图标、`WM_GETICON`、实际尺寸、Alpha和owned属性，释放后GDI/USER对象数量必须回到基线。系统为80/96px等非原档做插值时不要求保留精确RGB；原始九档仍逐字节与实际色值双重核验。

运行结果写入 `artifacts/brand-resources/validation.json`，标准输出记录模块、逐字节图像与原生Alpha检查数量。单独的资源测试程序没有安装、注册、网络或读取个人数据的路径。

## 当前状态与边界

正式最终包 `3d83ee408d6bcf33591029c00b9b9b05fe0afdd9e6554642ad334339f3cd6344` 已完成此验证：5个模块、135个原始图像逐字节匹配、1,535次原生Alpha/尺寸检查、700次正式helper DPI替换、GDI/USER对象无增长。`validation.json` 和 `run.log` 保存实际结果。资源绘制截图已目视检查，三档材质/颜色和小尺寸图形均清晰，透明边缘没有白底。

第一轮测试曾错误要求80px原生插值图中保留完全相同的RGB像素，因此被测试断言拒绝；已将精确色值检查限于实际原始资源档位，所有缩放档仍保留尺寸/Alpha/生命周期检查。未为此修改生产图形或颜色。

上述检查验证资源嵌入、Windows原生图标解码与绘制；不代表已完成资源管理器缓存刷新、真实任务栏/语言栏图标选择、多个DPI实体屏切换或系统主题切换的端到端验收。它也不会改变当前已安装输入法。

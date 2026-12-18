# Mnemosyne · 九音 · 泉影

用户第四轮明确选定 `chorus-violet`，另两套淘汰。原始审定：`proposals/mnemosyne-review/round-4/review-export-20261021.json`，SHA256 `a6bbf68dbe2c9152b2efcf76108c3a04680ff4714eddc6144e233cb6582f885d`。

本目录只保留获批的图形和配色；九个path与原审稿逐项一致。应用图标原样使用深紫底 `#34283F`、雾紫符号 `#D4C3E1`；透明底标志浅背景用 `#604C76`，深背景用 `#CDBBDC`。后两档是系统背景的对比度适配，不恢复候选窗深浅主题切换。

`tools/build-brand-icons.cjs` 使用本地 Edge/Playwright 直接把已审SVG按每个目标尺寸栅格化，生成16/20/24/32/40/48/64/128/256px PNG和ICO；不改变几何、不使用网络字体或外部图片，不运行安装器。`manifest.json` 记录原SVG与ICO的哈希。`approved-brand-png.h` 是设置标题栏的透明标志内联资源。

| 资源ID | 文件 | 用途 |
|---|---|---|
|101（第一组）|mnemosyne.ico|应用文件、设置任务栏、Windows输入法配置图标|
|102|mnemosyne-light.ico|浅色系统背景的透明标志|
|103|mnemosyne-dark.ico|深色系统背景的透明标志|

`mnemosyne-brand.rc` 将三组嵌入设置EXE、候选宿主EXE、TSF DLL和安装器。配置注册API使用DLL路径与零基图标索引0，不能把101当作该API的图标索引。设置及个人记忆窗口按DPI重新载入16/32px基准图标，并在窗口释放时销毁自己拥有的HICON。

此接入不修改CLSID、语言配置GUID、注册身份、内部文件名或学习目录。Windows自己管理的“中/英/简体”文字不由此标志替换。只有安装/重新注册新版本后，当前系统才会采用新的输入法配置图标；构建包不等于已部署。

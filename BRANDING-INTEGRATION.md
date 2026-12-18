# Mnemosyne 名称与第二轮审定

**最新状态（2026-10-21）**：第四轮已明确选定「九音·泉影」`chorus-violet`，金冠/藏卷淘汰。原始审定备份为 `proposals/mnemosyne-review/round-4/review-export-20261021.json`，SHA256 `a6bbf68dbe2c9152b2efcf76108c3a04680ff4714eddc6144e233cb6582f885d`。正式多尺寸资源和原生接入见 `MNEMOSYNE-BRAND-20261021.md`。以下保留历史审定依据；此前“Logo待选”不再代表当前状态。未运行安装器/部署，新图标尚未在当前安装生效。

2026-10-20。原审定文件逐字节备份在 `proposals/mnemosyne-review/round-2/review-export-20261020.json`，SHA256 为 `18dd2c2feefb035ac0ae953041331f186f18484e1ba6396f7b2bcea603697e55`。

设置布局、个人记忆、更新功能、名称迁移四项均为 keep。三套 Logo（九章、泉回、叙刻）均为 revise，`selectedLogo` 为 null。因此名称可正式接入，但不能把任何旧 Logo 当作已选定方案。`settingsDemo` 是样稿试用值，不覆盖安装配置的预设、字号或自动更新意愿。

正式外显名称统一为 Mnemosyne，包括 TSF 语言配置描述、设置窗口、安装提示、宿主窗口标题。原有 CLSID、语言配置 GUID、数据目录、IPC/窗口类名、内部文件名和注册路径继续兼容，避免生成第二个输入法身份或丢失学习数据。安装文件仍叫 `MMfreeIME-Setup.exe`。

公共版本由 `build-version.h` 定义，安装包清单与设置更新比较使用同一个版本字符串。新显示名要在安装或重新注册对应版本后才会反映到 Windows 的配置列表；仅生成包不改变已注册名称。旧 DLL 已加载的程序也不会被自动关闭。

未选定 Logo 时保留现有图标，不把网页中的系统图标模拟当作已经更换了任务栏或输入指示器。后续 Logo 继续独立审核，选定后才制作和嵌入多尺寸 ICO，并核验不同 DPI、任务栏和语言切换列表。

第三轮用户审定已逐字备份为 `proposals/mnemosyne-review/round-3/review-export-20261020.json`（SHA256 `80f167217897358a89efc6f13935e7ab64ac53aa96bcde76ae27751c18f59f96`）：九音需“颜色配色根据她的传说修改下”，忆折与复声淘汰，仍无选定Logo。第四轮位于 `proposals/mnemosyne-review/round-4/index.html`，仅保留九音完全相同的九个path，提供金冠、泉影、藏卷三套配色及浅深系统背景适配；这里的浅深是图标对比度适配，不恢复输入法预设主题切换。配色明确为基于文献线索的设计演绎。三档浏览器、几何一致性、小尺寸、对比度与空白审核导出检查通过；全部待审，正式图标不变。

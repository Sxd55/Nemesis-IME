> 本文件按历史轮次累积。最新 **2026.10.22.2 / paired-backspace-1 已封包并部署**，安装8文件与新包一致、完整配置及28已审源不变；只重启候选辅助程序，已开应用可能持旧DLL。前次.4/.1也已部署。最新证据 `TYPING-FIXES-20261022.md`；下方“未部署”等说明仅限各历史轮次。

## 2026-10-22 空成对标点退格

五组中文空成对符号单次退格已接入。冻结同45项25→45通过，另221项TSF ASan及30次发布DLL检查通过；完整配置保留25号/14px/成对标点开。本轮无候选UI视觉修改，8组件部署后哈希一致，仅重启辅助程序52312→77972，备份 `artifacts/typing-fixes-20261022/installed-backup-20261022-005955/`。旧DLL应用需正常重开，真实应用/实体多屏没有本轮验收结论。

用户同时授权的候选准确性仍未修好：Windows原始公有转换存在错句，扩容和隔音符无改善，分段实验未达门槛而不接入。正式转换、个人记忆及Store源不变，不计准确率提升。用户接受重新积累记忆，不要求旧表迁移；未直接读改真实学习表。详见 `TYPING-FIXES-20261022.md`、`artifacts/typing-fixes-20261022/results.json`。

## 2026-10-22 左右键选词恢复

裸左右恢复选择候选与跨页，空格确认当前选择；Shift＋左右编辑拼音，Home/End、正文鼠标定位及上下选词保留。独立22项导航从11项通过恢复为22项，另199项TSF ASan与发布DLL30次检查通过；缓存后端170项沿用相同源码的上一续段检查。660条×3完整候选与边界和.4一致，28份皮肤/设置/Logo源哈希不变。

新包15,237,768字节，SHA256 `7446e3a33fa08328f4fd1fd1400be18dbdd312ae6203b32af3b17af127534d61`。本地00:06已更新 `C:\Users\24122\AppData\Local\MMfreeIME`，8载荷文件一致，style25/font_size14/smart_punct1及完整配置哈希不变。只重启候选辅助程序46016→52312，未运行安装器、重新注册或关闭用户应用，未直接读改真实学习表。备份为 `artifacts/candidate-arrows-20261021/installed-backup-20261022-000652/`。原生真实第三方输入验收仍未完成；磁盘部署不证明已开应用内存中的DLL已经替换。


## 本轮安装结果

用户已明确授权接入留用预设、留用特效，以及去掉拼音栏的五套四模块预设。

新增编号 14–19：新拟物派、赛博朋克霓虹、街机 CRT、酸性切片、波普艺术第二版、合成波修正版。编号 20–24：暗夜聚光、电光脉冲、极光流体、矩阵解码、流金铬影。保留原有 0–13 配置；生成式在候选窗菜单归入同一组的四种原版效果。三套未审 WebGL 外观没有接入。

使用输入法设置中的“风格化 UI / 通用滑动 / 动态特效 / 翻页文字”选择；点击保存。候选窗右键同样提供四模块选择，修改即时保存。配色仍兼容原 theme 数字配置。ui_slide / ui_dynamic / ui_page 为独立数字配置，-1 为跟随预设。

构建：`node build-ui.cjs` 从 candidate-template.html、approved-presets.css、approved-five.css、approved-renderer.js、approved-bridge.js 和本地 Anime.js / contour.js 生成完全内联 cand_web.html。历史审核页面使用冻结的 candidate-template.html，不会嵌套新正式渲染器。原生成式渲染源未改。

原生更新：MMfreeWebUI.cpp 使用网页实际 contentOffsetX/Y 对齐可见面板，窗口总尺寸包含透明安全区及额外阴影余量。空候选隐藏。TextService.cpp / CandidateWindow.cpp 支持编号至 24，并取消把纸白 12 错映为经典 11 的逻辑。MMfreeSetup.cpp 与旧 tip_settings.cpp 同步四模块入口与持久化。

验证：`npm test` 三组通过，包括原有 35 + 32 项检查、正式 25 编号遍历、各模块选项、无拼音 DOM、安全区尺寸、100 次连续更新、单次点击上屏、菜单保存及空候选隐藏。报告 artifacts/playwright/report/index.html。原生 tests/native-ui-probe.cpp 对实际安装的 WebView2 候选宿主逐一发送 25 个编号并检查尺寸、可见性、不抢焦点和空候选隐藏；实机截图 artifacts/native-installed.png，结果 artifacts/native-ui-probe.txt。此为真实宿主桥接测试，不等同于逐个程序中的实际 TSF 键盘输入测试；原生测试环境缩放为 150%。

安装目录：C:/Users/24122/AppData/Local/MMfreeIME。已替换 cand_web.html、MMfreeWebUI.exe、MMfreeSetup.exe、tip_x64.dll，逐文件 SHA256 与构建一致；保留原 tip_config.ini 与词库。备份目录 ui-backup-20261016-003024。旧 DLL 仍可能驻留在已打开的编辑器、微信、钉钉、Word、浏览器、ChatGPT 或资源管理器进程中；重新打开相关程序或注销登录后才加载新版，不自动关闭用户程序。

回退：关闭候选宿主，将备份中四个同名文件还原至安装目录，正在使用的 DLL 先改名保留，再复制备份；必要时同时还原备份 tip_config.ini，重启相关输入程序。不得删除词库或用户词条。

## 翻页右侧裁切修复

用户报告翻页后候选窗及右键菜单在同一竖线截断。原生复现记录 artifacts/resize-before.txt：DOM 确定窗口宽 942 物理像素后，后续 SHOW 消息将它覆盖为估算宽 707，而网页等尺寸时不重复上报，导致持续截断。MMfreeWebUI.cpp 已删除按字数估算并覆盖 g_cssW/H 的逻辑，翻页只更新数据和定位，尺寸以 DOM resize 消息为准。

approved-renderer.js 改用 wrapper.offsetWidth/offsetHeight 回传布局尺寸，避免首次出现时 getBoundingClientRect 测到缩放动画中的较小尺寸。原生 tests/native-resize-regression.cpp 对同样候选列表连续翻页验证不被缩窄、保持高度和焦点，允许页码数字的自然字宽增加；五次均通过，见 artifacts/resize-after.txt。Playwright 正式预设测试增加“回传内容尺寸等于布局尺寸”的断言，全部四组通过。此轮仅部署候选 HTML 与 WebUI 宿主，不替换 TSF DLL 或修改预设视觉。

## 酸蚀箔膜 B04 正式替换

用户第三轮仅留用 B04 折光扩场并明确要求替换原版，其他四版淘汰，无附加备注。审定备份 proposals/acid-refinements/round-3/review-final.json。approved-acid.css/js 替换酸性切片 style=17 的外观及默认特效，不增编号，不改配置或词库。build-ui.cjs 已包含两份内联源码；浅色酸蚀箔面，深色炭黑金属膜，28/22 与 14/11 像素切口确保等角，滑动不做横向缩放。默认箔面背景与压力场分别联动 680ms/720ms，翻页轻旋 110ms；连续输入立即打断，不等待动画完成上屏。手动指定的通用特效优先于默认。

Playwright 全量八组通过，新 tests/e2e/acid-production.spec.cjs 覆盖正式编号、配色、等角、联动、打断、退出预设和空候选。实际安装 HTML 已 SHA256 校验并重载，旧版另存安装目录 cand_web.acid-b04-backup-*.html；源码备份 artifacts/acid-replacement-backup-20261016-012507。原生检查见 artifacts/acid-b04-native.txt / acid-b04-resize.txt；实机截图 artifacts/acid-b04-native.png。历史提案及第一版对照继续保留，未改写用户审核状态。

## 预设绑定特效与全量去留审核

用户要求不再自由组合特效。approved-bridge.js 固定使用各预设当前默认（旧预设保留 native 原效），旧模块配置不再覆盖绑定；右键只保留外观选择及配色等已有设置。MMfreeSetup.cpp / tip_settings.cpp 移除三项模块选择的绘制与点击区域。已编译并备份部署 MMfreeSetup.exe、cand_web.html，重载候选宿主，HTML SHA256 03A011C4EDF24F40C339198EE1E595D62C77459242F093E05F5307666E33F39D。未删除任何预设、未改变候选窗视觉。历史四模块提案保持冻结。

审核页 proposals/preset-audit/index.html 排除17号，列出24个原有效果（生成式四种效果仍属一个预设）。支持浅深配色、切换候选、翻页、反馈、逐项审核、本机保存与JSON导出。新增审核回归通过；既有8组回归通过。测试没有写入留用/淘汰决定。此规则取代此前允许手动特效覆盖的状态。

## 全量审核后淘汰预设

真实审核备份 proposals/preset-audit/review-final.json：淘汰16项，留用8项，加酸性切片共9项。正式 bridge 及原生设置菜单仅提供3/7/8/10/13/17/18/19/21，编号保持不变，旧淘汰配置在网页归一到17。不改保留预设视觉。审核页切换冻结 candidate-snapshot.html 以保留原始审核依据；历史实现作为兼容和档案保留，不出现在正式选择入口。

## 酸性切片 S4 迷你

用户明确选择 S4，approved-acid.css 使用审核副本相同真实间距与切口，approved-bridge.js 为17号绑定18px，不改全局字号与其他预设。五候选约416×42 CSS px，与冻结S4副本逐项尺寸一致。4组浏览器测试通过；原生连续5次翻页不缩窄，高度174物理像素（含透明安全区），通过。安装HTML SHA256 B3EF9C185FCFF1A2297F3AC63951AF1417DF7C769B3BB7800E0542C0C3749872，与源码一致；旧HTML保存在安装目录 cand_web.before-s4-*.html，候选宿主已重载。

## 固定配色正式接入

用户网页审核明确保留分形脉冲浅/深，随后直接确认其余5项全部留用。整理记录 proposals/palette-audit/review-confirmed.json 标明证据来源；原始浏览器下载被拒绝，没有绕过、没有代写网页审定。7个正式编号：8赛博终端浅、10分形脉冲浅、11分形脉冲深、17酸性S4浅、18波普深、19合成波深、21电光脉冲深。11号现为独立分形深底，仍映射原10号分形渲染，不恢复经典。其他旧编号回退17。

approved-bridge.js 固定配色并忽略旧theme/dark及模式切换调用；候选右键移除整个配色行，MMfreeSetup.cpp及legacy tip_settings.cpp移除配色按钮绘制和热区。配置theme字段仅兼容保留，不再影响候选UI；特效绑定及酸性S4保持。部署仅HTML和设置程序，未替换TSF DLL或宿主二进制，已重载候选宿主；旧文件备份 before-fixed-palette-*。源码和安装HTML SHA256均为660F0D5BE0EE43E6629B0C34CAB3F5CB8FBF38F34CC5AA064695C3F4AC166F53。浏览器固定配色7套/分形映射/旧模式不覆盖检查通过，原生连续5次翻页通过。历史审核使用冻结副本，不随正式改动而改变。

## 底部遮字与全预设字号修复

根因：TSF仅把caret.bottom传给网页宿主，上翻仍围绕bottom定位，候选框压到输入行。现传caretTop，由candidate-placement.h按整行top/bottom避让；兼容老协议Win32插入符，取不到时保留24 CSS px行高。TextService Win32兜底改为真实矩形。native-placement-regression验证100/125/150/200%计算、实际150%底部visibleBottom1467 <= caretTop1473、旧协议及不抢焦点，全部通过；原生5次翻页尺寸回归通过。未声称所有应用TSF实际键入已验证。

字号：CandidateWindow改为发送实际GetFontH()，SetFontSize/GetFontH及网页支持到36px，酸性不再强制18。设置中心用16–36px菜单替代22/25/29三按钮。7预设×6字号（16/18/22/25/29/36）均实际检查computed font-size与框高；5组相关浏览器回归通过。S4在18px仍与已审独立副本相同，仅允许用户修改字号，不改变紧凑间距、切角、配色或特效。

部署备份C:/Users/24122/AppData/Local/MMfreeIME/position-font-backup-20261016-022327，安装HTML哈希8DDA2C51F0A32F0A74950F21D2B0BDEE1010F799E419A42E55A391DBEA7ED9F8、宿主A93E5E68BFCEDDB3FF5C9AB3952F127BB267A46D19048247FD9AAFB2A87DF96E、TSF DLL862F835A21F7B79A16C7693ADA45AD377FF114B4825F562F9450FDCC411B125C，均与构建相同。仅重启候选宿主，保留设置和词库；旧DLL改名保留且可能仍在既有应用中驻留，用户重开应用后使用新版。

## 右键面板可视化重排

用户明确要求重排面板、清理废弃功能并可视化选预设。独立副本proposals/menu-redesign/candidate-base.html冻结旧生产；menu.css/js和candidate-preview.html供验证。正式approved-menu.css/js接入build-ui.cjs，7张实际预设截图PNG全部base64内联，不发外部请求、不增加运行时iframe。移除bridge中旧控件创建逻辑，面板只含两列实际缩略图/名称/使用中、顶部关闭、底部设置中心与数据目录。不改变候选预设视觉和字号接口。

相关5组浏览器回归通过；随后针对键盘拦截与小工作区补充检查，4组通过。键盘Enter只切预设、不上屏，点击只保存一次，7张图完整加载，小工作区限制列表高度。原生底部避让、旧协议及连续5次翻页回归再次通过；未将这些当成原生右键鼠标测试。已更新安装HTML且重载宿主，哈希219357CA2278F5A7386C10E7296E45079F5775C72050ED3485EBDC6CBEE3E2BF与源码一致，旧HTML备份cand_web.before-visual-menu-*.html。正式浏览器截图artifacts/visual-menu-installed.png。

## Dot Field 正式接入（2026-10-16）
- 用户附件已逐项审定视觉并直接授权正式接入；新增编号25「Dot Field · 立体透镜点阵」，原7套及编号保持。固定深色、动效绑定，字号16–36，候选窗不绘制拼音。
- approved-dot-field.css/js 接入 build-ui.cjs，全内联无外部请求；44px无边框胶囊、指定阴影、8行8.4px点距、0.75px独立微点、25px/s巡航、目标冲量190/上限380及双向阻尼。透镜和滑块共享阻尼后的布局坐标；翻页散焦交错、确认冲击波不延迟上屏。
- 阴影总余量90 CSS px纳入宿主尺寸/内容偏移；宿主WM_SHOWWINDOW通知网页暂停/恢复绘制。选择器缩略图由真实候选窗截图内联。
- TSF配置范围、CandidateWindow范围及原生设置扩展到25。HTML、宿主、设置、TSF DLL已部署且逐文件SHA256一致；备份 C:/Users/24122/AppData/Local/MMfreeIME/ui-backup-20261016-043100。未修改用户当前预设或字号，未关闭用户应用。
- 浏览器8组相关回归通过，加入宿主可见性检查后Dot专项3组通过；原生0–25编号、空候选、无焦点激活复测通过，底部避让/旧协议/4种DPI及连续5次翻页通过。首次原生检查在前台窗口发生变化时出现失败，复测全通过，不能据此声称所有应用实际TSF键盘输入已验证。
- 新编号需已打开程序重载新DLL（用户重开对应程序或注销）。原生立即上屏隐藏窗口，冲击波不阻塞或延迟提交，隐藏后不可继续可见。

## 紧凑基准与显示器适配（2026-10-16）
用户换到1920×1080 / 100%屏幕后认为过大，并明确选定“接近Windows原生的紧凑大小”。实际安装配置原font_size=25，现改18；TSF、设置中心、配置初始化与仓库配置统一18默认。仍允许16–36逐级调节，跨屏不重写用户字号，不按分辨率比例拉伸外观。
宿主现在先根据caret坐标确定目标显示器，再读取目标有效DPI，DOM CSS尺寸仅换算一次物理像素；不再在移动前使用旧HWND屏幕DPI。WebView2固定ZoomFactor=1、RAW_PIXELS bounds、关闭自动DPI检测由宿主管理，避免自动/手动管理竞争。响应WM_DPICHANGED、WM_DISPLAYCHANGE、WM_SETTINGCHANGE，通过消息队列重算且有重入保护。预设CSS及动效未修改。
部署备份：C:/Users/24122/AppData/Local/MMfreeIME/ui-backup-20261016-043709。宿主SHA256 52BA3B4DD30E369FEBA1A48B333E7F1E396FC70A6956F5EC2DD4890D6FE92213，与安装一致。已广播配置重载，用户应用未关闭。
验证：实际宿主相同5词酸性预设，含安全区窗口623×126 -> 526×116物理px；显示设置三种消息尺寸稳定、无焦点激活，底部避让及旧协议、4档DPI定位计算、连续5次翻页通过。全部8预设16–36字体与菜单浏览器回归2组通过；字号测试原先固定等待50ms出现一次渲染时序失败，改为等待实际字号生效后通过。目前机器仅单显示器，未声称已完成多块实体显示器不同DPI间切换验证。Windows物理英寸/面板像素密度与观看距离不能仅凭分辨率精确推断；本次采用Windows逻辑像素与目标屏DPI模型。

## Dot Field 选中保持与透镜方向修复（2026-10-16）
用户报告选择后输入回到其他预设、透镜反向，直接授权纠正。宿主SHOW及启动pendingState现在在调用网页前优先使用实际安装配置中的有效留用style（缺失/无效时不覆盖消息），防止已打开程序中的旧TSF DLL范围不含25或旧状态覆盖网页刚保存的选择。候选数据、页码、索引及其他设置仍来自原数据；在设置中选择其他留用预设仍即时生效。没有要求用户关闭应用来绕过问题。
approved-dot-field.js微点折射符号由减改加，恢复用户附件参考代码的向外透镜折射；没有改巡航方向或滑块跟随。实际截图缩略图重新生成并内联。
验证：浏览器Dot专项4组通过，包含Canvas实际绘制坐标对比参考算法、连续输入、透镜对齐、阻尼与可见性。原生测试在保存style=25时连续10次注入旧style=0/17、不同页码，与相同页码25基准的尺寸及前台焦点比对全部通过。不是所有应用实际TSF输入验证。部署仅HTML和宿主，SHA256与安装一致；备份 C:/Users/24122/AppData/Local/MMfreeIME/dot-fixes-backup-20261016-050622。当前用户配置style=25未改。

## Dot Field 中度透镜审定接入（2026-10-16）
用户消息“已审”；通过可见审核页面读取到“中度 · 明显透镜”已选中及对应状态文字，备注为空。proposals/dot-lens-review/review-confirmed.json记录来源为可见页面确认，不冒充浏览器原始导出，也未改写网页审核存储。
按已审medium接入：影响半径65→90 CSS px，水平折射6→12、垂直3.5→7；其他材质、点径、字号、流速及阻尼不变。独立四版提案保持冻结。正式缩略图已重截并内联。HTML已部署、宿主已重载，备份cand_web.before-medium-lens-20261016-051419.html。生产/安装SHA256均413EA9B5C40768A458FC8BF9BC52C82FF98F9C4745AB38CB8B5AB3530209C9F5。
浏览器5组通过（含实际Canvas参考坐标、跟随/阻尼/连续更新/可见性/菜单），原生10次旧TSF编号覆盖防护回归通过。未更新DLL、未关闭用户输入应用。

## Micro Slats 26号正式接入（2026-10-16）
用户提供已审定规格，明确授权正式接入26号「Micro Slats · 信号微板光栅」。固定深色、look=micro-slats、绑定smooth/micro-slats/fade，现共9套留用。approved-micro-slats.css严格使用无描边14px深色磨砂外框、纯透明发光边框滑块，无内部亚克力/模糊蒙层。按用户给定10行/6.5宽/1.8间隔/.85尺度/1.2速度/180方向等参数实现原生WebGL；用户正文未提供现成GLSL，因此不声称复用审核原站shader。所有源码与资源内联，无框架/外部请求。
IMEMicroSlats提供sync/impulse/commit，响应输入、选词、窗口/文档可见性及pagehide/pageshow，失去上下文暂停并恢复资源；无WebGL时静态光栅回退保持候选可读。行距严格(height+gap)/10、板高max(1,pitch-gap)。隐藏时取消RAF并停止持续draw，不将此等同于驱动/进程GPU总使用率绝对为零。提交仍立即上屏，原生窗口隐藏后不延迟显示光波。
网页桥、真实PNG缩略图、构建、TSF编号范围、原生设置和保存预设优先链路全部支持26。旧预设/Dot中度及用户当前选择、字号保持。
浏览器13组通过：实际readPixels确认10行、线框透明性、脉冲、单次上屏、隐藏帧计数不再增长、上下文丢失恢复、无WebGL回退、9预设字体与菜单/固定配色回归。原生临时保存26，10次旧TSF编号/翻页注入、焦点与尺寸检查全通过，验证后恢复原配置字节（25号选择）。不是所有应用真实TSF键盘输入均验证。
已部署HTML/宿主/设置/TSF DLL，备份 C:/Users/24122/AppData/Local/MMfreeIME/ui-backup-20261016-064908。HTML SHA256 44477A1F98C2AF6DFB71D79F96D56E361EF79EEAC371E5918A245DC227E8C3E0，宿主3269B7DCA6A39D8DA4A67A2BC78BD1CD69E9965D3B255F0395C9D8FBEFD76945，与安装一致。已有应用可能仍持旧DLL，宿主保存预设优先防回退；未关闭用户应用。

## Micro Slats 最终亮度与左右翻页接入（2026-10-16）
- 授权：用户“已审，做成预设”，可见确认值为最高100%、常驻100%、最低50%、按压反馈最高70%；后续明确要求页码改为左右按钮。记录见 proposals/micro-slats-reference/brightness/review-confirmed.json。
- 26号使用所供展示页的WebGL2流体/压力求解/10行光栅管线，OGL本地内联；固定不透明底板、透明线框滑块与审定文字保护。其他预设不变，字号设置不变。
- 原页码位置仅26号替换为上一页/下一页按钮，首页/末页禁用；pointerdown响应、click去重。新增pageRequested→宿主注册消息→CandidateWindow.onPage→TSF _FlipPage链路，不抢焦点、不模拟键盘。
- WebGL隐藏暂停、减少动态静帧、上下文恢复、无WebGL静态回退；尺寸改变释放旧流体RenderTarget。审核滑杆不进入正式候选窗，参数固定为已确认值。
- 11组Playwright通过（Micro3、菜单1、字号1、既有正式2、Dot4）；原生连续10次旧编号注入最终630×210且焦点保持通过。初次并行运行出现尺寸/焦点不稳定，独立串行复测10/10通过；未宣称所有应用真实TSF按钮输入均覆盖。
- 已构建并部署HTML、WebView2宿主、设置、TSF DLL；备份 AppData/Local/MMfreeIME/ui-backup-20261016-195222。安装配置原本style26、font_size18，保留。已打开的应用若持有旧DLL需用户自行重开。

## 输入崩溃与快捷键修复（2026-10-16）
- 根因已复现：tip_crash.log最近一次访问异常发生于CollectCandidatesEx输入ra。AddressSanitizer独立测试首次ra即报heap-buffer-overflow；符号解析定位Lexicon.cpp英文候选插入all.begin()+1。有效拼音解析不保证中文候选非空，空vector的begin()+1违反迭代器约束。改为空时从begin插入，非空仍保留首个中文候选。
- 修复前证据 artifacts/engine-crash-before.txt；修复后build-crash-test.cmd覆盖日志相关输入共90次，ASan通过。未通过异常吞噬冒充修复。
- 附加卸载修复：DLL不再替换宿主SetUnhandledExceptionFilter；保存并在DLL_PROCESS_DETACH注销VectoredExceptionHandler。候选类使用自身模块注册，最后实例注销，析构清理定时器、GWLP_USERDATA和HWND，避免残留回调指向已卸载模块。
- shortcut-keys.h跟踪TSF显式Ctrl/Alt/Win事件，配合线程GetKeyState与Alt上下文位；OnTestKeyDown/OnKeyDown均提前放行，OnTestKeyUp/OnKeyUp释放、失焦/停用清空。不使用全局GetAsyncKeyState。网页候选层Ctrl/Alt/Meta也不处理选词/翻页快捷键。
- native-shortcuts策略检查通过；native-dll-safety调用实际发布DLL两套TSF按键入口，30次加载卸载及卸载后受控异常、宿主异常filter保留检查通过。6组Playwright（包括12种修饰键组合放行）通过。未宣称全部网站无修饰单键快捷键均可自动区分中文输入。
- 已部署安装HTML与TSF DLL等文件，SHA校验通过。备份ui-backup-20261016-211357。已运行软件仍可能持有旧DLL；需用户重开相关软件，必要时注销登录；未关闭用户程序。未更改预设造型或字号。

## 网页无修饰单键快捷键修复（2026-10-16）
- 新增 editable-context.h，TSF两套keydown入口在解析字母前检查空上下文、禁用输入compartment与只读状态；非编辑状态直接放行所有键，不使用A/D黑名单，可编辑区域保留中文输入。
- tests/native-editable-context.cpp通过真实TSF文档/上下文及实际发布DLL验证：空上下文和禁用输入时A/D/空格在OnTestKeyDown与OnKeyDown均不吞键，恢复可编辑状态后A正常捕获。未宣称所有网站真实焦点场景均完成实测。
- 发布构建成功；native-dll-safety再次通过30轮DLL加载卸载和修饰快捷键回归。已部署并逐文件SHA校验，备份ui-backup-20261016-214137；未关闭用户软件，已运行软件仍须自行重开以加载新DLL。

## Dot Field 外侧阴影移除
用户明确同意更新正式预设。25号仅将外侧box-shadow与filter设为none，保留原版圆形透镜、内部点阵/滑块及布局，未接入被否定的自适应透镜。5组Playwright通过；去掉阴影后自动安全余量从90变为28px，仍满足24px基础安全区，旧断言相应更新。已备份安装HTML、同步并校验SHA、重载候选宿主；未更新DLL或关闭用户软件。备份cand_web.before-dot-no-shadow-20261016-224338.html。

## Dot Field 取消翻页文字动画
用户明确要求去掉翻页文字动画。25号绑定改为dot-lens/dot-field/none，保留滑块跟随与背景点阵/透镜。五套独立翻页提案不接入。5组Playwright通过，含翻页后pageFx=none、无文字动画、透镜算法及生命周期回归。已备份部署HTML并校验哈希、重载候选宿主。备份：C:\Users\24122\AppData\Local\MMfreeIME\cand_web.before-dot-no-pagefx-20261016-230247.html。

## 目标屏工作区与DPI适配补全
保留默认18px和用户字号，不按屏幕像素数粗暴放大字体。现有目标屏DPI→RAW_PIXELS单次换算继续使用；新增宿主将目标屏工作区转换为CSS逻辑宽高并传setIMEWorkArea，候选卡片宽度不再受自身旧HWND viewport的100vw上限限制。小工作区自动换行，回大屏重新展开。保留预设造型与绑定特效。
6组浏览器检查通过，包含9预设、1920/100%、2560/150%、3840/200%、1280/150%工作区换算、420px旧窗口、大→小→大恢复和Dot回归。缩放组合为自动化换算场景，非实体多屏实测。实际安装宿主紧凑字号、三种显示变化消息、四档DPI定位、底部避让与连续5次翻页均通过。HTML/宿主已备份部署并校验哈希；备份display-adaptation-backup-20261016-230522。未更换DLL、未修改用户字号与预设配置。

## 全部九套原生紧凑尺寸正式接入
用户明确同意全部并授权更新。approved-compact.css在构建末尾统一已审间距，默认14px，七单字候选卡片高度34–36CSS px，宽度依次437/384/384/398/418/414/412/398/415。保留各预设材质、配色及绑定特效、Dot无阴影与无翻页文字动画；较大字号的line-height随字号增长避免裁字。TSF/候选/设置默认14，设置选择范围14–36。当前安装配置font_size=14，原style=25保留。宿主SHOW与pending均优先保存字号，兼容旧DLL上报18。
浏览器8组通过，随后补入14档字号后专项再通过；原生4档DPI定位、底部避让、旧协议及连续5次翻页通过。首次部署紧接启动的原生测试未找到就绪宿主，等待2秒后复测通过。构建部署HTML/宿主/设置/DLL并校验SHA，备份ui-backup-20261016-231538。未关闭用户应用，既有应用需自行重开以加载新DLL，但候选宿主使用保存字号防旧状态覆盖。

## 合成波19号最终审定接入（2026-10-17）
用户明确授权更新并确认B太阳条纹向下。approved-synthwave.css/js使用最后一轮参考原色渐变：底部橙黄/橙红/深粉/蓝紫/顶部透明，完整梯度映射紧凑可见36px区域；条纹3.6s向下、日冕4.8s呼吸、地面网格向远处地平线滚动。移除外框描边并补偿留白，保留14px紧凑大小、原有滑块与文字效果。动态仅19号可见，窗口隐藏/减少动态/切换预设暂停，避免污染其他预设。
生产专项、全部9套紧凑尺寸和14–36px字号回归通过；真实缩略图更新内联。HTML已备份同步校验SHA并重载宿主；备份cand_web.before-synthwave-final-20261017-005349.html。未更新DLL或用户配置。

## 2026-10-18 分形贴边提案与输入引擎修复
- 独立审核 proposals/fractal-edge-review/index.html：10/11 浅深对照，移除描边/阴影/外框动态/滑块动画，填充从左边界至选中词原右边界，上下贴边。正式 UI 未修改。已覆盖区域文字使用选中前景色确保深底可读。浏览器边界、切词、长词及字号检查通过。
- PinyinEngine::Correct 显式分隔符路径从每段仅保留 r[0] 改为最多 32 状态的有界组合，恢复 nihao'xian 的 ni hao xi an 等有效切分，严格保留分隔边界。
- TextService 日志长度使用 size_t，消除 x64 将 8 字节长度写入 4 字节 int 的越界风险。
- 160 解析检查、90 候选 ASan 检查、30 实际 DLL 加载/卸载与修饰键回调通过。重新编译并仅备份部署 DLL，未部署提案 HTML，未改用户配置。已打开应用仍需重新启动以加载新 DLL。
- 这些结果不代表微软输入法水平已达到；首选准确率、整句语料和真实应用兼容性尚需系统对比。

## 2026-10-18 分形第二轮与 Glass Surface 独立预览
- proposals/fractal-edge-review/round-2/index.html 独立展示浅/深分形及新玻璃，无正式编号注册、构建列表修改或部署。
- 分形首项贴左、末项贴右、中项自身宽度，单项铺满；上下贯穿，去页码。150ms滑块FLIP仅transform、140ms左右分页定向，更新中断。
- StyleKit官方噪声渐变GLSL原生移植，opaque WebGL、30fps、DPR<=2、离屏/隐藏/减少动态暂停；玻璃使用React Bits WebGL2 RGB折射管线与本地内部不透明纹理。
- Playwright fractal-glass-r2.spec.cjs 通过，覆盖边缘几何、双向动画、编译、高频取消、空/单候选、36px窄屏、隐藏暂停、减少动态及审核空白。源码/安装正式HTML哈希相等且未变。独立截图视觉复核无待修项，结论仅适用于提交用户审核。

## 2026-10-18 分形与玻璃第三轮独立修订
- 用户纠正第二轮方向：恢复原版分形背景，增加内部动态，滑块两端对称圆弧；玻璃严格按参考重做。详见proposals/fractal-edge-review/round-3/README.md。
- 浏览器fractal-glass-r3.spec.cjs通过；默认14和36px窄屏截图已检查。换行时滑块仅包当前行，单行仍上下贴边，两端对称圆弧。正式HTML/安装均未改，仍待用户审核。

## 2026-10-18 第四轮透明玻璃与贴边漏色修订
独立 proposals/fractal-edge-review/round-4/ 待审。用户要求玻璃透桌面，取消内部天空底板与不透明画布，SVG backdrop采样浏览器模拟背景；原生桌面采样未验证，不宣称已部署。分形共享外框裁切消除首末端双重圆角漏色，保留原背景/动态与换行范围。fractal-glass-r4.spec.cjs通过，正式文件哈希不变。

## 2026-10-18 第五轮修复用户截图暴露的问题
第四轮非最终成品。第五轮独立预览修正蓝色矩阵21项错误、还原原站未缩比参数并直接挂载玻璃滤镜，提供320×76对照；分形统一裁切并扣除贴边遮挡底色，消除暗杂边。fractal-glass-r5.spec.cjs通过，含矩阵/参数、尺寸、放大与窄屏截图，正式哈希不变。尚待用户审定，不部署，不宣称原生桌面折射已实现。

## 2026-10-18 第五轮分形正式替换与玻璃第六轮待审

用户明确批准第五轮分形10/11替换，授权原文保存在proposals/fractal-edge-review/round-5/approved-fractal.json。approved-fractal.css/js仅接管这两个编号，正式构建与真实菜单缩略图已更新；保留原配色和内部柔光，150ms滑动、140ms定向翻页、去页码，14px七候选344×34。其他七套不改。玻璃第六轮不在正式构建中。

Playwright fractal-production.spec.cjs、glass-lens-r6.spec.cjs、compact-production.spec.cjs三组通过，覆盖首中末与单项、双向翻页、字号/窄屏/空候选、其他预设隔离、21次玻璃悬停及独立透镜；玻璃后续说明文字调整后复跑后两组通过。独立截图复核结论：分形可发布，玻璃可交用户审核；未见用户原图横向断层。截图位于artifacts/fractal-production-10.png、fractal-production-11.png及glass-lens-r6-*.png。

仅部署cand_web.html，安装与源码SHA256均E1A20E042244F8D03008E5003CDE6E89964B5A54907F8A39CB99B76885B064BE。旧文件备份为AppData/Local/MMfreeIME/cand_web.before-fractal-r5-20261018-195951.html。仅重载已安装候选宿主，未关闭用户应用、未改DLL；tip_config.ini前后哈希不变。native-resize-regression.exe连续五次翻页尺寸/焦点通过；因宿主优先读取保存配置，该回归不作为原生10/11实际打字或玻璃桌面采样的验证。

玻璃待审入口proposals/fractal-edge-review/round-6/index.html：悬停统一走updateState，整板和选中透镜使用同级独立RGB backdrop层，选中透镜仅平移避免缩放文字。网页夜空仅模拟桌面，真实WebView2跨窗口桌面折射尚未验证，未经用户确认不正式接入。

## 2026-10-19 液态光学接入与EXE安装包

用户明确“现在全部审核通过，打包输入法成exe安装包”，授权记录在proposals/fractal-edge-review/round-6/approved-glass.json。27号Glass Surface · 液态光学已加入正式预设名单、暗色绑定、菜单真实缩略图与原生设置/TSF编号。approved-glass.css/js提供透明候选面板、同级独立的主体及选中透镜backdrop层、RGB位移滤镜和150ms滑动；悬停事件仅作用于27号，避免覆盖其他预设。未改现有编号。

package-installer.ps1经build-ui.cjs和build_ui_release.bat重新编译，使用本地installer-stub.cpp封装八个必要文件为artifacts/release/MMfreeIME-Setup.exe。安装器带requireAdministrator清单，运行时解包到临时目录、调用setup.ps1 -Install，并根据脚本退出码显示结果。setup.ps1现在对必要文件复制失败或TSF注册失败返回非零。构建成功，封包八个文件与release原件逐项SHA256一致，内嵌管理员权限清单可读取。最终SHA256记录在artifacts/release/MMfreeIME-Setup.json。没有执行安装器或修改现有安装目录；因此原生WebView2跨窗口桌面折射与真实安装流程尚未实测，不能宣称和网页模拟完全一致。

- 2026-10-19：用户反馈安装版缺少液态光学。确认此前只生成安装包，实际安装仍旧；现已同步 release 的 HTML、MMfreeWebUI.exe、MMfreeSetup.exe、tip_x64.dll 至 C:\Users\24122\AppData\Local\MMfreeIME，四文件 SHA256 校验通过，配置哈希不变，安装 HTML 含 IMEGlassSurface。旧文件备份 ui-backup-20261019-005327；只重载候选辅助程序，未关闭用户应用。已打开应用可能仍持旧 DLL。


## 2026-10-19 液态光学 r3 正式接入
- 用户直接确认“审核完成加入预设”，授权记录 proposals/glass-desktop-refraction/round-3/approved-selection.json。替换27号，不新增编号。保留参考材质、保速改向弹簧、轻磁吸、按压与120ms翻页；整体上下浮动取消。
- 新增 approved-glass-material/spring/live.js 内联构建；原生 glass-desktop-capture.h 在活动可见时局部桌面内存取样、排除自身、等待解码确认；隐藏停止，不写截图或联网。WebGL2逐帧按当前位置采样；输出模糊为9点近似，不宣称参考逐像素相同。
- 语法检查、spring验证与正式渲染器stub-GPU调度/纹理复用/隐藏停止检查通过。后者不是实际GPU性能测量。正式宿主与安装包编译通过，8个封包文件逐项一致。
- 已部署4个发布文件，SHA256逐项匹配，配置哈希不变（style25、font14）；备份 C:/Users/24122/AppData/Local/MMfreeIME/ui-backup-20261019-045831。首次尺寸回归在启动尚未完成时取到180x84临时尺寸而失败；加载后重跑连续5页尺寸/焦点通过。该检查沿用当前25号，不冒充27号完整原生视觉/性能验收。
- 安装包 artifacts/release/MMfreeIME-Setup.exe，SHA256 d2749f921910981f98936e40bce5d0e3b1035ec472cde9c99b63b945c2cc3f78；未运行安装器。实际桌面动态折射的流畅度仍需用户环境验收。

## 2026-10-19 Mnemosyne 独立产品审核（尚未接入）

用户要求先审具体方案与Logo。入口proposals/mnemosyne-review/index.html，完整范围和运行方式见同目录README.md。界面继承approved-menu.css的浅色固定底板和真实缩略图；未修改正式设置或预设。15项包含设置/品牌/工程总意见、3个Logo与9个逐项工程范围；未代填，导出靠用户操作。

正式源的鼠标接收窗口缺失已有同源原生A/B复现；同步提交不检查成功、先学习再写入、先隐藏及联想鼠标路径缺失也有代码证据。隔离补丁可编译但不能单独上线。标点检查区分旧逻辑复现与候选规划，不冒充实际TSF已验证。引擎50条定向例及持久化合成复现、实际词库规模、来源缺口详见engineering/learning/audit.md。当前可见“蒸馏”是本地统计记忆；未核查不存在的外部模型，更未读取私人学习数据。

审核页Edge检查通过（1440/900/390宽度、10套预设、字号、导航、标点默认、Logo单选刷新撤回、无脚本错误）；截图在screenshots。测试使用一次性浏览器配置；审定数据不进入用户浏览器。词库/输入的真实市场对比、完整TSF事务、图标注册和品牌迁移均属于待批实施，不宣称已完成。

### 用户实际导出结论与后续模型研究

已读取并原样备份用户2026-10-19导出，见proposals/mnemosyne-review/REVIEW-DECISIONS.md。工程九项全部同意分批实施，设置和品牌要求修改，无选定Logo；上一段“待批”仅工程部分现已获批，实施尚未完成。设置需补自动更新及未来用户仓库，Logo需依据神话再提案。

本轮补充个人习惯提炼、后台模型结构化建议与公共热词更新的分层方案；核对了豆包网页协议、官方API免费额度与结构化输出文档。研究文档AI-LEARNING-AND-HOTWORDS.md不代表功能接入；未读取实际学习数据、发送模型请求、修改正式产品源码或部署安装目录。

## 2026-10-19 本地记忆第一阶段（已打包，未部署）

按用户“先把本地记忆做好”的指示及逐项 keep 实施，范围与限制见 LOCAL-MEMORY-IMPLEMENTATION.md。成功 SetText 后学习，强/弱证据与最近主动改选、分段词记忆、跨进程增量事务、generation 清空、旧格式恢复和原文日志保护已接入源码。鼠标候选采用定向接收窗口/session/hostRoute，异步写入核对上下文/原选区；旧 resize 不能隐藏新候选。设置只删除已要求移除的旧输入习惯/模糊音控件并修正清空/导入，保留原样式和成对标点；整体设置/品牌修订未视为获批。

8进程40,000事件、31项提交事务ASan、568项隐私、36项原生路由、5组Playwright协议、基础15例首选及90次ASan候选、原生设置100/150%渲染与紧凑/字号回归通过。发布DLL另通过30次加载/卸载及组合键回调。不是所有应用实际TSF输入或市场准确率验证。

dist/MMfreeIME-Setup.exe 已重新生成，SHA256 7a510db5c765717284831586766449a2066aeed0ceafe70a9130d0603f13870e；8个封包文件逐字节一致。本轮未运行安装器或更改安装目录、用户配置、实际学习数据/旧日志。旧DLL进程需用户正常重开或注销；尚未落盘事件可能因崩溃丢失，持续磁盘故障与确认元数据增长仍有边界。UndoLearn与receipt仅底层基础，未提供完整用户撤销入口，模型和公共热词未接入。


## 2026-10-20 本地记忆第二阶段（已打包，未部署）

按已批准的 R02/R03、L01/L02 等工程范围接入精确撤销用户入口、个人词条搜索/分页/按读音忘记、清空前三表备份和成对标点事务。候选预设外观未重做；右键沿用原有浅色面板，设置只增加管理入口与备份提示，不将整体设置/品牌修订视为通过。详细语义与限制见 LOCAL-MEMORY-MANAGEMENT.md、SMART-PUNCTUATION.md。

正式产物 dist/MMfreeIME-Setup.exe，14,534,674 bytes，SHA256 b7b08daa7684662087d4bf07e659d0db3c9bae4719791f8372fe3df9e9aa4cb2。八个内嵌文件与 release 原件逐字节一致，正式 HTML 与构建输出一致，验证记录 artifacts/local-memory-phase2-package-verification.json。完整正式编译通过，仍有既有 _wfopen 弃用与 UNICODE 重定义警告；未将警告说成编译错误或零警告。

50 项生产提交事务与26项标点事务 ASan、14组记忆管理ASan、8进程40k事件、568项隐私、41项隔离原生路由、Playwright 7项协议/紧凑+1项低工作区菜单检查通过；原生个人词条窗口覆盖搜索、分页、忘记/取消/过时确认、100%/150%布局、末页删除、备份失败不清空；基础15首选/针对性排序、旧学习smoke及发布DLL30次加载回归通过。截图 artifacts/learning-undo-menu.png，原生合成词条截图 artifacts/memory-manager-tests/38056-134369552113285713-1/manager-100.png 和 manager-150.png；这些不是用户实际词条。

没有运行安装器、替换安装目录、重载用户候选进程、关闭应用或读取真实学习数据。实际安装仍旧，升级后需正常重开输入程序或注销登录。v3协议有意拒绝旧v2进程写入，保留旧文件读取兼容；更早不遵守版本头的外部写入器不受保护。三表操作非原子、未flush事件易失、持续磁盘故障和确认元数据增长仍有边界，不宣称微软整体水平或全应用实测。词库扩容/真实对标、设置更新功能、Logo与模型后续继续。


## 2026-10-20：Mnemosyne工程与已审设置交付

第二轮设置/记忆/更新/名称四项已批准，正式四分类原生设置与10套真实预设缩略图、14–36字号、成对标点和个人记忆入口已接入；32张100/150%与窄窗绘制样本和实际适配器合成动作/配置检查通过。名称迁移保持原GUID和数据路径，候选皮肤未重做。更新默认关闭、无仓库暂停，后台只检查并打开校验发布页，不下载执行。

本地记忆新增跨渠道忘记、v4字段族规则、后台持久化、严格观察实际原生撤销后的receipt抵销；富文本标点两端插入、限时诊断，验证和边界见MNEMOSYNE-RELEASE-20261020.md。更大可复现词库未通过质量门禁，正式仍原568,707词；500例合成诊断有改进但不是市场准确率/端到端或全应用验收。

最终dist/MMfreeIME-Setup.exe为15,431,773字节，SHA256 60eb183dfba7f0d3a8120464ff6c0302ff5c6ce19671a7873a3a952875728b9c，8个内嵌文件逐字节相同、原词库和10k回查记录不变、管理员manifest与30次发布DLL检查通过。本轮未运行安装器/部署，未关闭用户软件或读取真实学习数据，所以当前已安装版本不会自动生效。

第三轮Logo九音需修改配色，另两套淘汰，未选定Logo；第四轮仅独立待审，不替换正式图标。原始审定备份在proposals/mnemosyne-review/round-3/review-export-20261020.json。


## 2026-10-21：获批九音·泉影正式接入

第四轮JSON明确选定chorus-violet，另两套淘汰。保持已审九path与配色，生成16–256px九档ICO，接入设置标题/任务栏/记忆窗口、应用文件/安装包和TSF配置图标路径（DLL首组零基索引0）；不改变候选皮肤/输入逻辑或原注册身份。

新dist/MMfreeIME-Setup.exe版本2026.10.21，15,762,525字节，SHA256 3d83ee408d6bcf33591029c00b9b9b05fe0afdd9e6554642ad334339f3cd6344；8文件/原词库/管理员manifest与30次DLL回归通过。135源图像、1,535原生尺寸Alpha、700DPI替换无对象增长和32设置fixture通过；详见MNEMOSYNE-BRAND-20261021.md。未运行安装器、真实注册/部署、操作用户应用或学习数据；安装后才能在当前系统生效，真实任务栏/语言列表Shell缓存未作端到端验证。
# 2026-10-21 本轮打字体验修复（未部署）

最新总记录为 `TYPING-EXPERIENCE-20261021.md`。正式候选HTML仅增加resize的主体/菜单联合可见四边；10套预设材质、尺寸、动画和已审设置/Logo不变。宿主用窗口目标DPI探针缓存、按可见区域避让，兼容旧尺寸协议和含竖线候选JSON。33,900定位矩阵旧失败1020→0、270菜单区域、13隔离宿主和11浏览器检查通过；这不是实体多屏或真实TSF应用验收。

新包为2026.10.21.1 / typing-experience-1，已输出dist并校验8文件；本轮没有安装、重载安装宿主、注册或结束用户应用。只读核对确认安装5文件与配置值不变。本文件其他历史“已部署”只指相应旧轮次，不能用于推断本轮新代码已生效。



## 2026-10-21 REA研究后的打字与记忆修复（未部署）

最新包 `dist/MMfreeIME-Setup.exe` 为2026.10.21.2 / `rea-alignment-1`，15,796,872字节，SHA256 `333fb6eb491a5bbaf6a9093aac51c46e4bedf806665c2389dc51a4f573ace95a`。新TextService支持拼音中间位置和插删、左右移动、上下选词，非首选空格确认算主动选择；LocalMemoryStore容量保留改与主动证据一致。45编辑/15焦点/50提交/32标点ASan和50组记忆ASan、70k实际子进程事件通过；DLL30次加载/卸载、8文件包内一致性通过。

本轮未修改候选UI或设置/品牌，28份保留文件SHA256一致，仍568,707原词库。冻结500+160条首选/目标排名逐条不变，不称新增准确率提升。未执行安装器、注册、部署或重载候选宿主，未关闭用户软件；安装5文件与style/font_size/smart_punct三个白名单值前后不变，不读取真实学习表。`artifacts/rea-20261021/runtime-before.json` / `runtime-after.json`、`release-final-checks.json`为证据。

REA6.7已接入Codex并实际连接207工具，微软CHS/SHARED组件身份、签名和PE资源Evidence已取得。但Ghidra完整包多源下载中断，实际REA打开组件返回provider_unavailable，Java21可用，函数级分析尚未完成。按键改动依据微软公开说明；本地记忆参考Rime固定提交公开源码，不声称已还原微软私有算法。总报告 `REA-IME-ANALYSIS-20261021.md`，两个专项为 `REA-TYPING-KEYS-20261021.md`、`REA-MEMORY-20261021.md`。

## 2026-10-21 REA函数证据与正文拼音光标同步（未部署）

最新dist为2026.10.21.3 / rea-caret-sync-1，15,798,408字节，SHA256 `3a0bf6abe648b7a872e89076b2d51371a9bc6ef93565622572e563748b8715ab`。Ghidra/JDK完整官方摘要通过，三组件26函数和40条Evidence已导入校验。新增只读TSF几何同步，使鼠标改变正文拼音位置后下一键在相应raw位置插删；自动与显式隔音符分别映射，普通末尾输入不逐字符遍历。

冻结旧同52项45过7败，最终63编辑/15焦点/50提交/32标点/16观察撤销ASan通过；发布DLL30轮、8内含文件、管理员manifest通过。28份已审UI/设置/品牌/词库文件及安装5文件/3配置值不变。未运行安装器、部署、注册、重载实际宿主或关闭用户软件；合成文档不代表真实抖音/Word/实体多屏验证。此前“.2缺Ghidra”仅为历史阶段。细节和原始证据见REA-NATIVE-FINDINGS-20261021.md与caret-sync/results.json。


<!-- CANDIDATE-ACCURACY-20261023 -->

## 2026-10-23 候选引擎发布与实际安装更新

当前包与安装组件为2026.10.23.1 / windows-desktop-conversion-1，15,252,616字节，SHA256 `31d826faa1f775cac7804d54665bf6be8c4c9080eac05685b801262a90735629`。本轮未改候选外观：28份已审源、10套预设、设置中心、九音·泉影及完整配置保持，仍25号/14px/成对标点开启。安装8文件与包一致，实际更新DLL、设置EXE及宿主EXE三个二进制，HTML/原词库等不变。备份 `artifacts/candidate-accuracy-20261022/installed-backup-20261023-030003/`；只重启候选辅助程序，未运行安装器、修改注册或关闭用户软件。旧DLL应用需正常重开，不能声称所有前台软件已经生效。

本轮为当前系统版本接入桌面PinyinDS+AdvancedDS并解析真实候选数据，系统DLL磁盘hash变化即回退公有入口。冻结首选441→443/500、V2有效134/148不变；零知识证明仅恢复第二候选，整体整句/简拼和真实全应用输入未全面解决。280项TSF ASan、26 payload+20k变异、175后端、242生命周期、发布DLL30轮通过，不代表本轮重新做过浏览器视觉回归或实体多屏。证据 `CANDIDATE-ACCURACY-20261023.md` 和 `artifacts/candidate-accuracy-20261022/results.json`。下方保留原Windows公有底座阶段历史，其“未部署/实际.3”不再是当前状态。

<!-- WINDOWS-TYPING-FOUNDATION-20261021 -->
2026-10-21：用户要求放弃旧打字基础，正式构建已转 Windows 公有 `TextConversionGenerator(zh-Hans)` + 本机 `MsSpell` 英文识别。`PinyinEngine.cpp/Lexicon.cpp` 和项目基础词库退出正式候选路径；旧源码/原词库/包保留归档，新扩容库未启用。单字读音表仅做消费边界验证，完整覆盖优先，同组保留系统顺序；个人强偏好独立。新三表 `tip_windows_readings.tsv / tip_windows_words.tsv / tip_windows_context.tsv`，旧三表未读改或自动迁移。V1 首选294→441/500（整句55→134/150、简拼46→59/75、混拼31→59/75），V2有效不重合100→134/148，均已见合成回归；15条首选退步保留。查询p95变慢，不声称端到端或完整微软拼音等效。159后端、17接入、50提交、63编辑、15焦点、32标点、16撤销观察、6后台ASan及发布DLL30轮通过。新包 `2026.10.21.4 / windows-conversion-preview-1`，15234184字节，SHA256 `37d62826adfbb2c0d8b0bb4a347a0ea669b098d427019d341c900d5ddece0e06`；8文件/manifest/许可资源通过。28视觉源不变，保留预设、设置布局、九音·泉影。**未安装/部署新包；安装目录当前为.3 / rea-caret-sync-1，5文件前后不变**；真实第三方应用、实体多屏、长期自然学习与完整Windows状态承接继续待验。详见 `WINDOWS-TYPING-FOUNDATION-20261021.md` 与 `artifacts/windows-engine-20261021/results.json`。

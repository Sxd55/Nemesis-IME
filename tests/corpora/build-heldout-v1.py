"""Original synthetic diagnostic corpus authored without consulting engine/training data.
Freeze output before running any candidate evaluation. Never tune labels to results.
"""
from pathlib import Path
import collections, hashlib, json, re

ROOT = Path(__file__).resolve().parent
GROUPS = {}

def group(category, block, mode="full"):
    rows = []
    for line in block.strip().splitlines():
        spelling, text = line.strip().split("|")
        syllables = spelling.split()
        assert len(syllables) == len(text), (category, spelling, text)
        assert all(re.fullmatch(r"[a-zv]+", s) for s in syllables)
        raw = "".join(syllables)
        if mode == "initials": raw = "".join(s[0] for s in syllables)
        if mode == "mixed": raw = "".join(s if i % 2 == 0 else s[0] for i,s in enumerate(syllables))
        rows.append(dict(category=category, input=raw, expected=text))
    GROUPS[category] = rows

group("daily_sentence", """
zao shang ji de dai san|早上记得带伞
wo ba yao shi fang zhuo shang le|我把钥匙放桌上了
jin wan zao dian xiu xi ba|今晚早点休息吧
ni dao jia le gao su wo|你到家了告诉我
qing ba chuang hu guan yi xia|请把窗户关一下
deng yu ting le zai chu men|等雨停了再出门
wo zai men kou deng ni|我在门口等你
bie wang le gei hua jiao shui|别忘了给花浇水
zhe jian yi fu you dian da|这件衣服有点大
ming zao wo lai zuo zao fan|明早我来做早饭
bing xiang li hai you niu nai|冰箱里还有牛奶
ba dian shi sheng yin tiao xiao|把电视声音调小
jin tian xia ban hui lai zao|今天下班回来早
ni xiang chi mian hai shi fan|你想吃面还是饭
wo qu lou xia mai dian cai|我去楼下买点菜
zhe ge ping guo ting tian de|这个苹果挺甜的
cha kuai liang le gan jin he|茶快凉了赶紧喝
shao fang yi dian yan jiu hao|少放一点盐就好
wo lai xi wan ni xie hui|我来洗碗你歇会
you ji de dong xi dao le|邮寄的东西到了
qing bang wo shou yi xia kuai di|请帮我收一下快递
dian hua mei dian zi dong guan le|电话没电自动关了
wo gang cai mei ting qing chu|我刚才没听清楚
ni fang bian jie dian hua ma|你方便接电话吗
wo wan dian zai lian xi ni|我晚点再联系你
zhe tiao lu bi jiao hao zou|这条路比较好走
guo le lu kou jiu dao le|过了路口就到了
ni ke yi zai zhe li xia che|你可以在这里下车
di tie zhan zai gong yuan pang|地铁站在公园旁
wo hai cha liang zhan jiu dao|我还差两站就到
lu shang du che yao wan yi hui|路上堵车要晚一会
jin tian kai che zhu yi an quan|今天开车注意安全
dao lu you dian hua man yi dian|道路有点滑慢一点
zhe bian bu neng ting che|这边不能停车
wo ding de piao shi ming zao de|我订的票是明早的
qing ti qian ban xiao shi chu fa|请提前半小时出发
xing li bu duo bu yong tuo yun|行李不多不用托运
jiu dian fang jian ke yi tui ma|酒店房间可以退吗
shen fen zheng yao sui shen dai|身份证要随身带
zhe ci lv xing hen you yi si|这次旅行很有意思
wo xiang qu hai bian zou zou|我想去海边走走
shan shang feng da duo chuan dian|山上风大多穿点
zhao pian yi jing fa gei ni le|照片已经发给你了
zhe zhang pai de te bie hao kan|这张拍得特别好看
xia ci you kong yi qi qu|下次有空一起去
zhou mo wo xiang zai jia kan shu|周末我想在家看书
zhe ben xiao shuo wo kan wan le|这本小说我看完了
ni you mei you tui jian de dian ying|你有没有推荐的电影
zhe shou ge ting le hen duo bian|这首歌听了很多遍
yin le fang qing yi dian ba|音乐放轻一点吧
wan shang qu pao bu zen me yang|晚上去跑步怎么样
wo zui jin zai lian you yong|我最近在练游泳
yun dong wan ji de he shui|运动完记得喝水
zuo jiu le qi lai huo dong xia|坐久了起来活动下
wo de jian bang you dian suan|我的肩膀有点酸
jin tian zao dian shui jiao|今天早点睡觉
bie yi zhi ding zhe ping mu kan|别一直盯着屏幕看
yu yue de shi jian gai le ma|预约的时间改了吗
wo xia wu qu yi yuan fu cha|我下午去医院复查
yao yao an shi chi bu yao wang|药要按时吃不要忘
ni xian xiu xi bu yong hui fu|你先休息不用回复
hao yi dian le jiu fang xin le|好一点了就放心了
wo zhi shi you yi dian gan mao|我只是有一点感冒
zhe ji tian tian qi bian hua da|这几天天气变化大
ta yang chu lai yi fu neng gan|太阳出来衣服能干
wo ba bei zi na chu qu shai|我把被子拿出去晒
wai mian xia xue le ni kan|外面下雪了你看
jin nian dong tian lai de zao|今年冬天来得早
hua kai de shi hou zai lai kan|花开的时候再来看
shu ye luo zai tai jie shang|树叶落在台阶上
wo gang ba bao gao fa chu qu|我刚把报告发出去
zhe fen biao ge hai xu yao he dui|这份表格还需要核对
qing ba fu jian zai fa yi ci|请把附件再发一次
hui yi ji lu wo lai zheng li|会议记录我来整理
shou dao hou qing hui fu yi xia|收到后请回复一下
zhe ge ren wu ming tian ti jiao|这个任务明天提交
ni neng bang wo que ren jin du ma|你能帮我确认进度吗
wo men xian ba si lu li qing|我们先把思路理清
zhong yao de nei rong biao chu lai|重要的内容标出来
zhe bu fen ke yi zai jian hua|这部分可以再简化
qian mian de ban ben xian bao liu|前面的版本先保留
wo zhao dao le yi ge xin ban fa|我找到了一个新办法
wen jian ming zi bu yao gai dong|文件名字不要改动
bao cun zhi qian xian yu lan|保存之前先预览
wan cheng yi hou wo hui tong zhi|完成以后我会通知
zhe ge lian jie dian bu kai|这个链接点不开
wang luo bu tai wen ding|网络不太稳定
qing deng wo chong xin deng lu|请等我重新登录
mi ma wo yi jing chong zhi le|密码我已经重置了
wo xiang xiu gai yi xia bei zhu|我想修改一下备注
gong xi ni tong guo mian shi|恭喜你通过面试
zhe zhen shi ge hao xiao xi|这真是个好消息
ni zhun bei de hen chong fen|你准备得很充分
wo jue de ni ke yi shi shi|我觉得你可以试试
bie tai jin zhang man man lai|别太紧张慢慢来
bu dong de di fang ke yi wen|不懂的地方可以问
jin tian de lian xi dao zhe li|今天的练习到这里
wo ba bi ji zheng li hao le|我把笔记整理好了
zhe dao ti you ling yi zhong jie fa|这道题有另一种解法
xian kan li zi zai zuo lian xi|先看例子再做练习
zhe ge zi wo yi qian jian guo|这个字我以前见过
ni du de su du ke yi man dian|你读的速度可以慢点
wo men yi qi fu xi yi bian|我们一起复习一遍
zhe ci kao shi bu yao cu xin|这次考试不要粗心
shu bao li hai you yi ben ben zi|书包里还有一本本子
lao shi shuo yao an shi jiao|老师说要按时交
ba hai zi jie hui lai le ma|把孩子接回来了吗
ta zai fang jian li hua hua|他在房间里画画
ni kan zhe ge ji mu da de|你看这个积木搭的
wan ju wan hao yao shou qi lai|玩具玩好要收起来
jin tian ye yao kuai kuai le le|今天也要快快乐乐
sheng ri li wu yi jing ji chu|生日礼物已经寄出
xi wang ni mei tian dou kai xin|希望你每天都开心
wo gei ba ma mai le dian dong xi|我给爸妈买了点东西
you kong gei jia li da ge dian hua|有空给家里打个电话
zhe ge yan se geng shi he ni|这个颜色更适合你
ma shu bu he shi ke yi huan|码数不合适可以换
qing wen zhe ge hai you huo ma|请问这个还有货吗
zhe jia dian de fu wu bu cuo|这家店的服务不错
wo xiang xian bi jiao yi xia|我想先比较一下
ke yi bang wo da bao ma|可以帮我打包吗
fa piao qing kai dian zi de|发票请开电子的
wo yong shou ji fu kuan|我用手机付款
qing ba di zhi fa gei wo|请把地址发给我
zhe ge bao zhuang mei you po sun|这个包装没有破损
ni xian mang bu yong guan wo|你先忙不用管我
wo hai zai xiang zhe jian shi|我还在想这件事
zhe yang an pai ke yi ma|这样安排可以吗
wo men gai tian zai yue|我们改天再约
wo ke neng ji cuo shi jian le|我可能记错时间了
bu hao yi si rang ni jiu deng|不好意思让你久等
ni shuo de wo dou ji xia le|你说的我都记下了
zhe ge jian yi hen you bang zhu|这个建议很有帮助
wo yuan yi zai chang shi yi ci|我愿意再尝试一次
man man zou zong hui dao de|慢慢走总会到的
wo hui ren zhen kao lv de|我会认真考虑的
xian ba yan qian de shi zuo hao|先把眼前的事做好
you xu yao sui shi zhao wo|有需要随时找我
kan dao ni de xiao xi hen gao xing|看到你的消息很高兴
wo men dou zai yi dian dian jin bu|我们都在一点点进步
bu yong zhao ji wo deng ni|不用着急我等你
ni ke yi xiang xin zi ji|你可以相信自己
zhe yi tian guo de hen chong shi|这一天过得很充实
wo jue de zhe yang jiu ting hao|我觉得这样就挺好
liu yi dian shi jian gei zi ji|留一点时间给自己
ming tian you shi xin de kai shi|明天又是新的开始
wan feng chui qi lai hen shu fu|晚风吹起来很舒服
xiao qu men kou you yi jia mian guan|小区门口有一家面馆
wo ba dian nao chong qi le|我把电脑重启了
ru guo xia yu jiu gai cheng shi nei|如果下雨就改成室内
""")

group("phrase_full", """
ren sheng mu biao|人生目标
zi you zhi ye|自由职业
shi jian guan li|时间管理
gong gong jiao tong|公共交通
sheng tai huan jing|生态环境
cheng shi gui hua|城市规划
yi liao bao xian|医疗保险
wen hua chuan cheng|文化传承
ke xue jing shen|科学精神
qing xu jia zhi|情绪价值
jing ji yu suan|经济预算
shi chang diao cha|市场调查
feng xian ping gu|风险评估
zi yuan zheng he|资源整合
chan pin she ji|产品设计
pin pai ding wei|品牌定位
du li si kao|独立思考
chang qi ji lei|长期积累
sheng huo fang shi|生活方式
shi wu lian tiao|食物链条
ji chu jiao yu|基础教育
zhi shi chan quan|知识产权
gong ping jing zheng|公平竞争
xin xi tou ming|信息透明
an quan yin huan|安全隐患
jin ji yu an|紧急预案
fu wu zhi liang|服务质量
gong zuo xiao lv|工作效率
ren ji guan xi|人际关系
wen zi bian ji|文字编辑
wan zheng ji lu|完整记录
mu biao ren qun|目标人群
ti yan gai jin|体验改进
jiao hu she ji|交互设计
ke chi xu fa zhan|可持续发展
lun li dao de|伦理道德
xin ren ji chu|信任基础
guo cheng kong zhi|过程控制
dong tai ping heng|动态平衡
chuang xin neng li|创新能力
qi hou bian hua|气候变化
ji shu chuang xin|技术创新
gong yi huo dong|公益活动
yi shu biao da|艺术表达
chuan tong jie ri|传统节日
cheng shi ji yi|城市记忆
zai xian jiao yu|在线教育
xin li jian kang|心理健康
huan bao cai liao|环保材料
shu zi jing ji|数字经济
shi pin an quan|食品安全
zi ran jing guan|自然景观
ji ben yuan ze|基本原则
li shi bei jing|历史背景
kong jian bu ju|空间布局
qing gan gong ming|情感共鸣
ti yu jing sai|体育竞赛
guo ji he zuo|国际合作
qi ye wen hua|企业文化
tu shu chu ban|图书出版
lao dong he tong|劳动合同
ji ben gong zi|基本工资
he xin jing zheng li|核心竞争力
yi jian fan kui|意见反馈
quan xian guan li|权限管理
you hao xie shang|友好协商
chan ye sheng ji|产业升级
xiang cun zhen xing|乡村振兴
shi yong jia zhi|使用价值
gao xiao xie zuo|高效协作
ren gong fu wu|人工服务
chuan bo qu dao|传播渠道
ge ren cheng zhang|个人成长
qing shao nian jiao yu|青少年教育
chan pin sheng ming zhou qi|产品生命周期
ben di zi yuan|本地资源
shuang xiang gou tong|双向沟通
he zuo huo ban|合作伙伴
yi dong zhi fu|移动支付
quan min yue du|全民阅读
duan qi ji hua|短期计划
chang yuan gui hua|长远规划
zhuan ye su yang|专业素养
he li fen gong|合理分工
zhi zao gong yi|制造工艺
zhi liang bao zheng|质量保证
shu ju an quan|数据安全
yu yan biao da|语言表达
yi wu jiao yu|义务教育
xing ye biao zhun|行业标准
ge xing xu qiu|个性需求
li jie neng li|理解能力
she hui ze ren|社会责任
hu lian hu tong|互联互通
zi wo guan li|自我管理
fen xi bao gao|分析报告
wu liu pei song|物流配送
chu xing fu wu|出行服务
jie neng jian pai|节能减排
yun dong xi guan|运动习惯
""")

group("multi_initial", """
nan kai da xue|南开大学
qing hua da xue|清华大学
fu dan da xue|复旦大学
zhe jiang da xue|浙江大学
nan jing da xue|南京大学
wu han da xue|武汉大学
ha er bin gong ye da xue|哈尔滨工业大学
zhong guo ke xue yuan|中国科学院
zhong guo ren min yin hang|中国人民银行
zhong guo gong shang yin hang|中国工商银行
zhong guo nong ye yin hang|中国农业银行
zhong guo jian she yin hang|中国建设银行
zhong guo you zheng|中国邮政
zhong guo shi you|中国石油
zhong guo shi hua|中国石化
guo jia dian wang|国家电网
zhong yang dian shi tai|中央电视台
guo jia tu shu guan|国家图书馆
zi jin cheng|紫禁城
yi he yuan|颐和园
tian an men|天安门
wan li chang cheng|万里长城
hu lian wang|互联网
dian zi you jian|电子邮件
cang hai sang tian|沧海桑田
hai kuo tian kong|海阔天空
chun nuan hua kai|春暖花开
feng he ri li|风和日丽
yi wang wu qian|一往无前
bu yue er tong|不约而同
yi si bu gou|一丝不苟
shui dao qu cheng|水到渠成
xun xu jian jin|循序渐进
zi qiang bu xi|自强不息
qi xin xie li|齐心协力
jing yi qiu jing|精益求精
shi shi qiu shi|实事求是
wen gu zhi xin|温故知新
shou wang xiang zhu|守望相助
xin xiang shi cheng|心想事成
wan shi ru yi|万事如意
yi fan feng shun|一帆风顺
xing fu an kang|幸福安康
you tiao bu wen|有条不紊
xi wen le jian|喜闻乐见
shou yi fei qian|受益匪浅
jian yi yong wei|见义勇为
ren shan ren hai|人山人海
che shui ma long|车水马龙
shan qing shui xiu|山清水秀
wan zi qian hong|万紫千红
bai hua qi fang|百花齐放
niao yu hua xiang|鸟语花香
wan lai ju ji|万籁俱寂
yuan yuan liu chang|源远流长
bo da jing shen|博大精深
zi you zi zai|自由自在
feng ping lang jing|风平浪静
yi mu liao ran|一目了然
yi ju liang de|一举两得
shi ban gong bei|事半功倍
ben lai ru ci|本来如此
yuan lai ru ci|原来如此
sheng ri kuai le|生日快乐
zao ri kang fu|早日康复
huan ying guang lin|欢迎光临
qing duo guan zhao|请多关照
bu ke si yi|不可思议
wu neng wei li|无能为力
shi guan zhong da|事关重大
yan jian wei shi|眼见为实
hu ran zhi jian|忽然之间
yi nian si ji|一年四季
si mian ba fang|四面八方
shi quan shi mei|十全十美
""", "initials")

group("mixed_pinyin", """
zuo ye xi tong|作业系统
cao zuo shou ce|操作手册
dui hua kuang|对话框
zi yuan guan li qi|资源管理器
ren wu guan li qi|任务管理器
zhong ying wen qie huan|中英文切换
shu ru fa she zhi|输入法设置
ping mu fen bian lv|屏幕分辨率
zi ti da xiao|字体大小
zi dong bao cun|自动保存
wen jian jia|文件夹
wen ben bian ji qi|文本编辑器
kuai jie fang shi|快捷方式
yin liang tiao jie|音量调节
wang luo lian jie|网络连接
yong hu ming|用户名
deng lu zhuang tai|登录状态
quan xian she zhi|权限设置
shu ju tong bu|数据同步
ben di bei fen|本地备份
yu lan mo shi|预览模式
ye mian bu ju|页面布局
su du you hua|速度优化
cuo wu chu li|错误处理
ruan jian geng xin|软件更新
ban ben hao|版本号
xi tong tong zhi|系统通知
dan chu chuang kou|弹出窗口
guan jian zi|关键字
zi fu bian ma|字符编码
yu yin shi bie|语音识别
tu xiang chu li|图像处理
zi dong tian chong|自动填充
pi liang dao ru|批量导入
shen se pei se|深色配色
qian se bei jing|浅色背景
tou ming chuang kou|透明窗口
hou tai ren wu|后台任务
qian tai ying yong|前台应用
hua dong xuan ze|滑动选择
he cha jie guo|核查结果
ci tiao pai xu|词条排序
wen ben xuan qu|文本选区
xiao xi tong zhi|消息通知
hu dong fan kui|互动反馈
chang jing shi bie|场景识别
ji yi mo shi|记忆模式
zi ding yi ci ku|自定义词库
bo fang lie biao|播放列表
yin pin shu chu|音频输出
shi pin jie tu|视频截图
wen jian ya suo|文件压缩
ya suo bao|压缩包
shi shi yu lan|实时预览
li xian shi yong|离线使用
yin si bao hu|隐私保护
xi tong zi yuan|系统资源
nei cun zhan yong|内存占用
shu biao dian ji|鼠标点击
jian pan shu ru|键盘输入
guang biao wei zhi|光标位置
che xiao cao zuo|撤销操作
duan luo ge shi|段落格式
ye jiao bian hao|页脚编号
mu lu jie gou|目录结构
she bei xing hao|设备型号
chu shi zhuang tai|初始状态
mo ren xuan xiang|默认选项
yu yan pian hao|语言偏好
zi dong chong shi|自动重试
chong fu shu ju|重复数据
can shu tiao zheng|参数调整
zhong zhi she zhi|重置设置
que ren bao cun|确认保存
zhi chi zhong xin|支持中心
""", "mixed")

group("polyphone", """
yin hang hang zhang|银行行长
xing wei gui fan|行为规范
hang ye xie hui|行业协会
bu xing jie|步行街
chong xin kai shi|重新开始
zhong liang dan wei|重量单位
chong fu cao zuo|重复操作
zhong yao yi ju|重要依据
yin yue hui|音乐会
kuai le tong nian|快乐童年
le guan xin tai|乐观心态
yue qi yan zou|乐器演奏
chang du bi li|长度比例
zhang da cheng ren|长大成人
chang qi tou zi|长期投资
sheng zhang huan jing|生长环境
hai you ji hui|还有机会
huan shu ri qi|还书日期
huan kuan ji hua|还款计划
hai shi yuan yang|还是原样
xuan zhuan mu ma|旋转木马
zhuan bian si lu|转变思路
zhuan dong zhou cheng|转动轴承
zhuan fa xiao xi|转发消息
jiao shi zhi ge|教师资格
jiao ni yi zhao|教你一招
jiao xue fang fa|教学方法
jiao wo zuo fan|教我做饭
xing fen bu yi|兴奋不已
xing qu ai hao|兴趣爱好
gao xing er lai|高兴而来
xing wang fa da|兴旺发达
zhe zhi xiao chuan|折纸小船
she ben sheng yi|折本生意
da zhe you hui|打折优惠
shou bi shang hai|手臂伤害
ge bei teng tong|胳臂疼痛
de xin ying shou|得心应手
de dao ren ke|得到认可
dei xiang ban fa|得想办法
""")

group("names_places", """
chong qing shi|重庆市
chang sha shi|长沙市
xia men shi|厦门市
liu pan shui|六盘水
le shan shi|乐山市
luo yang shi|洛阳市
su zhou shi|苏州市
quan zhou shi|泉州市
ning bo shi|宁波市
he fei shi|合肥市
hu he hao te|呼和浩特
wu lu mu qi|乌鲁木齐
yi li ha sa ke|伊犁哈萨克
jiu zhai gou|九寨沟
du jiang yan|都江堰
zhang jia jie|张家界
huang guo shu|黄果树
xiang ge li la|香格里拉
chang bai shan|长白山
qi lian shan|祁连山
qin shi huang|秦始皇
si ma qian|司马迁
zhu ge liang|诸葛亮
li shi zhen|李时珍
qian xue sen|钱学森
deng jia xian|邓稼先
tu you you|屠呦呦
yang zhen ning|杨振宁
lin hui yin|林徽因
zhang ai ling|张爱玲
""")

group("technical", """
nei cun xie lou|内存泄漏
si suo jian ce|死锁检测
bing fa kong zhi|并发控制
yuan zi cao zuo|原子操作
wu suo dui lie|无锁队列
shuang huan chong|双缓冲
yi bu hui diao|异步回调
zhi zhen xuan kong|指针悬空
dui zhan yi chu|堆栈溢出
nei cun yue jie|内存越界
shi wu ge li|事务隔离
ban ben jian rong|版本兼容
zheng shu xia yi|整数下溢
mi yue xie shang|密钥协商
fei dui cheng jia mi|非对称加密
shu zi qian ming|数字签名
zheng shu lian|证书链
ling zhi shi zheng ming|零知识证明
fen bu shi suo|分布式锁
yi zhi xing ha xi|一致性哈希
can cha wang luo|残差网络
zi zhu yi li|自注意力
wei tiao can shu|微调参数
ti du xia jiang|梯度下降
xiang liang jian suo|向量检索
""")

GROUPS["english"] = [dict(category="english", input=s, expected=s) for s in ("browser", "clipboard", "desktop", "backup", "network")]

EXPECTED_COUNTS = {"daily_sentence":150,"phrase_full":100,"multi_initial":75,"mixed_pinyin":75,"polyphone":40,"names_places":30,"technical":25,"english":5}
for k,v in EXPECTED_COUNTS.items(): assert len(GROUPS[k]) == v, (k,len(GROUPS[k]),v)
rows = [row for group_rows in GROUPS.values() for row in group_rows]
assert len(rows) == 500
assert len({(r["input"],r["expected"]) for r in rows}) == 500
assert len({r["expected"] for r in rows}) == 500
# Known development inputs are excluded; engine/training data are never read.
known = {"nihao","zhongguo","xian","xi'an","fangan","shanghai","woaini","jintiantianqihenhao","womingtianqubeijing","zhonghuarenmingongheguo","nh","zhongg","hello","women","ra"}
assert not any(r["input"] in known for r in rows)
out = ROOT / "heldout-v1.jsonl"
payload = "".join(json.dumps(r,ensure_ascii=False,separators=(",",":"))+"\n" for r in rows).encode("utf-8")
if out.exists() and out.read_bytes() != payload: raise RuntimeError("Frozen output differs; create a new version instead of overwriting labels")
out.write_bytes(payload)
print(json.dumps({"sha256":hashlib.sha256(payload).hexdigest(),"cases":len(rows),"categories":EXPECTED_COUNTS},ensure_ascii=False,indent=2))

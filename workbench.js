const designs=[
 [12,'纸白','柔和纸色，专注文字本身。','#edf0e3','#faf8f2','#343b35','#255f49','#fff','日常专注'],
 [13,'墨色','清晰墨蓝，沉浸每一个字。','#dfe5ec','#171e27','#e3e9f0','#c5d9fa','#192b45','沉浸书写'],
 [0,'琉璃幻彩','保留幻彩质感，让文字更清晰。','#ebe5f2','#211c32','#f4eaff','#bc9ce6','#221a32','流光材质'],
 [1,'极简磁吸','精确的高亮，轻盈的跟随。','#e8e8e7','#0d0f14','#edf0f7','#51404b','#fff','磁吸高亮'],
 [2,'莫奈睡莲','柔和色彩，安静地流动。','#e4ece1','#2c3c36','#e4eddd','#accbaa','#243629','水面色彩'],
 [5,'现代原生','熟悉的系统感，轻巧而克制。','#e4e8ed','#282c34','#f3f3f5','#486475','#fff','原生质感'],
 [6,'苹果玻璃','通透的层次，柔和的高亮。','#dfeae5','#263a37','#f6f6f8','#2ba99d','#fff','通透层次'],
 [7,'新野兽派','鲜明轮廓，让选词更有个性。','#eae6d5','#151515','#fff','#ffe600','#000','鲜明对比'],
 [8,'赛博终端','保留终端风格和荧光色彩。','#dfe7dc','#030c07','#4ade80','#22c55e','#021207','终端光感'],
 [3,'故障艺术','有节奏的错位，清晰的阅读。','#e8e1eb','#21182b','#f4e6ff','#da92d5','#20132b','实验表达'],
 [4,'生成式·流场','光线缓缓流过候选窗。','#e0e9e8','#142e32','#daf9f5','#57b9b0','#142e32','流动光线'],
 [9,'生成式·粒子星云','让星云成为文字的背景。','#e4e1ee','#211b34','#ede6ff','#b59ddb','#221b34','星云微光'],
 [10,'生成式·分形脉冲','微光脉冲，跟随输入节奏。','#eee3e3','#321e29','#ffe8f2','#dd9db5','#321e29','节奏微光'],
 [11,'生成式·经典','延续熟悉的生成式光影。','#e1e8eb','#1b2837','#e5effb','#88b5db','#1b2837','经典动效']
].map(([id,name,description,bg,panel,fg,active,afg,caption])=>({id,name,description,bg,panel,fg,active,afg,caption}));
const samples={shurufa:['输入法','输入','输入方式','输入体验','输入框','输入设备','输入文字','输入内容','输入中'],nihao:['你好','您好','你好吗','你好呀','你好世界','你好朋友','你好啊','你好么','你好哇'],sheji:['设计','涉及','射击','设计师','设计稿','设计语言','设计系统','设计方案','设计规范'],changju:['让每一次输入都自然流畅','输入法界面设计与交互体验','保持专注，表达所想','候选词的长文本测试','为灵感留一点空间','长句候选六','长句候选七','长句候选八','长句候选九']};
let config={style:12,theme:1,fontSize:16,count:5,motion:true};
try{const saved=JSON.parse(localStorage.getItem('mmfree-workbench')||'{}');config={...config,...saved};}catch{}
if(!designs.some(d=>d.id===config.style))config.style=12;
if(![0,1,2].includes(config.theme))config.theme=1;
if(![5,7,9].includes(config.count))config.count=5;
config.fontSize=Math.max(12,Math.min(24,Number(config.fontSize)||16));
const frame=document.getElementById('live-preview'),gallery=document.getElementById('style-gallery');
let cur=0,query='shurufa',committed='',activeFilter='all';
function candidates(){return (samples[query]||[]).slice(0,config.count);}
function save(){try{localStorage.setItem('mmfree-workbench',JSON.stringify(config));}catch{}}
function render(){
 const d=designs.find(d=>d.id===config.style);const dark=config.theme===2||(config.theme===0&&matchMedia('(prefers-color-scheme:dark)').matches);
 document.getElementById('style-name').textContent=d.name;document.getElementById('style-description').textContent=d.description;
 document.getElementById('selected-swatch').style.background=d.active;document.getElementById('scene').classList.toggle('dark',dark);
 document.getElementById('font-output').textContent=config.fontSize+' px';document.getElementById('font-size').value=config.fontSize;
 document.getElementById('motion').checked=config.motion;
 document.querySelectorAll('[data-theme]').forEach(b=>b.setAttribute('aria-pressed',String(+b.dataset.theme===config.theme)));
 document.querySelectorAll('[data-count]').forEach(b=>b.setAttribute('aria-pressed',String(+b.dataset.count===config.count)));
 document.querySelectorAll('.style-card').forEach(b=>{const selected=+b.dataset.style===config.style;b.setAttribute('aria-pressed',String(selected));b.querySelector('.card-status').innerHTML=selected?'<span class="check" aria-label="已选择">✓</span>':(+b.dataset.style>=12?'<span class="new-tag">新设计</span>':'');});
 const win=frame.contentWindow;if(typeof win?.updateState==='function'){
  win.updateState({items:candidates(),cur,style:config.style,dark,theme:config.theme,systemDark:matchMedia('(prefers-color-scheme:dark)').matches,fontSize:config.fontSize,page:0,pages:1,comp:query});
  let style=win.document.getElementById('workbench-motion');if(!style){style=win.document.createElement('style');style.id='workbench-motion';win.document.head.append(style);}style.textContent=config.motion?'':'*,*::before,*::after{animation:none!important;transition:none!important}';
 }
 document.getElementById('composition-label').textContent=query||'等待输入';save();
}
function buildGallery(){gallery.replaceChildren();designs.filter(d=>activeFilter==='all'||(activeFilter==='new'?d.id>=12:d.id<12)).forEach(d=>{
 const b=document.createElement('button');b.type='button';b.className='style-card';b.dataset.style=d.id;b.setAttribute('aria-label',`选择${d.name}`);
 b.style.cssText=`--thumb-bg:${d.bg};--thumb-panel:${d.panel};--thumb-fg:${d.fg};--thumb-active:${d.active};--thumb-afg:${d.afg};`;
 b.innerHTML=`<div class="thumbnail" aria-hidden="true"><div class="mini-candidate"><span><b>1.</b>输入法</span><span><b>2.</b>输入</span><span><b>3.</b>输入方式</span></div></div><div class="style-card-meta"><div><strong>${d.name}</strong><small>${d.caption}</small></div><span class="card-status"></span></div>`;
 b.onclick=()=>{config.style=d.id;cur=0;render();};gallery.append(b);
});render();}
function setQuery(value){query=value.toLowerCase().replace(/\s/g,'');cur=0;document.getElementById('pinyin').value=value;
 const known=!!samples[query];document.getElementById('input-status').textContent=known?'示例候选演示 · 不连接系统词库':query?'暂无此拼音的示例，请试试 nihao、sheji 或长词测试。':'输入示例拼音，开始预览。';render();}
function pick(index){const item=candidates()[index];if(!item)return;committed+=item;document.getElementById('committed').textContent=committed;document.getElementById('selection-feedback').textContent=`已选择「${item}」 · 预览选词反馈`;}
frame.addEventListener('load',()=>{frame.contentWindow.addEventListener('ime-message',e=>{
 const m=e.detail;if(m.action==='pick')pick(m.index);if(m.action==='resize'){frame.style.height=m.height+'px';frame.parentElement.style.height=m.height+'px';}
 if(m.action==='saveStyle'){config.style=m.style;render();}if(m.action==='saveTheme'){config.theme=m.theme;render();}
 if(m.action==='openSettings'||m.action==='openDataFolder')document.getElementById('selection-feedback').textContent='此操作在实际输入法中可用；当前为浏览器预览。';
 });render();});
document.querySelectorAll('[data-theme]').forEach(b=>b.onclick=()=>{config.theme=+b.dataset.theme;render();});
document.querySelectorAll('[data-count]').forEach(b=>b.onclick=()=>{config.count=+b.dataset.count;cur=0;render();});
document.getElementById('font-size').oninput=e=>{config.fontSize=+e.target.value;render();};
document.getElementById('motion').onchange=e=>{config.motion=e.target.checked;render();};
document.getElementById('pinyin').oninput=e=>setQuery(e.target.value);
document.getElementById('pinyin').onkeydown=e=>{if(!candidates().length)return;if(e.key==='ArrowRight'||e.key==='ArrowLeft'){cur=(cur+(e.key==='ArrowRight'?1:-1)+candidates().length)%candidates().length;e.preventDefault();render();}if(e.key===' '||e.key==='Enter'){e.preventDefault();pick(cur);}if(/^[1-9]$/.test(e.key)){e.preventDefault();pick(+e.key-1);}};
document.querySelectorAll('[data-sample]').forEach(b=>b.onclick=()=>setQuery(b.dataset.sample));
document.querySelectorAll('[data-filter]').forEach(b=>b.onclick=()=>{activeFilter=b.dataset.filter;document.querySelectorAll('[data-filter]').forEach(x=>x.setAttribute('aria-pressed',String(x===b)));buildGallery();});
document.querySelectorAll('[data-view]').forEach(b=>b.onclick=()=>{document.querySelectorAll('[data-view]').forEach(x=>x.classList.toggle('selected',x===b));document.getElementById('current-view').textContent=b.textContent.trim();document.getElementById('guide').hidden=b.dataset.view!=='guide';if(b.dataset.view==='typing')document.getElementById('pinyin').focus();if(b.dataset.view==='guide')document.getElementById('guide').scrollIntoView({behavior:'smooth'});if(b.dataset.view==='appearance')document.getElementById('appearance').scrollIntoView({behavior:'smooth'});});
document.getElementById('reset').onclick=()=>{config={style:12,theme:1,fontSize:16,count:5,motion:true};committed='';cur=0;document.getElementById('committed').textContent='试着写下你的下一句';document.getElementById('selection-feedback').textContent='点击候选词，体验选择反馈。';setQuery('shurufa');};
matchMedia('(prefers-color-scheme:dark)').addEventListener('change',()=>{if(config.theme===0)render();});
buildGallery();

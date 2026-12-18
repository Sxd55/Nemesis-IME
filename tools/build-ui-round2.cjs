// 第二轮效果图：在正式 cand_web.html 的副本上叠加提案样式（不改正式文件）。
// 输出 proposals/ui-round-20261215/round-2/candidate.html，由 index.html 用 iframe + URL 参数驱动。
const fs = require('fs');
const html = fs.readFileSync('cand_web.html', 'utf8');
const css = `
/* ===== 提案 A：剪贴板面板竖排 + 角标（所有预设） ===== */
body.lab-composed .ime-card.clip-panel{flex-direction:column!important;align-items:stretch!important;max-width:min(320px,calc(100vw - 56px))!important}
body.lab-composed .ime-card.clip-panel .cand-list{flex-direction:column!important;align-items:stretch!important;gap:1px!important;width:100%!important;min-width:0!important}
body.lab-composed .ime-card.clip-panel .cand-item{justify-content:flex-start!important;max-width:100%!important;min-width:0!important;overflow:hidden!important;box-sizing:border-box!important}
body.lab-composed .ime-card.clip-panel .cand-text,body.lab-composed .ime-card.clip-panel .cand-word{max-width:100%!important;overflow:hidden!important;text-overflow:ellipsis!important}
body.lab-composed .ime-card.clip-panel[data-look="dot-field"]{border-radius:16px!important;padding:8px 14px!important}
body.lab-composed .ime-card.clip-panel[data-look="glass-surface"]{padding:8px 14px!important}
body.lab-composed .ime-card.clip-panel #cand-pager{align-self:flex-end}
.clip-badge{position:relative;z-index:3;align-self:flex-start;font:600 11px/16px "Microsoft YaHei UI",sans-serif;padding:0 6px;margin:1px 0 2px;
  border:1px solid currentColor;border-radius:3px;opacity:.78;color:var(--fg,currentColor)}
body.lab-composed .ime-card.clip-empty .cand-item{opacity:.55;font-style:italic}
/* ===== 提案 B：中英混输候选里的英文用西文等宽字体 ===== */
.cand-text .latin,.cand-word .latin{font-family:"Cascadia Mono","Consolas",monospace;font-weight:600;letter-spacing:0}
/* ===== 提案 C2：液态光学在浅色背景上的文字可读性 ===== */
html.glass-fix body .ime-card[data-look="glass-surface"] .cand-item,html.glass-fix body .ime-card[data-look="glass-surface"] .cand-text{
  text-shadow:0 0 1px rgba(8,16,34,.7),0 1px 5px rgba(8,16,34,.75)!important}
html.glass-fix body .ime-card[data-look="glass-surface"]{background-color:rgba(18,26,44,.42)!important}
/* C3：按背后亮度自动切换深色字（原生侧根据桌面采样亮度切换；此处在浅色背景上模拟） */
html.glass-dark-text body .ime-card[data-look="glass-surface"] .cand-item,html.glass-dark-text body .ime-card[data-look="glass-surface"] .cand-text,html.glass-dark-text body .ime-card[data-look="glass-surface"] .cand-idx{color:#121a2c!important;text-shadow:0 0 2px rgba(255,255,255,.85),0 1px 4px rgba(255,255,255,.7)!important}
/* ===== 提案 D：Micro Slats 安全区收窄（外发光扩散缩小） ===== */
html.slats-tight body.lab-composed .ime-card[data-look="micro-slats"]{box-shadow:0 8px 22px rgba(0,0,0,.8),0 0 14px rgba(168,85,247,.28)!important}
`;
const js = `
(()=>{'use strict';
const q=new URLSearchParams(location.search);
const style=Number(q.get('style')||17),mode=q.get('mode')||'pinyin';
{const bg=q.get('bg')==='light'?'#eef1f6':(q.get('bg')==='photo'?'linear-gradient(120deg,#f6e7c8,#cfe3f6 45%,#ffffff 70%,#e8d6f4)':'#1d2230');document.documentElement.style.setProperty('background',bg,'important');document.body.style.setProperty('background',bg,'important');}
if(q.get('glassFix')==='1')document.documentElement.classList.add('glass-fix');if(q.get('glassFix')==='2'&&q.get('bg')!=='dark')document.documentElement.classList.add('glass-dark-text');
if(q.get('slatsTight')==='1')document.documentElement.classList.add('slats-tight');
const data={pinyin:['输入法','输入','书','树','数','属','熟'],pinyin5:['输入法','书写','树木','数据','属性'],mixed:['打开VSCode','dakaiVSCode'],
 clip:['会议改到周四下午三点，地点…','https://github.com/mnemosy…','第一行 第二行','SELECT * FROM users WHERE…','非对称加密','13800001234','亲爱的同事们：本周五…'],
 clipEmpty:['（剪贴板暂无记录）']};
const card=document.querySelector('.ime-card');
function decorate(){
  card.classList.toggle('clip-panel',mode==='clip'||mode==='clipEmpty');
  card.classList.toggle('clip-empty',mode==='clipEmpty');
  let badge=card.querySelector('.clip-badge');
  if((mode==='clip'||mode==='clipEmpty')&&q.get('badge')!=='0'){
    if(!badge){badge=document.createElement('span');badge.className='clip-badge';badge.textContent='剪贴板';}
    const list=card.querySelector('.cand-list');if(list&&badge.nextSibling!==list)list.before(badge);
  }else badge?.remove();
  if(q.get('latin')!=='0')for(const t of card.querySelectorAll('.cand-text,.cand-word')){
    const mixedLike=/[A-Za-z]/.test(t.textContent)&&(/[\\u4e00-\\u9fff]/.test(t.textContent)||mode==='mixed');
    if(t.dataset.latin===t.textContent||!mixedLike)continue;
    const text=t.textContent;t.innerHTML=text.replace(/[&<>]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;'}[c])).replace(/[A-Za-z][A-Za-z0-9._\\-]*/g,m=>'<span class="latin">'+m+'</span>');t.dataset.latin=t.textContent;
  }
  const fill=card.querySelector('.review-fill'),active=card.querySelector('.cand-item.active');
  if((mode==='clip'||mode==='clipEmpty')&&fill&&active&&!fill.hidden){
    let x=active.offsetLeft,y=active.offsetTop,p=active.offsetParent;while(p&&p!==card){x+=p.offsetLeft;y+=p.offsetTop;p=p.offsetParent}
    Object.assign(fill.style,{width:active.offsetWidth+'px',height:active.offsetHeight+'px',transform:'translate3d('+x+'px,'+y+'px,0)',borderRadius:'10px'});
  }
  const glassFill=card.parentElement?.querySelector('.glass-optic-fill');
  if((mode==='clip'||mode==='clipEmpty')&&glassFill&&active&&!glassFill.hidden){
    const cr=card.getBoundingClientRect(),wr=card.parentElement.getBoundingClientRect(),ar=active.getBoundingClientRect();
    const w=Math.min(ar.width,Math.max(40,cr.width-20));
    Object.assign(glassFill.style,{width:w+'px',height:ar.height+'px',borderRadius:(ar.height/2)+'px',
      transform:'translate3d('+(ar.left-wr.left)+'px,'+(ar.top-wr.top)+'px,0)'});
  }
}
new MutationObserver(()=>requestAnimationFrame(decorate)).observe(card,{childList:true,subtree:true,characterData:true});
window.updateState({style,items:data[mode]||data.pinyin,cur:0,page:0,pages:mode==='clip'?2:1,fontSize:14,anim:true});
decorate();
setTimeout(()=>{decorate();window.dispatchEvent(new Event('resize'));setTimeout(decorate,80);},80);
// 键盘：左右/上下选词（便于在审核页里点进 iframe 试用）
addEventListener('keydown',e=>{const s=window.getIMEState();const n=(data[mode]||data.pinyin).length;
  if(['ArrowRight','ArrowDown'].includes(e.key))window.updateState({cur:Math.min(n-1,s.activeIndex+1)});
  if(['ArrowLeft','ArrowUp'].includes(e.key))window.updateState({cur:Math.max(0,s.activeIndex-1)});});
})();`;
const out = html.replace('</head>', '<style>' + css + '</style></head>').replace(/<\/body>(?![\s\S]*<\/body>)/, '<script>' + js + '</script></body>');
fs.mkdirSync('proposals/ui-round-20261215/round-2', { recursive: true });
fs.writeFileSync('proposals/ui-round-20261215/round-2/candidate.html', out);
console.log('round-2 candidate copy written');

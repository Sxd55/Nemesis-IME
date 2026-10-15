// Host protocol is deliberately unchanged: pick / resize / saveStyle / saveTheme.
const stylesInfo = [
  [0,'holo','琉璃幻彩',true,'#b895f2'],[1,'raycast','极简磁吸',true,'#ec607b'],
  [2,'monet','莫奈睡莲',true,'#8dbfa4'],[3,'glitch','故障艺术',false,'#eb74c2'],
  [4,'flow','生成式·流场',true,'#6bbfc2'],[5,'fluent','现代原生',false,'#60bff0'],
  [6,'glass','苹果玻璃',true,'#60cbbb'],[7,'brutal','新野兽派',false,'#e8d537'],
  [8,'crt','赛博终端',false,'#42d680'],[9,'nebula','生成式·粒子星云',true,'#9f84ec'],
  [10,'pulse','生成式·分形脉冲',true,'#eb939a'],[11,'gen','生成式·经典',true,'#89b8d3'],
  [12,'paper','纸白',true,'#d7dfc4'],[13,'ink','墨色',true,'#6d8bab']
].map(([id,cls,name,hl,color])=>({id,cls:'p-'+cls,name,hl,color}));
const candBox=document.getElementById('cand-box'), candList=document.getElementById('cand-list');
const candPager=document.getElementById('cand-pager'), hl=document.getElementById('hl');
const webMenu=document.getElementById('web-menu'), menuStyles=document.getElementById('menu-styles');
const stage=document.getElementById('stage');
const inHost=!!window.chrome?.webview;
let currentStyleId=0,isMenuOpen=false,lastSize='',themeMode=0,renderedState=null;
const media=matchMedia('(prefers-color-scheme: dark)');
function notifyHost(msg) {
  if(inHost) window.chrome.webview.postMessage(msg);
  window.dispatchEvent(new CustomEvent('ime-message',{detail:msg}));
}
function persist(){if(!inHost)try{localStorage.setItem('mmfree-appearance',JSON.stringify({style:currentStyleId,theme:themeMode}));}catch{}}
function pickIndex(index){if(index>=0&&index<candList.children.length)notifyHost({action:'pick',index});}
stylesInfo.forEach(st=>{
  const btn=document.createElement('button');btn.type='button';btn.className='menu-style-btn';btn.id='style-btn-'+st.id;
  const swatch=document.createElement('span');swatch.className='style-swatch';swatch.style.setProperty('--swatch',st.color);swatch.ariaHidden='true';
  btn.append(swatch,document.createTextNode(st.name));btn.onclick=()=>selectStyle(st.id);menuStyles.append(btn);
});
function selectStyle(id){
  if(!stylesInfo.some(s=>s.id===id))return;
  currentStyleId=id;window.updateState({...window.__lastState,style:id});persist();closeMenu();notifyHost({action:'saveStyle',style:id});
}
function selectTheme(mode){
  if(![0,1,2].includes(mode))return;themeMode=mode;
  window.updateState({...window.__lastState,dark:mode===2||(mode===0&&(window.__lastState?.systemDark??media.matches)),theme:mode});
  persist();notifyHost({action:'saveTheme',theme:mode});
}
media.addEventListener('change',()=>{if(!inHost&&themeMode===0)selectTheme(0);});
function openSettings(){closeMenu();notifyHost({action:'openSettings'});}
function openDataFolder(){closeMenu();notifyHost({action:'openDataFolder'});}
function closeMenu(){isMenuOpen=false;webMenu.style.display='none';webMenu.setAttribute('aria-hidden','true');reportSize();}
function openMenu(){isMenuOpen=true;webMenu.style.display='block';webMenu.setAttribute('aria-hidden','false');reportSize();}
window.addEventListener('contextmenu',e=>{e.preventDefault();isMenuOpen?closeMenu():openMenu();});
window.addEventListener('click',e=>{if(isMenuOpen&&!webMenu.contains(e.target))closeMenu();});
window.addEventListener('keydown',e=>{if(e.key==='Escape'&&isMenuOpen){closeMenu();e.preventDefault();}});
function moveHighlight(){
  const act=candList.querySelector('.active');
  if(!act||!candBox.classList.contains('use-hl')){hl.style.opacity='0';return;}
  let x=act.offsetLeft,y=act.offsetTop,p=act.offsetParent;
  while(p&&p!==candBox){x+=p.offsetLeft;y+=p.offsetTop;p=p.offsetParent;}
  Object.assign(hl.style,{opacity:'1',transform:`translate(${x}px, ${y}px)`,width:act.offsetWidth+'px',height:act.offsetHeight+'px'});
}
function reportSize(force=false){
  const r=stage.getBoundingClientRect();
  const width=Math.max(120,Math.min(1390,Math.ceil(r.width))),height=Math.max(40,Math.min(590,Math.ceil(r.height)));
  const key=width+','+height;if(!force&&key===lastSize)return;lastSize=key;notifyHost({action:'resize',width,height});
}
new ResizeObserver(()=>{moveHighlight();reportSize();}).observe(stage);
document.fonts?.ready.then(()=>{moveHighlight();reportSize();});
window.updateState=function(input={}){
  const state=input&&typeof input==='object'?{...input}:{};
  if ([4,9,10,11].includes(state.style ?? currentStyleId)) {
    if (!originalGenerativeActive) candList.replaceChildren();
    originalGenerativeActive = true;
    candBox.hidden = false;
    updateOriginalGenerativeState(state);
    document.body.classList.add('original-generative');
    renderedState = null;
    moveHighlight();
    reportSize(true);
    return;
  }
  originalGenerativeActive = false;
  const items=Array.isArray(state.items)?state.items.slice(0,9).map(String):[];
  const cur=Math.min(Math.max(0,Math.trunc(Number(state.cur)||0)),Math.max(0,items.length-1));
  const st=stylesInfo.find(s=>s.id===state.style)||stylesInfo.find(s=>s.id===currentStyleId);
  currentStyleId=st.id;
  const fs=Math.min(24,Math.max(12,Number(state.fontSize)||14));
  document.documentElement.style.setProperty('--cand-font-size',fs+'px');
  document.documentElement.style.setProperty('--cand-idx-size',Math.max(10,fs-3)+'px');
  document.body.className=state.dark?'dark-theme':'light-theme';
  candBox.className='cand-box '+st.cls+(st.hl?' use-hl':'');candBox.hidden=items.length===0;
  candBox.setAttribute('aria-label','候选词');candList.setAttribute('role','group');
  const prev=renderedState;
  if(!prev||JSON.stringify(prev.items)!==JSON.stringify(items)||!!prev.noIndex!==!!state.noIndex||prev.style!==st.id){
    candList.replaceChildren(...items.map((item,index)=>{
      const el=document.createElement('button');el.type='button';el.className='cand-item';el.onclick=()=>pickIndex(index);
      el.setAttribute('aria-label',`${index+1} ${item}`);
      if(!state.noIndex){const num=document.createElement('span');num.className='cand-idx';num.textContent=st.id===8?`[${index+1}]`:`${index+1}.`;el.append(num);}
      const txt=document.createElement('span');txt.className='cand-text';txt.textContent=item;txt.dataset.t=item;el.append(txt);return el;
    }));
  }
  [...candList.children].forEach((el,i)=>{el.classList.toggle('active',i===cur);el.setAttribute('aria-pressed',String(i===cur));});
  const pages=Math.max(1,Math.trunc(Number(state.pages)||1));
  const page=Math.max(0,Math.min(pages-1,Math.trunc(Number(state.page)||0)));
  candPager.textContent=pages>1?`${page+1} / ${pages}`:'';candPager.style.display=pages>1?'block':'none';
  candPager.setAttribute('aria-label',`第 ${page+1} 页，共 ${pages} 页`);
  if([0,1,2].includes(state.theme))themeMode=state.theme;
  document.querySelectorAll('.menu-style-btn').forEach(b=>{const selected=b.id==='style-btn-'+st.id;b.classList.toggle('selected',selected);b.setAttribute('aria-pressed',String(selected));});
  document.querySelectorAll('.t-btn').forEach((b,i)=>{b.classList.toggle('selected',i===themeMode);b.setAttribute('aria-pressed',String(i===themeMode));});
  window.__lastState={...state,items,cur,style:st.id,page,pages};renderedState=window.__lastState;moveHighlight();reportSize(true);
};
// Keep the documented legacy preview API usable.
window.updateCandidates=data=>window.updateState({...window.__lastState,items:data.candidates,cur:data.highlight,comp:data.pinyin});
let saved={};if(!inHost)try{saved=JSON.parse(localStorage.getItem('mmfree-appearance')||'{}');}catch{}
themeMode=[0,1,2].includes(saved.theme)?saved.theme:0;
window.updateState({items:[],style:saved.style??0,theme:themeMode,dark:themeMode===2||(themeMode===0&&media.matches)});

(()=>{'use strict';
const menu=document.getElementById('web-menu');if(!menu)return;
const assets=window.IMEPresetThumbnails||{},presets=window.IMEPresets||[];
menu.replaceChildren();menu.setAttribute('aria-label','预设与设置');

const head=document.createElement('div');head.className='preset-menu-header';
head.innerHTML=
  '<div><h2>选择预设</h2><p class="preset-current"></p></div>'+
  '<div class="preset-header-actions">'+
    '<div class="preset-theme-seg" role="group" aria-label="界面主题切换">'+
      '<button class="preset-theme-btn" type="button" data-theme-val="0" title="A · 极光玉白（浅）">玉白</button>'+
      '<button class="preset-theme-btn" type="button" data-theme-val="1" title="B · 极光静曜（深）">静曜</button>'+
    '</div>'+
    '<button class="preset-close" type="button" aria-label="关闭预设面板"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M6 6l12 12M18 6L6 18"/></svg></button>'+
  '</div>';
const themeButtons=[...head.querySelectorAll('.preset-theme-btn')];
for(const tb of themeButtons){
  const val=Number(tb.dataset.themeVal);
  const pickTheme=()=>{window.setUITheme?.(val,true);sync()};
  tb.onpointerdown=e=>{if(e.button!==0)return;e.preventDefault();pickTheme()};
  tb.onclick=e=>{if(e.detail===0)pickTheme()};
}
head.querySelector('.preset-close').onclick=()=>window.closeMenu();
menu.append(head);

const grid=document.createElement('div');grid.className='preset-picker';grid.setAttribute('role','group');grid.setAttribute('aria-label','可视化预设');
const buttons=new Map();
for(const p of presets){
  const button=document.createElement('button');button.type='button';button.className='preset-tile';button.dataset.preset=p.id;button.setAttribute('aria-label',p.name);
  const thumb=document.createElement('span');thumb.className='preset-thumbnail';
  const img=document.createElement('img');img.src=assets[p.id]||'';img.alt='';img.draggable=false;thumb.append(img);
  const caption=document.createElement('span');caption.className='preset-caption';
  const name=document.createElement('span');name.className='preset-name';name.textContent=p.name;
  const badges=document.createElement('span');badges.className='preset-badges';
  if(p.id===35){const def=document.createElement('span');def.className='preset-default-pill';def.textContent='默认';badges.append(def)}
  const tag=document.createElement('span');tag.className='preset-selected';tag.textContent='使用中';badges.append(tag);
  caption.append(name,badges);button.append(thumb,caption);
  const pick=()=>{window.selectStyle(p.id);sync()};
  button.onpointerdown=e=>{if(e.button!==0)return;e.preventDefault();pick()};
  button.onclick=e=>{if(e.detail===0)pick()};
  buttons.set(p.id,button);grid.append(button);
}
menu.append(grid);

const memory=document.createElement('div');memory.className='preset-memory';
const undo=document.createElement('button');undo.type='button';undo.textContent='撤销上次学习';undo.title='只撤回最近确认产生的个人记忆，不删除已输入的文字';
const status=document.createElement('p');status.className='preset-memory-status';status.setAttribute('role','status');
let pendingUndo=null;
undo.onclick=()=>{
  const snapshot=window.getIMERenderedUndo?.();if(!snapshot?.available||undo.disabled)return;
  pendingUndo={...snapshot};undo.disabled=true;status.textContent='正在撤销学习…';
  window.notifyHost({action:'undoLearning',undoToken:snapshot.token});
};
memory.append(undo,status);menu.append(memory);

const foot=document.createElement('div');foot.className='preset-menu-footer';
for(const [name,action]of [['设置中心',()=>window.openSettings()],['词条记忆',()=>window.notifyHost({action:'openMemoryManager'})],['数据目录',()=>window.openDataFolder()]]){
  const b=document.createElement('button');b.type='button';b.textContent=name;b.onclick=action;foot.append(b);
}
menu.append(foot);

function sync(){
  const receipt=window.getIMERenderedUndo?.()||{};
  if(pendingUndo&&(!receipt.available||receipt.token!==pendingUndo.token||(receipt.revision!==pendingUndo.revision&&receipt.result)))pendingUndo=null;
  undo.disabled=!receipt.available||!!pendingUndo;
  const messages={undone:'已撤销本次学习，文字保持原样。',expired:'该次学习已过期或已被清理。',private:'当前输入范围不适合管理学习。',retry:'记忆正在更新，请稍后重试。',partial:'仅部分学习记录仍可撤回。'};
  status.textContent=pendingUndo?'正在撤销学习…':messages[receipt.result]||(receipt.available?'只撤回上次确认产生的记忆。':'确认词条后，下次输入时可在这里撤销学习。');
  const cfg=window.getIMEConfig();
  const id=cfg.style;
  const uiTheme=cfg.uiTheme===1?1:0;
  menu.dataset.uiTheme=uiTheme===1?'dark':'light';
  for(const tb of themeButtons)tb.setAttribute('aria-pressed',String(Number(tb.dataset.themeVal)===uiTheme));
  for(const [key,b]of buttons)b.setAttribute('aria-pressed',String(key===id));
  head.querySelector('p').textContent='当前：'+(presets.find(p=>p.id===id)?.name||'');
  const width=Math.min(520,Math.max(260,screen.availWidth-64));
  menu.style.setProperty('--preset-menu-width',width+'px');
  menu.style.setProperty('--preset-list-height',Math.max(110,Math.min(398,screen.availHeight-document.querySelector('.ime-wrapper').offsetHeight-2*(24+(parseFloat(getComputedStyle(document.querySelector('.ime-wrapper')).marginLeft)||0))-272))+'px');
  window.refreshIMESize?.();
}

window.refreshPresetMenu=sync;
const oldOpen=window.openMenu;window.openMenu=()=>{sync();oldOpen();requestAnimationFrame(()=>window.refreshIMESize?.())};
const oldUpdate=window.updateState;window.updateState=data=>{const result=oldUpdate(data);sync();return result};
menu.addEventListener('keydown',e=>{
  if([' ','Enter'].includes(e.key))e.stopPropagation();
  if(e.key==='Escape'){e.preventDefault();e.stopPropagation();window.closeMenu()}
  const tile=e.target.closest('.preset-tile');
  if(tile&&['ArrowLeft','ArrowRight','ArrowUp','ArrowDown'].includes(e.key)){
    e.preventDefault();e.stopPropagation();
    const list=[...buttons.values()],i=list.indexOf(tile),delta={ArrowLeft:-1,ArrowRight:1,ArrowUp:-2,ArrowDown:2}[e.key];
    list[Math.max(0,Math.min(list.length-1,i+delta))].focus();
  }
});
new ResizeObserver(()=>{if(menu.style.display==='block')sync()}).observe(document.querySelector('.ime-wrapper'));
sync();
})();

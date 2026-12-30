// User-approved Glass Surface material + spring/press/page motion. No ambient float.
(()=>{'use strict';
const card=document.querySelector('.ime-card'),list=document.querySelector('.cand-list'),wrapper=card?.parentElement;if(!card||!list||!wrapper)return;
const reduced=matchMedia('(prefers-reduced-motion:reduce)'),host=window.chrome?.webview;
const surface=document.createElement('div'),fill=document.createElement('div');surface.className='glass-optic-surface';fill.className='glass-optic-fill';surface.hidden=fill.hidden=true;wrapper.style.position='relative';card.before(surface);card.before(fill);
const materials=[makeReferenceGlass(surface),makeReferenceGlass(fill)];
let pending=0,frame=0,previous=null,lastPage=null,pageMotion=null,pressure=null,surfacePress=null,visible=!host,intersecting=true,capture=false,batteryMode=false,px=0,py=0,vx=0,vy=0,tx=0,ty=0,lastTime=0,started=0,filterUpdates=0;
function post(data){host?.postMessage(data)}
function enabled(){return Number(window.getIMEConfig?.().style)===27&&!card.hidden&&!!list.querySelector('.cand-item.active')}
function running(){return enabled()&&visible&&intersecting&&!document.hidden}
function position(){fill.style.transform=`translate3d(${px}px,${py}px,0)`}
function stop(){cancelAnimationFrame(frame);frame=0;lastTime=0;vx=vy=0;pageMotion?.cancel();pressure?.cancel();surfacePress?.cancel()}
function tick(now){frame=0;if(!running()){stop();return}const dt=Math.min((now-(lastTime||now-16))/1000,.032);lastTime=now;const next=advanceGlassSpring([px,py],[vx,vy],[tx,ty],dt);[px,py]=next.position;[vx,vy]=next.velocity;position();if((Math.hypot(px-tx,py-ty)<.035&&Math.hypot(vx,vy)<.7)||now-started>420){px=tx;py=ty;position();vx=vy=0;lastTime=0}else frame=requestAnimationFrame(tick)}
function lifecycle(){const active=running()&&!window.__glassRenderFailed;if(capture!==active){capture=active;if(active||!window.IMELegacyRedesign?.wantsGlassCapture?.())post({action:'glassCapture',enabled:active})}if(!active)stop();window.dispatchEvent(new Event('ime-glass-render-state'))}
function relative(item,parent){let x=0,y=0,node=item;while(node&&node!==parent){x+=node.offsetLeft;y+=node.offsetTop;node=node.offsetParent}return[x,y]}
function sync(){
 pending=0;const active=enabled();surface.hidden=fill.hidden=!active;card.toggleAttribute('data-glass-surface',active);
 if(!active){stop();previous=null;lastPage=null;lifecycle();return}
 const selected=list.querySelector('.cand-item.active'),items=[...list.querySelectorAll('.cand-item')];
 const [cx,cy]=relative(card,wrapper),[x,y]=relative(selected,card),rawW=selected.offsetWidth,h=selected.offsetHeight;
 const vertical=card.classList.contains('clip-panel')||card.classList.contains('narrow-vertical');
 const w=vertical?Math.min(rawW,Math.max(40,card.clientWidth-20)):rawW;
 const radius=vertical?16:Math.min(card.clientHeight/2,items.length&&new Set(items.map(i=>i.offsetTop)).size>1?(items[0].offsetHeight+8)/2:card.clientHeight/2);
 card.style.setProperty('--glass-radius',radius+'px');
 Object.assign(surface.style,{left:cx+'px',top:cy+'px',width:card.clientWidth+'px',height:card.clientHeight+'px',borderRadius:radius+'px'});
 Object.assign(fill.style,{width:w+'px',height:h+'px',borderRadius:(h/2)+'px'});
 tx=cx+x;ty=cy+y;const state=window.getIMEState(),newPage=lastPage!==null&&state.page!==lastPage;
 if(!previous||newPage||reduced.matches||state.motion===false||!running()){cancelAnimationFrame(frame);frame=0;px=tx;py=ty;vx=vy=0;position()}else if(Math.abs(px-tx)>.035||Math.abs(py-ty)>.035){started=performance.now();if(!frame){lastTime=0;frame=requestAnimationFrame(tick)}}
 if(newPage){pageMotion?.cancel();if(!reduced.matches&&state.motion!==false)pageMotion=list.animate([{transform:`translate3d(${Math.sign(state.page-lastPage)*12}px,0,0)`,opacity:.65},{transform:'translate3d(0,0,0)',opacity:1}],{duration:120,easing:'cubic-bezier(.16,1,.3,1)'})}
 previous={x:tx,y:ty,w,h};lastPage=state.page;materials.forEach(m=>m.update());filterUpdates++;lifecycle();
}
function schedule(){if(!pending)pending=requestAnimationFrame(sync)}
function press(){if(!running()||reduced.matches||window.getIMEState()?.motion===false)return;pressure?.cancel();surfacePress?.cancel();pressure=fill.animate([{scale:'1 1'},{scale:'.987 .976',offset:.25},{scale:'1.004 1.008',offset:.68},{scale:'1 1'}],{duration:300,easing:'cubic-bezier(.22,.7,.2,1)'});surfacePress=surface.animate([{scale:'1'},{scale:'.999 .992',offset:.3},{scale:'1'}],{duration:300,easing:'cubic-bezier(.22,.7,.2,1)'})}
card.addEventListener('pointerover',event=>{if(!enabled())return;const item=event.target.closest('.cand-item');if(!item||item.contains(event.relatedTarget))return;event.stopImmediatePropagation();const index=[...list.querySelectorAll('.cand-item')].indexOf(item);if(index!==window.getIMEState().activeIndex)window.updateState({cur:index})},true);
card.addEventListener('pointermove',event=>{if(!running()||reduced.matches)return;const item=event.target.closest('.cand-item.active');if(!item)return;const r=item.getBoundingClientRect(),[cx,cy]=relative(card,wrapper),[x,y]=relative(item,card);tx=cx+x+Math.max(-1.6,Math.min(1.6,(event.clientX-r.left-r.width/2)*.065));ty=cy+y+Math.max(-.8,Math.min(.8,(event.clientY-r.top-r.height/2)*.06));started=performance.now();if(!frame)frame=requestAnimationFrame(tick)},true);
card.addEventListener('pointerleave',schedule);card.addEventListener('pointerdown',press,true);
new MutationObserver(schedule).observe(list,{subtree:true,childList:true,attributes:true,attributeFilter:['class']});new MutationObserver(schedule).observe(card,{attributes:true,attributeFilter:['class','hidden','data-look']});new ResizeObserver(schedule).observe(card);new IntersectionObserver(entries=>{intersecting=entries[0].isIntersecting;lifecycle()}).observe(card);
document.addEventListener('visibilitychange',lifecycle);window.addEventListener('ime-host-visibility',event=>{visible=typeof event.detail==='boolean'?event.detail:event.detail?.visible!==false;lifecycle();schedule()});window.addEventListener('pagehide',()=>{visible=false;lifecycle()});reduced.addEventListener('change',()=>{stop();schedule()});
function applyLuma(luma){if(typeof luma!=='number'||!Number.isFinite(luma))return;if(luma>=62)card.classList.add('glass-dark-text');else if(luma<=54)card.classList.remove('glass-dark-text');}
host?.addEventListener('message',async event=>{
  if(event.data?.type==='glass-power'){batteryMode=!!event.data.battery;if(batteryMode){window.IMEGlassDesktopSource=null;}window.dispatchEvent(new Event('ime-glass-render-state'));return;}
  if(event.data?.type!=='desktop-frame')return;
  if(!enabled())return;
  applyLuma(event.data.luma);
  try{if(!running()||batteryMode)return;const image=new Image();image.src=event.data.url;await image.decode();if(running()&&!batteryMode){window.IMEGlassDesktopSource=image;window.dispatchEvent(new Event('ime-glass-source'))}}catch(error){console.warn('Glass backdrop decode failed',error)}finally{post({action:'glassFrameReady'})}
});
window.IMEGlassSurface={commit:press,setBackdropLuma:applyLuma,setBatteryMode:v=>{batteryMode=!!v;if(batteryMode)window.IMEGlassDesktopSource=null;window.dispatchEvent(new Event('ime-glass-render-state'))},diagnostics:()=>({active:enabled(),capture:capture&&!batteryMode,batteryMode,darkText:card.classList.contains('glass-dark-text'),filterUpdates,rect:previous,animations:(frame?1:0)+[pressure,surfacePress,pageMotion].filter(a=>a?.playState==='running').length})};
document.fonts.ready.then(schedule);schedule();
})();

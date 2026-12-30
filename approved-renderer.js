(()=>{'use strict';
const original=window.updateState,params=new URLSearchParams(location.search),baseline=params.has('baseline');
const card=document.getElementById('cand-box'),list=document.getElementById('cand-list'),stage=document.getElementById('stage'),oldHL=document.getElementById('hl');
stage.classList.add('ime-container');card.classList.add('ime-card');const wrapper=document.createElement('div');wrapper.className='ime-wrapper';card.before(wrapper);wrapper.append(card);
const pill=document.createElement('div');pill.className='lab-pill active-pill';card.append(pill);const fx=document.createElement('div');fx.className='lab-fx';card.prepend(fx);
const surface=document.createElement('div');surface.className='lab-pill-surface';surface.style.cssText='position:absolute;inset:0;border-radius:inherit;pointer-events:none';pill.append(surface);
const svg=document.createElementNS('http://www.w3.org/2000/svg','svg');svg.setAttribute('width','0');svg.setAttribute('height','0');svg.style.position='absolute';svg.innerHTML='<defs><filter id="lab-goo" x="-40%" y="-100%" width="180%" height="300%" color-interpolation-filters="sRGB"><feGaussianBlur in="SourceGraphic" stdDeviation="7" result="blur"/><feColorMatrix in="blur" mode="matrix" values="1 0 0 0 0 0 1 0 0 0 0 0 1 0 0 0 0 0 18 -7"/></filter></defs>';stage.append(svg);
let state={preedit:'',candidates:[],activeIndex:0,theme:'dark',legacy:0,look:'holo',styleId:-1,slide:'native',dynamic:'native',pageFx:'none',page:0,pages:3,motion:true,fontSize:14,clipboard:false,clipboardEmpty:false,narrowVertical:false},pending=0,pendingTimer=0,pendingPrev=null,hostVisible=true,workAreaMaxWidth=0,position=null,fxKey='',scramble=0,animations=[],lastSize='',lastRender=0;
const reduced=matchMedia('(prefers-reduced-motion: reduce)');
let renders=0,interrupts=0,resizeMessages=0;
let undoRevision=0,renderedRoute={},renderedUndo={available:false,token:0,result:''};
window.getIMERenderRoute=()=>({...renderedRoute});
window.getIMERenderedUndo=()=>({...renderedUndo});
function stop(){if(pendingTimer){clearTimeout(pendingTimer);pendingTimer=0;}window.IMEAcid?.stop();if(!pill.hidden&&position){const t=getComputedStyle(pill).transform;if(t&&t!=='none'){const m=new DOMMatrixReadOnly(t);position={x:m.m41,y:m.m42,w:pill.offsetWidth*Math.abs(m.m11),h:pill.offsetHeight}}}animations.forEach(a=>a.cancel());animations=[];if(scramble)cancelAnimationFrame(scramble);scramble=0;list.querySelectorAll('.cand-idx[data-final]').forEach(n=>n.textContent=n.dataset.final);window.anime?.remove([pill,...list.querySelectorAll('.cand-item')]);interrupts++;}
function play(el,frames,options){if(!state.motion||reduced.matches)return;const a=el.animate(frames,{fill:'none',...options});animations.push(a);a.finished.catch(()=>{});return a;}
function post(message){if(['pick','pageRequested','undoLearning'].includes(message.action))message={...message,...renderedRoute};window.chrome?.webview?.postMessage(message);window.dispatchEvent(new CustomEvent('ime-message',{detail:message}));if(parent!==window)parent.postMessage({type:'ime-lab-event',data:message},location.origin);}
function size(){
if(pending)return;
const r={width:wrapper.offsetWidth,height:wrapper.offsetHeight},visible=state.candidates.length>0,css=getComputedStyle(wrapper),gutter=parseFloat(css.marginLeft)||0,pad=24+gutter;
const styleId=Number.isInteger(Number(state.styleId))&&Number(state.styleId)>=0?Number(state.styleId):(Number.isInteger(Number(window.__lastState?.style))?Number(window.__lastState.style):-1);
const data={action:'resize',...renderedRoute,style:styleId,width:visible?Math.ceil(r.width+pad*2):1,height:visible?Math.ceil(r.height+pad*2):1,contentWidth:Math.ceil(r.width),contentHeight:Math.ceil(r.height),padding:pad,safeArea:24,previewGutter:document.documentElement.dataset.hostSample?0:gutter,contentOffsetX:pad,contentOffsetY:pad,units:'css-px',visible};
let left=pad,top=pad,right=pad+r.width,bottom=pad+r.height;
const menu=document.getElementById('web-menu');
if(menu&&getComputedStyle(menu).display!=='none'){
const m=menu.getBoundingClientRect();
data.width=Math.max(data.width,Math.ceil(m.right+24));data.height=Math.max(data.height,Math.ceil(m.bottom+24));data.visible=true;
left=visible?Math.min(left,m.left):m.left;top=visible?Math.min(top,m.top):m.top;
right=visible?Math.max(right,m.right):m.right;bottom=visible?Math.max(bottom,m.bottom):m.bottom;
}
// Alignment still uses the candidate offset. Edge fitting uses the entire
// visible union, which is asymmetric while the settings menu is expanded.
Object.assign(data,{visibleLeft:Math.floor(left),visibleTop:Math.floor(top),visibleRight:Math.ceil(right),visibleBottom:Math.ceil(bottom)});
const key=JSON.stringify(data);if(key!==lastSize){lastSize=key;resizeMessages++;post(data);}
}
window.refreshIMESize=size;
// Physical work-area pixels have already been divided by monitor DPI in the host.
// Do not constrain layout to innerWidth: it is our own previously measured HWND.
function applyCardMaxWidth(){const narrow=card.classList.contains('narrow-vertical');if(narrow){const cap=workAreaMaxWidth>0?Math.min(240,workAreaMaxWidth):240;card.style.setProperty('max-width',cap+'px','important');wrapper.style.maxWidth=cap+'px';}else if(workAreaMaxWidth>0){card.style.setProperty('max-width',workAreaMaxWidth+'px','important');wrapper.style.maxWidth=workAreaMaxWidth+'px';}else{card.style.removeProperty('max-width');wrapper.style.maxWidth='';}}
window.setIMEWorkArea=(width,height)=>{width=Number(width);height=Number(height);if(!Number.isFinite(width)||!Number.isFinite(height)||width<240||height<160)return false;const gutter=parseFloat(getComputedStyle(wrapper).marginLeft)||0;workAreaMaxWidth=Math.max(120,Math.floor(width-2*(24+gutter)-16));applyCardMaxWidth();document.getElementById('stage').style.setProperty('max-width','none','important');window.requestAnimationFrame(()=>{place(false);syncGeometry();size()});return true};
window.setIMENarrowVertical=flag=>window.updateIME({narrowVertical:!!flag});
function syncGeometry(){if(baseline)return;const canAnimate=state.motion&&!reduced.matches&&!document.hidden&&hostVisible;const look=state.look||'';const engines=[[look==='micro-slats',()=>window.IMEMicroSlats?.sync(card,state,canAnimate)],[look==='dot-field',()=>window.IMEDotField?.sync(card,state,canAnimate)],[look.startsWith('mf-'),()=>window.IMEMicroField?.sync(card,state,canAnimate)],[look.startsWith('lr-'),()=>window.IMELegacyRedesign?.sync(card,state,canAnimate)],[look==='ds-ether',()=>window.IMEHeliosEther?.sync(card,state,canAnimate)],[look==='acid',()=>window.IMEAcid?.sync(card,state,canAnimate)],[['m15','m16'].includes(state.dynamic),()=>window.IMEContour?.sync(card,fx,state.dynamic,canAnimate)]];for(const [active,run] of engines)if(!active)run();for(const [active,run] of engines)if(active)run();}
new ResizeObserver(()=>{size();if(!pending&&!baseline){place(false);syncGeometry()}}).observe(wrapper);
function place(animate){const active=list.querySelector('.active');pill.dataset.slide=state.slide;if(!active||(state.slide==='native'&&state.dynamic!=='m11')||baseline){pill.hidden=true;return}pill.hidden=false;
// Sample the original material, including distinctive borders and hard shadows.
document.body.classList.remove('lab-slide');const computed=getComputedStyle(active),base=getComputedStyle(card),orig=getComputedStyle(oldHL);
const shared=card.classList.contains('use-hl');pill.style.background=shared?base.getPropertyValue('--hbg'):computed.background;
pill.style.border=shared?'none':computed.border;pill.style.borderRadius=base.getPropertyValue('--hr');pill.style.boxShadow=shared?base.getPropertyValue('--hsh'):computed.boxShadow;
document.body.classList.add('lab-slide');
surface.style.background=state.dynamic==='m11'?pill.style.background:'transparent';surface.style.border=state.dynamic==='m11'?pill.style.border:'none';surface.style.boxShadow=state.dynamic==='m11'?pill.style.boxShadow:'none';if(state.dynamic==='m11'){pill.style.background='transparent';pill.style.border='none';pill.style.boxShadow='none'}
let x=active.offsetLeft,y=active.offsetTop,p=active.offsetParent;while(p&&p!==card){x+=p.offsetLeft;y+=p.offsetTop;p=p.offsetParent}
const prev=position||{x,y,w:active.offsetWidth,h:active.offsetHeight},next={x,y,w:active.offsetWidth,h:active.offsetHeight};position=next;
Object.assign(pill.style,{width:next.w+'px',height:next.h+'px',transform:`translate3d(${x}px,${y}px,0)`});
if(state.look==='dot-field'||state.look.startsWith('mf-')||state.look.startsWith('lr-'))return;
if(!animate||!state.motion||reduced.matches||state.slide==='none')return;
if(state.look==='acid'){play(pill,[{transform:`translate3d(${prev.x}px,${prev.y}px,0)`},{transform:`translate3d(${x}px,${y}px,0)`}],{duration:140,easing:state.slide==='step'?'steps(6,end)':'cubic-bezier(.16,1,.3,1)'});return;}
const from=`translate3d(${prev.x}px,${prev.y}px,0) scaleX(${prev.w/Math.max(1,next.w)})`,to=`translate3d(${x}px,${y}px,0)`;
if(state.slide==='spring'&&window.anime){window.anime.remove(pill);pill.style.transform=`translateX(${prev.x}px) translateY(${prev.y}px) scaleX(${prev.w/next.w})`;window.anime({targets:pill,translateX:[prev.x,x],translateY:[prev.y,y],scaleX:[prev.w/next.w,1],duration:140,easing:()=>window.anime.easing('spring(1, 90, 13, 0)',1400)});return}
let frames=[{transform:from},{transform:to}],duration=140,easing='cubic-bezier(.16,1,.3,1)';
if(state.slide==='stretch'){frames=[{transform:from},{transform:`translate3d(${(prev.x+x)/2}px,${(prev.y+y)/2}px,0) scaleX(${1+Math.min(.35,Math.abs(x-prev.x)/400)})`,offset:.48},{transform:to}];duration=140}
if(state.slide==='magnetic'){frames=[{transform:from},{transform:`translate3d(${x+2}px,${y+2}px,0) scale(.985)`,offset:.65},{transform:to}];duration=140}
if(state.slide==='glare-sweep'){surface.getAnimations({subtree:true}).forEach(a=>a.cancel());surface.animate([{opacity:.6},{opacity:1}],{duration:110});}
if(state.slide==='inertia'){frames=[{transform:from},{transform:`translate3d(${x+Math.sign(x-prev.x)*5}px,${y+Math.sign(y-prev.y)*4}px,0)`,offset:.74},{transform:to}];duration=140}
if(state.slide==='step'){duration=120;easing='steps(6,end)'}play(pill,frames,{duration,easing});
}
function buildFX(){const key=state.dynamic+':'+state.look;if(key===fxKey)return;fxKey=key;fx.replaceChildren();fx.classList.remove('contour-fx');delete fx.dataset.contourSignature;delete fx.dataset.contourKind;delete fx.dataset.contourD;fx.dataset.mode=state.dynamic;
const counts={m02:2,m04:2,'m04-r2':2,m06:1,m08:1,m09:3,m10:14,m12:2,m13:1,m15:0,m16:0};const count=counts[state.dynamic]??(state.dynamic==='sparkles'?12:['beams','aurora'].includes(state.dynamic)?3:['scan','ripple'].includes(state.dynamic)?1:0);
for(let i=0;i<count;i++){const dot=document.createElement('i');if(state.dynamic==='sparkles'){dot.style.left=(7+i*7.6)%95+'%';dot.style.top=18+(i*31)%70+'%';dot.style.animationDelay=-i*.37+'s'}if(state.dynamic==='ripple')dot.className='lab-ripple';fx.append(dot)}
}
function feedback(){window.IMEAcid?.press();const item=list.querySelector('.active');if(!item||!state.motion||reduced.matches)return;
if(['magnetic','m01'].includes(state.dynamic))play(item,[{transform:'translate3d(0,0,0) scale(1)'},{transform:'translate3d(2px,2px,0) scale(.985)',offset:.23},{transform:'translate3d(-.5px,-.5px,0) scale(1.008)',offset:.66},{transform:'none'}],{duration:140,easing:'cubic-bezier(.2,.8,.2,1)'});
const r=item.getBoundingClientRect(),b=card.getBoundingClientRect(),x=r.left-b.left,y=r.top-b.top;
if(state.dynamic==='m09')fx.querySelectorAll('i').forEach((el,i)=>{el.style.top=(10+i*13)+'px';play(el,[{opacity:0,transform:'translateX(0)'},{opacity:.55,transform:`translateX(${i%2?-10:9}px)`,offset:.4},{opacity:0,transform:'translateX(0)'}],{duration:120,easing:'steps(3,end)'})});
if(state.dynamic==='m10')fx.querySelectorAll('i').forEach((el,i)=>{el.style.left=x+((i*17)%Math.max(1,r.width))+'px';el.style.top=y+(i%2?r.height-3:0)+'px';play(el,[{opacity:0,transform:'translate(0,0)'},{opacity:.6,transform:`translate(${(i%3-1)*7}px,${i%2?6:-6}px)`,offset:.4},{opacity:0,transform:'translate(0,0)'}],{duration:140,easing:'steps(4,end)'})});
if(state.dynamic==='m11')play(surface,[{transform:'scale(1,1)'},{transform:'scale(1.065,.88)',offset:.3},{transform:'scale(.99,1.035)',offset:.68},{transform:'scale(1,1)'}],{duration:140,easing:'ease-out'});
if(state.dynamic==='m12')fx.querySelectorAll('i').forEach((el,i)=>{Object.assign(el.style,{left:x+'px',top:y+'px',width:r.width+'px',height:r.height+'px'});play(el,[{opacity:.35-i*.1,transform:`translateX(${-8-i*9}px)`},{opacity:0,transform:`translateX(${-3-i*3}px)`}],{duration:140,easing:'ease-out'})});
if(state.dynamic==='m13'){const ink=fx.firstElementChild;if(ink){ink.style.left=x+r.width/2-40+'px';ink.style.top=y+r.height/2-21+'px';play(ink,[{opacity:.1,transform:'scale(.35,.5)'},{opacity:.65,transform:'scale(1.05,.95)',offset:.6},{opacity:.2,transform:'scale(1.18,1)'}],{duration:140,easing:'ease-out'})}}
if(state.dynamic==='ripple'){const wave=fx.firstElementChild;if(wave){const r=item.getBoundingClientRect(),b=card.getBoundingClientRect();wave.style.left=r.left-b.left+r.width/2-15+'px';wave.style.top=r.top-b.top+r.height/2-15+'px';play(wave,[{transform:'scale(.3)',opacity:.45},{transform:'scale(3)',opacity:0}],{duration:140,easing:'ease-out'})}}
}
function pageMotion(previous){if(!state.motion||reduced.matches||state.pageFx==='none')return;if(state.look==='acid'&&state.pageFx==='foil-orbit'){window.IMEAcid?.page(play);return;}const words=[...list.querySelectorAll('.cand-word')];
if(state.pageFx==='decode'){const nums=[...list.querySelectorAll('.cand-idx')],text=nums.map(n=>n.dataset.final=n.textContent),start=performance.now();const tick=now=>{nums.forEach((n,i)=>n.textContent=now-start<80?'01#$%*'[(i+Math.floor((now-start)/13))%6]:text[i]);if(now-start<80)scramble=requestAnimationFrame(tick);else scramble=0};scramble=requestAnimationFrame(tick);return}
words.forEach((word,i)=>{let frames=[{opacity:0},{opacity:1}],duration=100,delay=0;
if(state.pageFx==='dot-morph'){word.classList.add('trans-dot-morph');frames=[{transform:'scale(.6)',filter:'blur(4px)'},{transform:'scale(1.06)',filter:'blur(0)',offset:.7},{transform:'scale(1)',filter:'blur(0)'}];duration=140;delay=i*40}
if(state.pageFx==='glitch'){frames=[{opacity:.7,transform:'translateX(-2px)'},{opacity:1,transform:'translateX(2px)',offset:.5},{opacity:1,transform:'none'}];duration=65}
if(state.pageFx==='rise'||state.pageFx==='stagger'){frames=[{opacity:.3,transform:'translateY(5px)'},{opacity:1,transform:'none'}];duration=state.pageFx==='stagger'?70:130;delay=state.pageFx==='stagger'?Math.min(i*6,48):0}
if(state.pageFx==='flip'){frames=[{opacity:.35,transform:'perspective(180px) rotateX(-35deg)'},{opacity:1,transform:'perspective(180px) rotateX(0deg)'}];duration=120}
if(state.pageFx==='zoom'){frames=[{opacity:.4,transform:'scale(.96)'},{opacity:1,transform:'scale(1)'}];duration=120}
if(state.pageFx==='horizontal'){frames=[{opacity:.35,transform:`translateX(${state.page>=previous?7:-7}px)`},{opacity:1,transform:'none'}];duration=135}play(word,frames,{duration,delay,easing:'cubic-bezier(.16,1,.3,1)'})});
}
function render(previous){pending=0;pendingPrev=null;if(pendingTimer){clearTimeout(pendingTimer);pendingTimer=0;}const now=performance.now(),prev=previous||{};const isNew=typeof state.legacy!=='number';
const hadDarkText=card.classList.contains('glass-dark-text'),hadIOSLight=card.classList.contains('ios27-on-light'),hadIOSDark=card.classList.contains('ios27-on-dark');
renderedRoute={};for(const key of ['session','hostRoute']){const value=Number(state[key]);if(Number.isInteger(value)&&value>0&&value<=4294967295)renderedRoute[key]=value}
renderedUndo={revision:undoRevision,available:state.undoAvailable===true&&Number.isInteger(state.undoToken)&&state.undoToken>0&&state.undoToken<=4294967295,token:state.undoToken||0,result:state.undoResult||''};
original({items:state.candidates,cur:state.activeIndex,style:isNew?0:state.legacy,dark:state.theme==='dark',fontSize:state.fontSize,noIndex:!!state.noIndex,layoutDir:state.layoutDir,comp:'',pages:1,page:0});
card.hidden=!state.candidates.length;card.classList.add('ime-card');list.classList.add('cand-list');[...list.children].forEach((el,i)=>{el.setAttribute('role','option');el.setAttribute('aria-selected',String(i===state.activeIndex));el.tabIndex=-1;el.querySelector('.cand-text')?.classList.add('cand-word')});
list.setAttribute('role','listbox');card.setAttribute('aria-label','输入法候选词');
if(baseline){document.body.classList.add('lab-baseline');pill.hidden=true;size();return}
document.body.classList.add('lab-composed');document.body.classList.toggle('lab-sleep',document.hidden||!hostVisible);stage.classList.remove('keyhit');list.classList.remove('turn');
if(isNew){card.className='cand-box ime-card lab-new';card.dataset.look=['s29-r3','s29-r4'].includes(state.look)?'s29':state.look;card.classList.toggle('sun-only',state.look==='s29-r3');card.classList.toggle('sun-source',state.look==='s29-r4')}else delete card.dataset.look;
if(hadDarkText&&card.dataset.look==='glass-surface')card.classList.add('glass-dark-text');
if(card.dataset.look==='lr-ios27-glass'){if(hadIOSDark)card.classList.add('ios27-on-dark');else if(hadIOSLight)card.classList.add('ios27-on-light');}
// 在 place()/syncGeometry()/size() 测量之前同步落地剪贴板竖排类、窄缝避让竖排类、角标与混输英文等宽装饰，
// 防止悬停(pointerover)/翻页/上下键触发的 render 抹掉 .clip-panel/.narrow-vertical 或按横排坐标错误定位选框。
card.classList.toggle('clip-panel',!!state.clipboard);
card.classList.toggle('clip-empty',!!(state.clipboard&&state.clipboardEmpty));
card.classList.toggle('narrow-vertical',!!state.narrowVertical&&!state.clipboard);
applyCardMaxWidth();
window.syncIMERound2DOM?.(!!state.clipboard,!!state.clipboardEmpty);
if(card.classList.contains('use-hl')&&oldHL){const act=list.querySelector('.active');if(act){let hx=act.offsetLeft,hy=act.offsetTop,hp=act.offsetParent;while(hp&&hp!==card){hx+=hp.offsetLeft;hy+=hp.offsetTop;hp=hp.offsetParent}Object.assign(oldHL.style,{opacity:'1',transform:`translate(${hx}px, ${hy}px)`,width:act.offsetWidth+'px',height:act.offsetHeight+'px'})}}
document.body.classList.toggle('lab-frozen',state.dynamic!=='native'||!state.motion||reduced.matches);
document.body.classList.toggle('lab-slide',state.slide!=='native'||state.dynamic==='m11');
const nativeEffects=state.dynamic==='native'&&state.motion&&!reduced.matches;fx.style.display=nativeEffects||['none','magnetic'].includes(state.dynamic)?'none':'block';fx.style.animationPlayState=state.motion?'running':'paused';
buildFX();fx.querySelectorAll('i').forEach(el=>el.style.animationPlayState=state.motion&&!reduced.matches?'running':'paused');
const pager=document.getElementById('cand-pager');pager.replaceChildren();pager.hidden=!(state.candidates.length&&state.pages>1);pager.style.display=pager.hidden?'none':'block';
if(!pager.hidden&&state.look==='micro-slats'){for(const [delta,label,glyph,disabled] of [[-1,'上一页','‹',state.page<=0],[1,'下一页','›',state.page>=state.pages-1]]){const button=document.createElement('button');button.type='button';button.className='micro-page-button';button.textContent=glyph;button.setAttribute('aria-label',label);button.disabled=disabled;const request=e=>{e.preventDefault();e.stopImmediatePropagation();if(button.disabled)return;window.IMEMicroSlats?.impulse();post({action:'pageRequested',delta})};button.addEventListener('pointerdown',e=>{if(e.button===0&&e.isPrimary!==false)request(e)});button.addEventListener('click',e=>{e.preventDefault();e.stopImmediatePropagation();if(e.detail===0)request(e)});button.addEventListener('keydown',e=>e.stopPropagation());pager.append(button)}}else if(!pager.hidden)pager.textContent=`${state.page+1} / ${state.pages}`;
if(isNew&&state.slide==='native'&&state.dynamic!=='m11'){pill.hidden=true;document.body.classList.remove('lab-slide')}
const selectionChanged=prev.activeIndex!==state.activeIndex;
const modeChanged=!!prev.clipboard!==!!state.clipboard||!!prev.narrowVertical!==!!state.narrowVertical;
place(selectionChanged&&prev.look===state.look&&!modeChanged);
syncGeometry();
if(selectionChanged){feedback();if(state.look==='micro-slats')window.IMEMicroSlats?.impulse();if(state.look==='ds-ether')window.IMEHeliosEther?.impulse(.78);if(state.look.startsWith('mf-'))window.IMEMicroField?.impulse(.65);if(state.look.startsWith('lr-')){window.IMELegacyRedesign?.onSelect(state.activeIndex);window.IMELegacyRedesign?.impulse(.65);}}if(prev.page!==undefined&&prev.page!==state.page&&now-lastRender>60)pageMotion(prev.page);
if(!prev.candidates?.length&&state.candidates.length&&state.motion&&!reduced.matches)play(wrapper,[{transform:'scale(.97)',opacity:0},{transform:'scale(1)',opacity:1}],{duration:110,easing:'cubic-bezier(.22,1,.36,1)'});
lastRender=now;renders++;window.refreshPresetMenu?.();size();if(selectionChanged)post({action:'activeIndexChanged',index:state.activeIndex});
}
window.updateIME=input=>{try{if(typeof input==='string')input=JSON.parse(input);if(!input||typeof input!=='object')return false;stop();const prev={...state};const nextLook=input.look??state.look;const textMutated=('preedit' in input&&input.preedit!==state.preedit)||Array.isArray(input.candidates)&&JSON.stringify(input.candidates)!==JSON.stringify(state.candidates);if(nextLook==='micro-slats'&&textMutated)window.IMEMicroSlats?.impulse();if(nextLook==='dot-field'&&textMutated)window.IMEDotField?.impulse();if(nextLook==='ds-ether'&&textMutated)window.IMEHeliosEther?.impulse(1.0);if(String(nextLook||'').startsWith('mf-')&&textMutated)window.IMEMicroField?.impulse(1.0);if(String(nextLook||'').startsWith('lr-')&&textMutated)window.IMELegacyRedesign?.impulse(1.0);
if(['undoAvailable','undoToken','undoResult'].some(k=>k in input))undoRevision++;
const allowed=['preedit','theme','look','styleId','slide','dynamic','pageFx','page','pages','motion','legacy','fontSize','activeIndex','noIndex','layoutDir','session','hostRoute','undoAvailable','undoToken','undoResult','clipboard','clipboardEmpty','narrowVertical'];for(const k of allowed)if(k in input)state[k]=input[k];
if(Array.isArray(input.candidates))state.candidates=input.candidates.slice(0,9).map(x=>String(typeof x==='object'?x?.word??x?.text??'':x).slice(0,512));
state.activeIndex=Math.max(0,Math.min(state.candidates.length-1,Math.trunc(Number(state.activeIndex)||0)));state.pages=Math.max(1,Math.min(999,Math.trunc(Number(state.pages)||1)));state.page=Math.max(0,Math.min(state.pages-1,Math.trunc(Number(state.page)||0)));state.fontSize=Math.max(12,Math.min(36,Number(state.fontSize)||14));state.theme=state.theme==='light'?'light':'dark';
if(!pending){pendingPrev=prev;pending=requestAnimationFrame(()=>render(pendingPrev));}if(!pendingTimer){pendingTimer=setTimeout(()=>{if(pending){cancelAnimationFrame(pending);render(pendingPrev);}},32);}return true}catch{return false}};
window.getIMEState=()=>JSON.parse(JSON.stringify(state));window.getIMEDiagnostics=()=>({renders,interrupts,resizeMessages,pending:!!pending,animations:animations.filter(a=>a.playState==='running').length,hasPreeditDOM:!!document.querySelector('.preedit-row,.caret'),baseline});
window.chrome?.webview?.addEventListener('message',event=>window.updateIME(event.data?.data??event.data));
window.addEventListener('message',event=>{if(event.origin===location.origin&&event.data?.type==='ime-lab-update')window.updateIME(event.data.data)});
function commitItem(item){const index=[...list.children].indexOf(item);if(index<0)return;window.updateIME({activeIndex:index});window.IMEGlassSurface?.commit();window.IMEMicroSlats?.commit();window.IMEDotField?.commit();window.IMEMicroField?.commit();window.IMELegacyRedesign?.commit();window.IMEHeliosEther?.commit();post({action:'pick',index});feedback()}
card.addEventListener('pointerdown',e=>{if(e.button!==0||e.isPrimary===false)return;const item=e.target.closest('.cand-item');if(!item)return;e.preventDefault();e.stopImmediatePropagation();commitItem(item)},true);card.addEventListener('pointermove',e=>{const r=card.getBoundingClientRect();fx.style.setProperty('--mx',e.clientX-r.left+'px');fx.style.setProperty('--my',e.clientY-r.top+'px');
const item=e.target.closest('.cand-item');if(item&&['magnetic','m01'].includes(state.dynamic)&&state.motion&&!reduced.matches){const b=item.getBoundingClientRect();window.anime?.remove(item);item.style.transform=`translate3d(${Math.max(-2,Math.min(2,(e.clientX-b.left-b.width/2)*.08))}px,${Math.max(-1.5,Math.min(1.5,(e.clientY-b.top-b.height/2)*.1))}px,0)`}});
card.addEventListener('pointerout',e=>{const item=e.target.closest('.cand-item');if(item)item.style.transform=''});
card.addEventListener('pointerover',e=>{const item=e.target.closest('.cand-item');if(item&&!item.contains(e.relatedTarget)){const index=[...list.children].indexOf(item);if(index!==state.activeIndex)window.updateIME({activeIndex:index})}});
card.addEventListener('click',e=>{const item=e.target.closest('.cand-item');if(!item)return;e.preventDefault();e.stopImmediatePropagation();if(e.detail===0)commitItem(item)},true);
window.addEventListener('keydown',e=>{if(e.ctrlKey||e.altKey||e.metaKey)return;if(['PageUp','PageDown'].includes(e.key)){e.preventDefault();post({action:'pageRequested',delta:e.key==='PageDown'?1:-1});return}if(['ArrowLeft','ArrowRight','Home','End',' ' ,'Enter'].includes(e.key)){e.preventDefault();if(e.key===' '||e.key==='Enter'){if(state.candidates.length){window.IMEGlassSurface?.commit();window.IMEMicroSlats?.commit();window.IMEDotField?.commit();window.IMEMicroField?.commit();window.IMELegacyRedesign?.commit();window.IMEHeliosEther?.commit();post({action:'pick',index:state.activeIndex});feedback()}}else window.updateIME({activeIndex:e.key==='Home'?0:e.key==='End'?state.candidates.length-1:(state.activeIndex+(e.key==='ArrowRight'?1:-1)+state.candidates.length)%state.candidates.length})}});
reduced.addEventListener('change',()=>window.updateIME({}));document.addEventListener('visibilitychange',()=>{document.body.classList.toggle('lab-sleep',document.hidden||!hostVisible);if(document.hidden)stop();syncGeometry()});window.addEventListener('ime-host-visibility',e=>{hostVisible=typeof e.detail==='boolean'?e.detail:e.detail?.visible!==false;document.body.classList.toggle('lab-sleep',document.hidden||!hostVisible);if(!hostVisible)stop();syncGeometry()});window.addEventListener('pagehide',()=>{hostVisible=false;document.body.classList.add('lab-sleep');stop();syncGeometry()});
window.updateIME({});
})();

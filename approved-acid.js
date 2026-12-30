(()=>{'use strict';let background,pressure,card,state,active=false,hostVisible=true,animations=[];
function stop(){animations.forEach(a=>a.cancel());animations=[];pressure?.replaceChildren();}
function sync(el,s,motion){card=el;state=s;active=s.look==='acid'&&s.legacy===null;
 if(!background&&active){background=document.createElement('div');background.className='acid-background';background.ariaHidden='true';background.append(document.createElement('i'));pressure=document.createElement('div');pressure.className='acid-pressure';pressure.ariaHidden='true';card.prepend(background,pressure);}
 if(background){background.hidden=!active;pressure.hidden=!active;const enabled=active&&s.dynamic==='native'&&motion&&hostVisible&&!document.hidden&&s.candidates.length>0;background.dataset.paused=String(!enabled);if(!enabled)stop();}
}
function animate(el,frames,duration){const a=el.animate(frames,{duration,easing:'cubic-bezier(.3,0,.25,1)',fill:'none'});animations.push(a);a.finished.catch(()=>{});return a;}
function press(){if(!active||state.dynamic!=='native'||!state.motion||!hostVisible||matchMedia('(prefers-reduced-motion: reduce)').matches||document.hidden)return;stop();const item=card.querySelector('.cand-item.active');if(!item)return;
 let x=item.offsetLeft,y=item.offsetTop,p=item.offsetParent;while(p&&p!==card){x+=p.offsetLeft;y+=p.offsetTop;p=p.offsetParent}const W=card.offsetWidth,H=card.offsetHeight,cx=x+item.offsetWidth/2,cy=y+item.offsetHeight/2;
 animate(background,[{transform:'translate3d(0,0,0) scale(1)'},{transform:`translate3d(${cx<W/2?10:-10}px,3px,0) scale(1.045,1.11)`,offset:.35},{transform:'translate3d(0,0,0) scale(1)'}],680);
 function add(cls,frames,duration){const el=document.createElement('i');el.className=cls;Object.assign(el.style,{left:(cx-W/2)+'px',top:(cy-H/2)+'px',width:W+'px',height:H+'px'});pressure.append(el);const a=animate(el,frames,duration);a.finished.then(()=>el.remove()).catch(()=>el.remove());}
 add('acid-material-pressure',[{transform:`scale(${item.offsetWidth/W},.65)`,opacity:0},{transform:'scale(.8,1.25)',opacity:.25,offset:.4},{transform:'scale(2.1,2)',opacity:0}],680);
 add('acid-refraction-field',[{transform:`scale(${item.offsetWidth/W},.8)`,opacity:0},{transform:'scale(.9,1.2)',opacity:.5,offset:.4},{transform:'scale(2,1.5)',opacity:0}],720);
}
function page(play){card.querySelectorAll('.cand-word').forEach(word=>play(word,[{opacity:.5,transform:'translateY(3px) rotate(-3deg)'},{opacity:1,transform:'none'}],{duration:110,easing:'cubic-bezier(.16,1,.3,1)'}));}
window.addEventListener('ime-host-visibility',e=>{hostVisible=typeof e.detail==='boolean'?e.detail:e.detail?.visible!==false;if(card&&state)sync(card,state,state.motion&&!matchMedia('(prefers-reduced-motion: reduce)').matches&&!document.hidden);if(!hostVisible)stop();});
window.addEventListener('pagehide',()=>{hostVisible=false;if(background)background.dataset.paused='true';stop();});
window.IMEAcid={sync,stop,press,page};
})();

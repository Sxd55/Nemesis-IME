// Geometry is rebuilt only when the host card's size / outline changes, never every animation frame.
window.IMEContour={
 path(card){const cs=getComputedStyle(card),w=card.clientWidth,h=card.clientHeight,clip=cs.clipPath;const f=n=>Math.round(n*100)/100;
 if(clip.startsWith('polygon(')){
 // Polygon coordinates are x / y, so resolve against the matching axis explicitly.
 const resolved=clip.slice(8,-1).split(/,(?![^()]*\))/).map(pair=>{const v=pair.trim().match(/calc\([^)]*\)|[-.\d]+(?:px|%)?/g)||[];return v.map((s,i)=>{const extent=i?h:w;if(s.startsWith('calc'))return extent+(Number(s.match(/[+-]\s*[\d.]+/)?.[0].replace(/\s/g,''))||0);return s.endsWith('%')?parseFloat(s)*extent/100:parseFloat(s)})});
 const cx=w/2,cy=h/2;return {kind:'polygon',d:resolved.map(([x,y],i)=>(i?'L':'M')+f(x+(cx>x?1.5:-1.5))+' '+f(y+(cy>y?1.5:-1.5))).join(' ')+' Z',w,h,clip};}
 const pad=1.7,r=[cs.borderTopLeftRadius,cs.borderTopRightRadius,cs.borderBottomRightRadius,cs.borderBottomLeftRadius].map(v=>Math.max(0,Math.min(w/2,h/2,parseFloat(v)||0)-pad));const [a,b,c,d]=r,x=pad,y=pad,R=w-pad,B=h-pad;
 const arc=(radius,endX,endY)=>radius?`A ${radius} ${radius} 0 0 1 ${endX} ${endY}`:`L ${endX} ${endY}`;return{kind:'rounded',w,h,r,d:`M ${x+a} ${y} H ${R-b} ${arc(b,R,y+b)} V ${B-c} ${arc(c,R-c,B)} H ${x+d} ${arc(d,x,B-d)} V ${y+a} ${arc(a,x+a,y)} Z`};
 },
 sync(card,fx,mode,running){if(!['m15','m16'].includes(mode))return;const geo=this.path(card),signature=mode+':'+geo.d;let svg=fx.querySelector('svg');if(fx.dataset.contourSignature!==signature){fx.replaceChildren();fx.classList.add('contour-fx');svg=document.createElementNS('http://www.w3.org/2000/svg','svg');svg.setAttribute('viewBox',`0 0 ${geo.w} ${geo.h}`);const path=document.createElementNS(svg.namespaceURI,'path');path.setAttribute('d',geo.d);path.setAttribute('pathLength','1400');path.setAttribute('class',mode==='m15'?'contour-trace':'contour-base');svg.append(path);fx.append(svg);if(mode==='m16'){const spark=document.createElement('span');spark.className='contour-spark';spark.style.offsetPath=`path('${geo.d}')`;fx.append(spark)}fx.dataset.contourSignature=signature;fx.dataset.contourKind=geo.kind;fx.dataset.contourD=geo.d}
 fx.querySelectorAll('.contour-trace,.contour-spark').forEach(el=>el.style.setProperty('animation-play-state',running?'running':'paused','important'));return geo;
 }
};

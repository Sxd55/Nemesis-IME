// Vanilla port of the live React Bits Glass Surface SVG material, MIT.
// Optical dimensions are normalized to the reference's 76px height.
(()=>{
let serial=0;
const ns='http://www.w3.org/2000/svg';
window.makeReferenceGlass=(element,{normalized=true}={})=>{
 const id='exact-glass-'+(++serial),svg=document.createElementNS(ns,'svg');
 svg.setAttribute('class','optic-filter');
 svg.innerHTML=`<defs><filter id="${id}" color-interpolation-filters="sRGB" x="0%" y="0%" width="100%" height="100%"><feImage x="0" y="0" width="100%" height="100%" preserveAspectRatio="none" result="map"/><feDisplacementMap in="SourceGraphic" in2="map" result="dispRed" xChannelSelector="R" yChannelSelector="G"/><feColorMatrix in="dispRed" type="matrix" values="1 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 1 0" result="red"/><feDisplacementMap in="SourceGraphic" in2="map" result="dispGreen" xChannelSelector="R" yChannelSelector="G"/><feColorMatrix in="dispGreen" type="matrix" values="0 0 0 0 0 0 1 0 0 0 0 0 0 0 0 0 0 0 1 0" result="green"/><feDisplacementMap in="SourceGraphic" in2="map" result="dispBlue" xChannelSelector="R" yChannelSelector="G"/><feColorMatrix in="dispBlue" type="matrix" values="0 0 0 0 0 0 0 0 0 0 0 0 1 0 0 0 0 0 1 0" result="blue"/><feBlend in="red" in2="green" mode="screen" result="rg"/><feBlend in="rg" in2="blue" mode="screen" result="output"/><feGaussianBlur in="output"/></filter></defs>`;
 element.prepend(svg);element.style.setProperty('--filter-id',`url(#${id})`);
 let last='';
 function update(){
  const rect=element.getBoundingClientRect(),width=rect.width,height=rect.height;if(!width||!height)return;
  const radius=Math.min(width/2,height/2,parseFloat(getComputedStyle(element).borderTopLeftRadius)),ratio=normalized?height/76:1;
  const key=[width,height,radius,ratio].join(',');if(key===last)return;last=key;
  const edge=Math.min(width,height)*.035,soft=11*ratio;
  const map=`<svg width="${width}" height="${height}" viewBox="0 0 ${width} ${height}" xmlns="http://www.w3.org/2000/svg"><defs><linearGradient id="red" x1="100%" y1="0%" x2="0%" y2="0%"><stop offset="0%" stop-color="#0000"/><stop offset="100%" stop-color="red"/></linearGradient><linearGradient id="blue" x1="0%" y1="0%" x2="0%" y2="100%"><stop offset="0%" stop-color="#0000"/><stop offset="100%" stop-color="blue"/></linearGradient><filter id="soft" filterUnits="userSpaceOnUse" x="0" y="0" width="${width}" height="${height}" color-interpolation-filters="sRGB"><feGaussianBlur stdDeviation="${soft}"/></filter></defs><rect x="0" y="0" width="${width}" height="${height}" fill="black"/><rect x="0" y="0" width="${width}" height="${height}" rx="${radius}" fill="url(#red)"/><rect x="0" y="0" width="${width}" height="${height}" rx="${radius}" fill="url(#blue)" style="mix-blend-mode:difference"/><rect x="${edge}" y="${edge}" width="${width-edge*2}" height="${height-edge*2}" rx="${radius}" fill="hsl(0 0% 50% / 0.93)" filter="url(#soft)"/></svg>`;
  svg.querySelector('feImage').setAttribute('href','data:image/svg+xml,'+encodeURIComponent(map));
  svg.querySelectorAll('feDisplacementMap').forEach((node,index)=>node.setAttribute('scale',(-180+index*10)*ratio));
  svg.querySelector('filter>feGaussianBlur').setAttribute('stdDeviation',.5*ratio);
  const shadow=(x,y,blur,spread,color,inset='')=>`${x*ratio}px ${y*ratio}px ${blur*ratio}px ${spread*ratio}px ${color} ${inset}`;
  element.style.boxShadow=[shadow(0,0,2,1,'rgba(255,255,255,.35)','inset'),shadow(0,0,10,4,'rgba(255,255,255,.15)','inset'),...[4,8,16].map((y,i)=>shadow(0,y,[16,24,56][i],0,'rgba(17,17,26,.05)')),...[4,8,16].map((y,i)=>shadow(0,y,[16,24,56][i],0,'rgba(17,17,26,.05)','inset'))].join(',');
  element.dataset.optics=JSON.stringify({height,ratio,blur:soft,scales:[-180,-170,-160].map(s=>s*ratio),displace:.5*ratio,frost:.1});
 }
 const observer=new ResizeObserver(update);observer.observe(element);update();return{update,dispose:()=>observer.disconnect()};
};
})();

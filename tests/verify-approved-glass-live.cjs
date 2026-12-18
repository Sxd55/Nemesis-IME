// Checks render scheduling and texture lifetime with a stub GPU; not a GPU benchmark.
const fs=require('fs'),vm=require('vm'),assert=require('assert/strict');
let y=100,queue=[],uploads=0,draws=0,origins=[];const events={},elements={};
const gl=new Proxy({getShaderParameter:()=>true,getProgramParameter:()=>true,getAttribLocation:()=>0,getUniformLocation:(_,key)=>key,texImage2D:()=>uploads++,drawArrays:()=>draws++,uniform2f:(key,x,y)=>{if(key==='origin')origins.push([x,y])}},{get:(t,k)=>k in t?t[k]:(/^[A-Z0-9_]+$/.test(k)?1:()=>({}))});
const classList=()=>({set:new Set(),contains(c){return this.set.has(c)},add(c){this.set.add(c)},remove(c){this.set.delete(c)}});
function element(id){return{id,style:{},classList:classList(),append(){},setAttribute(){},addEventListener(){},getContext:type=>type==='2d'?{fillRect(){}}:gl}}
const image={naturalWidth:1000,naturalHeight:500,currentSrc:'data:image/webp;base64,test'};
const stage=element('stage');stage.getBoundingClientRect=()=>({left:0,top:0,width:1000,height:500});stage.querySelector=()=>image;
for(const id of ['surface','lens']){const e=element(id);e.offsetWidth=100;e.offsetHeight=34;e.dataset={optics:JSON.stringify({scales:[-80,-76,-71],displace:.22})};e.getBoundingClientRect=()=>({left:200,top:y,width:100,height:34});e.querySelector=()=>({getAttribute:()=>`data:image/svg+xml,${id}`});elements['#'+id]=e;}
elements['.ime-card']={parentElement:stage,hidden:false};elements['.glass-optic-surface']=elements['#surface'];elements['.glass-optic-fill']=elements['#lens'];
const document={hidden:false,body:{classList:classList()},querySelector:s=>elements[s],createElement:tag=>element(tag),addEventListener:(name,fn)=>events[name]=fn};
const sandbox={document,innerWidth:1000,innerHeight:500,window:{IMEGlassDesktopSource:image,IMEGlassSurface:{diagnostics:()=>({capture:true})},addEventListener(){}},Image:class{set src(v){this.onload()}},IntersectionObserver:class{observe(){}},performance:{now:()=>0},devicePixelRatio:1,requestAnimationFrame:fn=>{queue.push(fn);return queue.length},cancelAnimationFrame:()=>{queue=[]}};
vm.runInNewContext(fs.readFileSync(__dirname+'/../approved-glass-live.js','utf8'),sandbox);
function step(t){const fn=queue.shift();assert.ok(fn,'render should have been scheduled');fn(t)}
step(0);assert.equal(draws,2);assert.equal(uploads,4,'two maps and two source textures uploaded once');
step(16);assert.equal(draws,2,'unchanged geometry must not redraw');assert.equal(uploads,4);
y+=.125;step(32);assert.equal(draws,4,'subpixel float must redraw both glass layers');assert.equal(uploads,4,'floating must not reupload maps or source');
assert.ok(Math.abs(origins.at(-1)[1]-.20025)<1e-9,'preserve subpixel sample origin');
document.hidden=true;step(48);assert.equal(queue.length,0);assert.equal(draws,4);
document.hidden=false;events.visibilitychange();step(64);assert.equal(draws,4);
console.log('PASS (stub GPU): subpixel sample origin updates, static frames skip drawing, textures upload once, hidden rendering stops. Actual GPU/frame pacing not measured.');


// Explicit per-frame sampling avoids relying on animated CSS/SVG backdrop caches.
// Only the independent IME preview uses this renderer. Reference panels stay SVG.
(()=>{
const card=document.querySelector('.ime-card'),root=card.parentElement;
const stage={classList:root.classList,getBoundingClientRect:()=>({left:0,top:0,width:innerWidth,height:innerHeight})};let image=null;
const active=()=>window.IMEGlassSurface?.diagnostics().capture&&!card.hidden&&!document.hidden;
const vertex=`#version 300 es
in vec2 position;
void main(){gl_Position=vec4(position,0.,1.);}`;
const fragment=`#version 300 es
precision highp float;
uniform sampler2D backdrop;
uniform sampler2D displacement;
uniform vec2 canvasSize;
uniform vec2 logicalSize;
uniform vec2 origin;
uniform vec2 stepSize;
uniform vec3 bendScale;
uniform float spread;
uniform float enabled;
out vec4 color;
vec3 bend(vec2 p){
 vec2 uv=clamp(p/logicalSize,vec2(0.),vec2(1.));
 vec2 shift=(texture(displacement,uv).rg-.5)*enabled;
 vec2 base=origin+p*stepSize;
 return vec3(texture(backdrop,base+shift*bendScale.r*stepSize).r,
             texture(backdrop,base+shift*bendScale.g*stepSize).g,
             texture(backdrop,base+shift*bendScale.b*stepSize).b);
}
void main(){
 vec2 p=vec2(gl_FragCoord.x,canvasSize.y-gl_FragCoord.y)/canvasSize*logicalSize;
 vec3 sum=vec3(0.);float total=0.;
 for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){
   vec2 delta=vec2(float(x),float(y))*spread*enabled;
   float weight=(x==0?2.:1.)*(y==0?2.:1.);
   sum+=bend(p+delta)*weight;total+=weight;
 }
 color=vec4(sum/total*.9,1.);
}`;
const nodes=[document.querySelector('.glass-optic-surface'),document.querySelector('.glass-optic-fill')];
const state={mode:'webgl',error:null,frames:0,draws:0,mapUploads:0,sourceUploads:0,cpuMs:0,intervalMs:0,lastFrame:0,positions:[],running:false};
const instances=[];let frame=0,visible=true,disposed=false;
const hud=document.createElement('span');hud.id='render-status';hud.setAttribute('role','status');
const select=document.createElement('select');select.id='renderer';select.setAttribute('aria-label','折射渲染方式');select.innerHTML='<option value="webgl">逐帧折射（修订）</option><option value="svg">SVG 折射（对照）</option>';

function compile(gl,type,source){const shader=gl.createShader(type);gl.shaderSource(shader,source);gl.compileShader(shader);if(!gl.getShaderParameter(shader,gl.COMPILE_STATUS)){const log=gl.getShaderInfoLog(shader);gl.deleteShader(shader);throw Error(log)}return shader}
function texture(gl){const tex=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,tex);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);return tex}
function make(element){
 const canvas=document.createElement('canvas');canvas.className='live-glass-canvas';element.append(canvas);
 const gl=canvas.getContext('webgl2',{alpha:false,antialias:false,depth:false,stencil:false,powerPreference:'low-power'});
 if(!gl)throw Error('WebGL2 unavailable');
 const program=gl.createProgram(),vs=compile(gl,gl.VERTEX_SHADER,vertex),fs=compile(gl,gl.FRAGMENT_SHADER,fragment);
 gl.attachShader(program,vs);gl.attachShader(program,fs);gl.linkProgram(program);gl.deleteShader(vs);gl.deleteShader(fs);if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error(gl.getProgramInfoLog(program));
 gl.useProgram(program);const buffer=gl.createBuffer();gl.bindBuffer(gl.ARRAY_BUFFER,buffer);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array([-1,-1,3,-1,-1,3]),gl.STATIC_DRAW);const attr=gl.getAttribLocation(program,'position');gl.enableVertexAttribArray(attr);gl.vertexAttribPointer(attr,2,gl.FLOAT,false,0,0);
 const uniforms=Object.fromEntries(['backdrop','displacement','canvasSize','logicalSize','origin','stepSize','bendScale','spread','enabled'].map(key=>[key,gl.getUniformLocation(program,key)]));
 const sourceTexture=texture(gl),mapTexture=texture(gl);
 const result={element,canvas,gl,program,buffer,uniforms,sourceTexture,mapTexture,mapUrl:'',mapReady:false,sourceKey:'',mapGeneration:0,signature:''};
 canvas.addEventListener('webglcontextlost',e=>{e.preventDefault();fail('WebGL context lost; SVG fallback enabled')});
 canvas.addEventListener('webglcontextrestored',()=>{hud.textContent='显卡上下文已恢复，请刷新预览重新初始化'});
 return result;
}
const pattern=document.createElement('canvas');pattern.width=1;pattern.height=1;const ctx=pattern.getContext('2d');for(let x=0;x<1000;x+=25){ctx.fillStyle=x%50===0?'#13385c':'#e2e9fb';ctx.fillRect(x,0,25,500)}
function fail(message){state.error=String(message);state.mode='svg';select.value='svg';window.__glassRenderFailed=true;window.chrome?.webview?.postMessage({action:'glassCapture',enabled:false});stage.classList.remove('live-refraction');stop();hud.textContent='逐帧折射不可用，已回退 SVG：'+state.error}
function stop(){cancelAnimationFrame(frame);frame=0;state.running=false;state.lastFrame=0}
function schedule(){if(!frame&&!disposed&&visible&&!document.hidden&&state.mode==='webgl'&&!state.error&&active()){state.running=true;frame=requestAnimationFrame(tick)}}
function mapSync(item){
 const url=item.element.querySelector('feImage')?.getAttribute('href');if(!url||url===item.mapUrl)return;
 item.mapUrl=url;const generation=++item.mapGeneration,picture=new Image();
 picture.onload=()=>{if(disposed||generation!==item.mapGeneration)return;const gl=item.gl;gl.activeTexture(gl.TEXTURE1);gl.bindTexture(gl.TEXTURE_2D,item.mapTexture);gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,picture);item.mapReady=true;item.signature='';state.mapUploads++;schedule()};
 picture.onerror=()=>fail('Displacement texture could not be decoded');picture.src=url;
}
function tick(now){
 frame=0;if(document.hidden||!visible||state.mode!=='webgl'||disposed){stop();return}
 image=window.IMEGlassDesktopSource;if(!active()||!image){stop();return;}const began=performance.now(),bounds=stage.getBoundingClientRect(),isPattern=false;
 const source=isPattern?pattern:image;
 const naturalW=isPattern?pattern.width:image.naturalWidth,naturalH=isPattern?pattern.height:image.naturalHeight;
 if(!naturalW||!naturalH){schedule();return}
 const cover=Math.max(bounds.width/naturalW,bounds.height/naturalH);
 const sourceW=isPattern?bounds.width:naturalW*cover,sourceH=isPattern?bounds.height:naturalH*cover;
 const sourceLeft=bounds.left+(bounds.width-sourceW)/2,sourceTop=bounds.top+(bounds.height-sourceH)/2;
 const sourceKey=isPattern?'pattern':image.currentSrc||image.src;
 const enabled=!document.body.classList.contains('off'),ratio=Math.min(devicePixelRatio||1,2);
 // All geometry reads precede canvas allocation or GPU writes.
 const geometry=instances.map(item=>({rect:item.element.getBoundingClientRect(),width:item.element.offsetWidth,height:item.element.offsetHeight,optics:JSON.parse(item.element.dataset.optics||'{}')}));
 try{instances.forEach((item,i)=>{
  mapSync(item);const {rect,width,height,optics}=geometry[i];if(!width||!height||!item.mapReady)return;
  const gl=item.gl,u=item.uniforms;
  const w=Math.max(1,Math.round(width*ratio)),h=Math.max(1,Math.round(height*ratio));
  const signature=[rect.left,rect.top,rect.width,rect.height,width,height,sourceLeft,sourceTop,sourceW,sourceH,sourceKey,enabled,w,h,item.mapGeneration].join('|');
  if(signature===item.signature)return;
  if(item.canvas.width!==w||item.canvas.height!==h){item.canvas.width=w;item.canvas.height=h;gl.viewport(0,0,w,h)}
  gl.useProgram(item.program);
  gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D,item.sourceTexture);
  if(item.sourceKey!==sourceKey){gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,source);item.sourceKey=sourceKey;state.sourceUploads++}
  gl.uniform1i(u.backdrop,0);gl.activeTexture(gl.TEXTURE1);gl.bindTexture(gl.TEXTURE_2D,item.mapTexture);gl.uniform1i(u.displacement,1);
  gl.uniform2f(u.canvasSize,w,h);gl.uniform2f(u.logicalSize,width,height);
  gl.uniform2f(u.origin,(rect.left-sourceLeft)/sourceW,(rect.top-sourceTop)/sourceH);
  gl.uniform2f(u.stepSize,rect.width/width/sourceW,rect.height/height/sourceH);
  const scales=optics.scales||[-80.5263,-76.0526,-71.5789];gl.uniform3f(u.bendScale,...scales);gl.uniform1f(u.spread,optics.displace??.22368);gl.uniform1f(u.enabled,enabled?1:0);
  gl.drawArrays(gl.TRIANGLES,0,3);
  item.signature=signature;state.draws++;
 });}catch(e){fail(e.message);return}
 if(instances.every(item=>item.mapReady&&item.signature))stage.classList.add('live-refraction');
 state.positions=geometry.map(g=>({x:g.rect.left,y:g.rect.top}));
 state.frames++;state.cpuMs=performance.now()-began;state.intervalMs=state.lastFrame?now-state.lastFrame:0;state.lastFrame=now;
 if(state.frames%30===0)hud.textContent=`逐帧折射 · ${Math.round(state.intervalMs)}ms 帧间隔 · ${state.cpuMs.toFixed(2)}ms 提交`;
 schedule();
}
select.onchange=()=>{state.mode=select.value;if(state.mode==='svg'){stage.classList.remove('live-refraction');stop();hud.textContent='SVG 对照：观察浮动时透镜内部的刷新'}else{state.error=null;schedule()}};
try{nodes.forEach(node=>instances.push(make(node)));schedule()}catch(e){fail(e.message)}
new IntersectionObserver(entries=>{visible=entries[0].isIntersecting;if(visible)schedule();else stop()}).observe(root);
document.addEventListener('visibilitychange',()=>{if(document.hidden)stop();else schedule()});
window.addEventListener('pagehide',stop);window.addEventListener('pageshow',schedule);
window.addEventListener('ime-glass-source',schedule);window.addEventListener('ime-glass-render-state',()=>{if(active())schedule();else{stop();stage.classList.remove('live-refraction');window.IMEGlassDesktopSource=null}});
window.liveGlassDiagnostics=()=>({...state,positions:state.positions.map(p=>({...p})),source:'desktop-local-only'});
})();

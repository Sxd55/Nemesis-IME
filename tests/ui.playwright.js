async (page) => {
 await page.emulateMedia({reducedMotion:'reduce'}); // Layout checks capture settled geometry; motion parity is checked separately.
 const results=[];const errors=[];page.on('pageerror',e=>errors.push(e.message));
 const check=(name,pass,detail)=>{results.push({name,pass:!!pass,detail});};
 const base='http://127.0.0.1:8766/';
 await page.goto(base+'cand_web.html');await page.setViewportSize({width:1390,height:590});
 await page.evaluate(()=>{window.testMessages=[];window.addEventListener('ime-message',e=>window.testMessages.push(e.detail));});
 await page.evaluate(()=>{window.__lastState={items:['宿主更新','候选变化'],style:12,cur:1,dark:true};window.updateState(window.__lastState);});
 check('host-preassigned-state-renders',await page.locator('.cand-item').allTextContents().then(a=>a.length===2&&a[0].includes('宿主更新')));
 const resizeCount=await page.evaluate(()=>window.testMessages.filter(m=>m.action==='resize').length);
 await page.evaluate(()=>{window.__lastState={...window.__lastState};window.updateState(window.__lastState);});
 check('host-repeat-update-reports-size',await page.evaluate(()=>window.testMessages.filter(m=>m.action==='resize').length)>resizeCount);
 for(const dark of [false,true])for(let style=0;style<14;style++){
  const data=await page.evaluate(async({style,dark})=>{
   window.updateState({items:['输入法','输入','输入方式','输入体验','输入框','输入设备','输入文字','输入内容','输入中'],cur:4,page:1,pages:3,style,dark,fontSize:24});
   await document.fonts.ready;await new Promise(requestAnimationFrame);
   const stage=document.getElementById('stage').getBoundingClientRect();const box=document.getElementById('cand-box').getBoundingClientRect();
   const active=document.querySelector('.cand-item.active');const h=document.getElementById('hl').getBoundingClientRect();const a=active.getBoundingClientRect();
   return {style:window.__lastState.style,count:document.querySelectorAll('.cand-item').length,inside:box.right<=stage.right-16&&box.bottom<=stage.bottom-16,size:{width:Math.ceil(stage.width),height:Math.ceil(stage.height)},highlight:!document.getElementById('cand-box').classList.contains('use-hl')||Math.abs(h.width-a.width)<2,pager:document.getElementById('cand-pager').textContent};
  },{style,dark});
  check(`style-${style}-${dark?'dark':'light'}`,data.style===style&&data.count===9&&data.inside&&data.highlight&&data.size.width<1400&&data.size.height<600&&data.pager===([4,9,10,11].includes(style)?'2/3 ❯':'2 / 3'),data);
  await page.evaluate(dark=>{document.body.style.setProperty('background',dark?'#252b33':'#e8ede4','important');document.querySelectorAll('*').forEach(e=>{e.style.animation='none';e.style.transition='none';});},dark);
  await page.screenshot({path:`C:/Users/24122/Desktop/输入法/artifacts/style-${style}-${dark?'dark':'light'}.png`,clip:{x:0,y:0,width:data.size.width,height:data.size.height}});
 }
 await page.evaluate(()=>window.updateState({items:['你好','您好'],cur:1,style:12,dark:false}));
 await page.getByRole('button',{name:'2 您好',exact:true}).click();
 check('candidate-pick-message',await page.evaluate(()=>window.testMessages.some(m=>m.action==='pick'&&m.index===1)));
 await page.locator('#cand-box').click({button:'right'});
 check('context-menu-opens',await page.locator('#web-menu').isVisible());
 await page.getByRole('button',{name:'墨色',exact:true}).click();
 check('style-switch-message',await page.evaluate(()=>window.__lastState.style===13&&window.testMessages.some(m=>m.action==='saveStyle'&&m.style===13)));
 await page.locator('#cand-box').click({button:'right'});await page.getByRole('button',{name:'浅色',exact:true}).click();
 check('theme-switch',await page.evaluate(()=>document.body.classList.contains('light-theme')&&window.testMessages.some(m=>m.action==='saveTheme'&&m.theme===1)));
 await page.screenshot({path:'C:/Users/24122/Desktop/输入法/artifacts/candidate-menu.png',clip:{x:0,y:0,width:440,height:490}});
 await page.keyboard.press('Escape');check('escape-closes-menu',!(await page.locator('#web-menu').isVisible()));
 await page.evaluate(()=>window.updateState({items:[],style:12}));check('empty-hides-candidate',!(await page.locator('#cand-box').isVisible()));
 check('legal-resize-message',await page.evaluate(()=>window.testMessages.filter(m=>m.action==='resize').every(m=>m.width>=120&&m.height>=40&&m.width<1400&&m.height<600)));
 await page.evaluate(()=>window.updateState({items:['<img src=x onerror=alert(1)>'],style:12,cur:999,page:999,pages:2,fontSize:999}));
 check('safe-text-and-state-clamping',await page.evaluate(()=>!document.querySelector('#cand-list img')&&window.__lastState.cur===0&&window.__lastState.page===1&&getComputedStyle(document.documentElement).getPropertyValue('--cand-font-size')==='24px'));
 await page.evaluate(()=>window.updateState({items:['你好'],noIndex:true,style:13}));check('no-index',await page.locator('.cand-idx').count()===0);
 await page.emulateMedia({reducedMotion:'reduce'});
 check('reduced-motion',await page.evaluate(()=>[...document.querySelectorAll('.spin,.dc')].every(e=>getComputedStyle(e).animationName==='none')));
 await page.goto(base+'design-workbench.html');await page.setViewportSize({width:1440,height:1100});
 await page.getByRole('button',{name:'恢复预览默认值'}).click();
 check('gallery-count',await page.locator('.style-card').count()===14);
 await page.getByRole('button',{name:'新设计 2',exact:true}).click();check('new-filter',await page.locator('.style-card').count()===2);
 await page.getByRole('button',{name:'全部 14',exact:true}).click();
 await page.getByRole('button',{name:'选择墨色',exact:true}).click();await page.getByRole('button',{name:'深色',exact:true}).click();
 await page.getByRole('button',{name:'9 个',exact:true}).click();
 await page.locator('#font-size').fill('20');await page.locator('#font-size').dispatchEvent('input');
 await page.reload();await page.waitForFunction(()=>document.querySelector('#live-preview').contentWindow.__lastState?.style===13);
 check('appearance-persistence',await page.evaluate(()=>document.getElementById('style-name').textContent==='墨色'&&document.getElementById('font-size').value==='20'&&document.querySelector('#live-preview').contentWindow.__lastState.items.length===9));
 await page.getByRole('button',{name:'恢复预览默认值'}).click();
 await page.getByRole('textbox',{name:'示例拼音'}).fill('nihao');
 await page.getByRole('textbox',{name:'示例拼音'}).press('ArrowRight');await page.getByRole('textbox',{name:'示例拼音'}).press('Space');
 check('keyboard-selection',await page.locator('#selection-feedback').textContent().then(t=>t.includes('您好')));
 await page.getByRole('textbox',{name:'示例拼音'}).fill('unknown');check('unknown-input-empty-state',await page.frameLocator('#live-preview').locator('.cand-item').count()===0);
 await page.getByRole('button',{name:'长词测试',exact:true}).click();check('long-candidate',await page.frameLocator('#live-preview').locator('.cand-item').first().textContent().then(t=>t.includes('让每一次输入')));
 await page.getByRole('button',{name:'恢复预览默认值'}).click();await page.screenshot({path:'C:/Users/24122/Desktop/输入法/artifacts/workbench-desktop.png',fullPage:true});
 for(const width of [390,768,1024,1440]){
  await page.setViewportSize({width,height:900});
  const layout=await page.evaluate(()=>{const p=document.querySelector('.preview-layout').getBoundingClientRect();const s=document.querySelector('.scene').getBoundingClientRect();const i=document.querySelector('.inspector').getBoundingClientRect();return {width:innerWidth,scroll:document.documentElement.scrollWidth,sceneFits:s.right<=p.right+1,inspectorFits:i.right<=p.right+1};});
  check(`responsive-${width}`,layout.scroll<=width&&layout.sceneFits&&layout.inspectorFits,layout);
  if(width===390)await page.screenshot({path:'C:/Users/24122/Desktop/输入法/artifacts/workbench-mobile.png',fullPage:true});
 }
 await page.setViewportSize({width:1440,height:1100});
 check('javascript-errors',errors.length===0,errors);
 return {passed:results.filter(r=>r.pass).length,total:results.length,failed:results.filter(r=>!r.pass),results};
}

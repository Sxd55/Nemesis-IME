const {test,expect}=require('@playwright/test');
test('正式预设：旧新编号、四模块、无拼音、安全区和单次上屏',async({page},testInfo)=>{
 const errors=[];page.on('pageerror',e=>errors.push(e.message));
 await page.addInitScript(()=>{window.__messages=[];window.chrome={webview:{postMessage:m=>window.__messages.push(m),addEventListener:()=>{}}};});
 await page.goto('/cand_web.html');await page.waitForFunction(()=>window.IMEPresets?.length===9);
 for(let id=0;id<28;id++){
  await page.evaluate(id=>window.updateState({items:['你好','拟好','输入法测试','第四项','第五项'],cur:1,style:id,dark:id%2===0,page:0,pages:3,comp:'ni hao',fontSize:18}),id);
  await expect(page.locator('#cand-list .cand-item')).toHaveCount(5);await page.waitForTimeout(35);
  expect(await page.locator('.preedit-row,.caret,#pinyin-bar').count()).toBe(0);
  expect(await page.locator('#cand-list').innerText()).toContain('你好');
  const bounds=await page.evaluate(()=>{const r=document.querySelector('.ime-card').getBoundingClientRect(),m=window.__messages.filter(x=>x.action==='resize').at(-1),w=document.querySelector('.ime-wrapper');return {x:r.x,y:r.y,right:r.right,bottom:r.bottom,m,layoutWidth:w.offsetWidth,layoutHeight:w.offsetHeight};});
  expect(bounds.m.contentWidth).toBe(bounds.layoutWidth);expect(bounds.m.contentHeight).toBe(bounds.layoutHeight);
  expect(bounds.x).toBeGreaterThanOrEqual(24);expect(bounds.y).toBeGreaterThanOrEqual(24);expect(bounds.m.width).toBeGreaterThanOrEqual(bounds.right+23);expect(bounds.m.height).toBeGreaterThanOrEqual(bounds.bottom+23);
  if(id>=14){await page.screenshot({path:testInfo.outputPath(`preset-${id}.png`)});}
 }
 await page.evaluate(()=>window.setIMEConfig({slide:3,dynamic:11,pageFx:7}));expect(await page.evaluate(()=>window.getIMEConfig().slide)).toBe(-1);
 await page.evaluate(()=>{window.setIMEConfig({slide:3,dynamic:11,pageFx:7});for(let i=0;i<100;i++)window.updateState({items:['高频更新','最终结果'],cur:i%2,style:20,page:0});});
 await page.waitForTimeout(200);await expect(page.locator('#cand-list .cand-item')).toHaveCount(2);
 await page.evaluate(()=>window.__messages=[]);await page.locator('#cand-list .cand-item').first().click();expect(await page.evaluate(()=>window.__messages.filter(x=>x.action==='pick').length)).toBe(1);
 await page.locator('.ime-card').click({button:'right'});await expect(page.locator('.preset-tile')).toHaveCount(9);
 await page.evaluate(()=>window.closeMenu());await page.evaluate(()=>window.updateState({items:[],comp:'ni hao'}));await expect(page.locator('.ime-card')).toBeHidden();await page.waitForTimeout(30);expect(await page.evaluate(()=>window.__messages.filter(x=>x.action==='resize').at(-1).visible)).toBe(false);
 expect(errors).toEqual([]);
});
test('右键菜单固定清晰底色，可视化选中项与深浅预设无关',async({page},testInfo)=>{await page.goto('/cand_web.html');for(const style of [17,21]){await page.evaluate(style=>{window.updateState({items:['你好','拟好'],style});window.openMenu()},style);await expect(page.locator('.preset-tile')).toHaveCount(9);await expect(page.locator('.preset-tile[aria-pressed=true]')).toHaveAttribute('data-preset',String(style));await expect(page.locator('#web-menu')).toHaveCSS('background-color','rgb(248, 250, 247)');await page.waitForTimeout(120);await page.locator('#web-menu').screenshot({path:testInfo.outputPath('visual-menu-'+style+'.png')});await page.evaluate(()=>window.closeMenu())}});

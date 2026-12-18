const {test,expect}=require('@playwright/test');
test('正式17号替换为获准B04：箔面、等角滑块、联动、中断及配置兼容',async({page},testInfo)=>{
 const errors=[];page.on('pageerror',e=>errors.push(e.message));await page.goto('/cand_web.html');await page.evaluate(()=>window.updateState({style:17,items:['酸蚀','箔膜','候选','风格','输入法'],cur:0,dark:false,page:0,pages:3}));
 await expect(page.locator('[data-look=acid]')).toBeVisible();await expect(page.locator('.acid-background')).toBeVisible();await expect(page.locator('[data-look=acid]')).toHaveCSS('background-color','rgb(230, 237, 196)');
 await page.waitForTimeout(180);await page.evaluate(()=>window.updateState({cur:2}));await page.waitForTimeout(30);
 const result=await page.evaluate(()=>{const c=document.querySelector('.ime-card'),p=document.querySelector('.lab-pill'),styles=[c,p].map(x=>getComputedStyle(x));return {slopes:styles.map(s=>parseFloat(s.getPropertyValue('--cut-y'))/parseFloat(s.getPropertyValue('--cut-x'))),background:document.querySelector('.acid-background').getAnimations().map(a=>a.effect.getTiming().duration),fx:document.querySelector('.acid-pressure').getAnimations({subtree:true}).map(a=>a.effect.getTiming().duration),state:window.getIMEState()}});
 expect(result.slopes[0]).toBeCloseTo(result.slopes[1],7);expect(result.background).toContain(680);expect(result.fx).toContain(720);expect(result.state.pageFx).toBe('foil-orbit');expect(result.state.look).toBe('acid');
 await page.screenshot({path:testInfo.outputPath('acid-b04-installed-light.png')});
 await page.evaluate(()=>window.updateState({page:1,dark:true}));await expect(page.locator('[data-look=acid]')).toHaveCSS('background-color','rgb(230, 237, 196)');await expect(page.locator('.acid-pressure i')).toHaveCount(0);await page.screenshot({path:testInfo.outputPath('acid-b04-installed-dark.png')});
 await page.evaluate(()=>window.updateState({style:18}));await expect(page.locator('.acid-background')).toBeHidden();
 await page.evaluate(()=>{window.updateState({style:17});for(let i=0;i<100;i++)window.updateState({cur:i%5});window.updateState({items:[]});});await expect(page.locator('.ime-card')).toBeHidden();expect(errors).toEqual([]);
});


const {test,expect}=require('@playwright/test');
test('酸性切片五方向独立提案与正式配色映射',async({page})=>{
 const errors=[];page.on('pageerror',e=>errors.push(e.message));await page.goto('/proposals/acid-refinements/index.html');await expect(page.locator('article[data-id]')).toHaveCount(5);
 const baseline=page.frameLocator('iframe');await expect(baseline.locator('[data-look=acid]')).toBeVisible();await expect(baseline.locator('[data-look=acid]')).toHaveCSS('background-color','rgb(230, 237, 196)');
 await page.selectOption('#theme','dark');await expect(baseline.locator('[data-look=acid]')).toHaveCSS('background-color','rgb(230, 237, 196)');await expect(page.locator('article[data-id] .ime-card[data-theme=dark]')).toHaveCount(5);
 for(let i=0;i<15;i++){await page.locator('#next').click();await page.locator('#page').click();}await expect(page.locator('article[data-id] .cand-item.active')).toHaveCount(5);await expect(page.locator('.preedit-row,.caret')).toHaveCount(0);
 expect(await page.locator('.review select').evaluateAll(x=>x.every(s=>s.value===''))).toBe(true);
 await page.setViewportSize({width:390,height:844});expect(await page.evaluate(()=>document.documentElement.scrollWidth<=innerWidth)).toBe(true);expect(errors).toEqual([]);
});

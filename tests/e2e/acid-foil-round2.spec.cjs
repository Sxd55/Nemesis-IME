const {test,expect}=require('@playwright/test');
test('酸蚀箔膜第二轮：审核修订、保留第一版、取消背景闪动和中断反馈',async({page})=>{
 const errors=[];page.on('pageerror',e=>errors.push(e.message));await page.goto('/proposals/acid-refinements/round-2/index.html');
 await expect(page.locator('article[data-id]')).toHaveCount(5);const cards=page.locator('article[data-id]');
 const reference=page.frameLocator('iframe');await expect(reference.locator('article[data-id=A02]')).toBeVisible();await expect(reference.locator('.ime-card')).toHaveCSS('border-top-width','2px');
 for(let i=0;i<5;i++){
  const section=cards.nth(i);await expect(section.locator('.ime-card')).toHaveCSS('border-top-width','0px');
  expect(await section.locator('.ime-card').evaluate(el=>getComputedStyle(el,'::after').display)).toBe('none');
  expect(await section.locator('.ime-card').evaluate(el=>getComputedStyle(el).clipPath===getComputedStyle(el.querySelector('.active-pill')).clipPath)).toBe(true);
  await section.locator('[data-action=next]').click();
  expect(await section.locator('.background').evaluate(el=>el.getAnimations().length)).toBe(0);
  await section.locator('[data-action=press]').click();expect(await section.locator('.press-fx').evaluate(el=>el.getAnimations({subtree:true}).length)).toBeGreaterThan(0);
  await section.locator('[data-action=page]').click();await expect(section.locator('.press-fx i')).toHaveCount(0);
 }
 await page.selectOption('#theme','dark');await expect(page.locator('article[data-id] .ime-card[data-theme=dark]')).toHaveCount(5);await expect(reference.locator('.ime-card[data-theme=dark]')).toBeVisible();
 await page.locator('#motion').uncheck();await cards.nth(0).locator('[data-action=press]').click();await expect(cards.nth(0).locator('.press-fx i')).toHaveCount(0);
 expect(await page.locator('article[data-id] .review select').evaluateAll(x=>x.every(n=>n.value===''))).toBe(true);
 expect(errors).toEqual([]);
});

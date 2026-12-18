const {test,expect}=require('@playwright/test');
test('箔膜第三轮：相同切角斜率、慢速可见反馈及真实背景联动',async({page})=>{
 const errors=[];page.on('pageerror',e=>errors.push(e.message));await page.goto('/proposals/acid-refinements/round-3/index.html');
 const cards=page.locator('article[data-id]');await expect(cards).toHaveCount(5);
 for(let i=0;i<5;i++){
  const section=cards.nth(i);const slopes=await section.evaluate(el=>{const c=getComputedStyle(el.querySelector('.ime-card')),p=getComputedStyle(el.querySelector('.active-pill'));return [c,p].map(s=>parseFloat(s.getPropertyValue('--cut-y'))/parseFloat(s.getPropertyValue('--cut-x')))});expect(slopes[0]).toBeCloseTo(slopes[1],8);
  await section.locator('[data-action=next]').click();const scales=await section.locator('.active-pill').evaluate(el=>el.getAnimations().flatMap(a=>a.effect.getKeyframes()).map(k=>k.transform));expect(scales.every(s=>!s.includes('scale'))).toBe(true);
  await section.locator('[data-action=press]').click();const linkage=await section.evaluate(el=>({background:el.querySelector('.background').getAnimations().map(a=>a.effect.getTiming().duration),feedback:el.querySelector('.press-fx').getAnimations({subtree:true}).map(a=>a.effect.getTiming().duration)}));expect(linkage.background).toContain(680);expect(linkage.feedback.length).toBeGreaterThan(1);expect(Math.min(...linkage.feedback)).toBeGreaterThanOrEqual(650);
  await section.locator('[data-action=page]').click();await expect(section.locator('.press-fx i')).toHaveCount(0);expect(await section.locator('.background').evaluate(el=>el.getAnimations().length)).toBe(0);
 }
 await page.selectOption('#theme','dark');await expect(page.locator('article[data-id] .ime-card[data-theme=dark]')).toHaveCount(5);expect(errors).toEqual([]);
});

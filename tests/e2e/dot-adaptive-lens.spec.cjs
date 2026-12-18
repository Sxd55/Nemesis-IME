const {test,expect}=require('@playwright/test');
test('adaptive lens tracks slider dimensions without changing candidate layout',async({page})=>{
 await page.goto(require('node:url').pathToFileURL(require('node:path').resolve('proposals/dot-adaptive-lens/index.html')).href);
 await expect.poll(()=>page.frames().length).toBe(3);
 const frame=page.frameLocator('#adaptive');
 await expect(frame.locator('.cand-item')).toHaveCount(5);
 await page.waitForTimeout(400);
 const read=()=>page.locator('#adaptive').evaluate(el=>el.contentWindow.IMEDotField.diagnostics());
 const long=await read();
 await page.locator('#next').click();await page.waitForTimeout(400);
 const shorter=await read();expect(long.lensWidth).toBeGreaterThan(shorter.lensWidth);expect(long.influenceWidth).toBeGreaterThan(shorter.influenceWidth);
 for(const scene of ['short','wrap']){await page.locator('#scenario').selectOption(scene);for(const font of ['18','36']){await page.locator('#font').selectOption(font);await page.waitForTimeout(400);const sizes=await page.evaluate(()=>['current','adaptive'].map(id=>{const d=document.getElementById(id).contentDocument,c=d.querySelector('.ime-card');return[c.offsetWidth,c.offsetHeight]}));expect(sizes[1]).toEqual(sizes[0]);const dims=await read();expect(dims.influenceWidth).toBeGreaterThan(dims.lensWidth);}}
 await page.locator('#scenario').selectOption('long');await page.locator('#font').selectOption('18');await page.waitForTimeout(400);
 await expect(page.locator('#status')).toHaveText('尚未审核');
 await page.screenshot({path:'artifacts/dot-adaptive-lens-review.png',fullPage:true});
});

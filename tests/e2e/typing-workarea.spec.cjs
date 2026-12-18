const {test,expect}=require('@playwright/test');
test('ten retained presets fit long candidates at the largest supported font',async({page})=>{
  await page.goto('/cand_web.html');
  const result=[];
  const ids=await page.evaluate(()=>IMEPresets.map(p=>p.id));
  expect(ids).toEqual([8,10,11,17,18,19,21,25,26,27]);
  for(const style of ids){
    await page.evaluate(style=>{
      setIMEWorkArea(853,600);
      updateState({style,fontSize:36,items:['这是用于检查窄屏高字号下整句候选显示范围的合成测试文本','候选二','候选三'],cur:0,pages:3,page:0,session:100+style,hostRoute:1});
    },style);
    await expect(page.locator('.cand-item')).toHaveCount(3);
    await page.waitForTimeout(200);
    result.push(await page.evaluate(()=>{
      const card=document.querySelector('.ime-card'),items=[...document.querySelectorAll('.cand-item')];
      const c=card.getBoundingClientRect();
      return {style:getIMEState().legacy,width:card.offsetWidth,scroll:card.scrollWidth,
        max:parseFloat(card.style.maxWidth),font:getComputedStyle(document.querySelector('.cand-word')).fontSize,
        within:items.every(item=>{const r=item.getBoundingClientRect();return r.left>=c.left-1&&r.right<=c.right+1;})};
    }));
  }
  await test.info().attach('workarea-layout.json',{body:JSON.stringify(result,null,2),contentType:'application/json'});
  for(const row of result){expect(row.font).toBe('36px');expect(row.width,JSON.stringify(row)).toBeLessThanOrEqual(row.max+1);expect(row.within,JSON.stringify(row)).toBe(true);}
});

test('resize reports the entire visible candidate and expanded menu union',async({page})=>{
  await page.addInitScript(()=>{
    window.__messages=[];
    window.chrome={webview:{postMessage:m=>__messages.push(m),addEventListener:()=>{}}};
  });
  await page.goto('/cand_web.html');
  const ids=await page.evaluate(()=>IMEPresets.map(p=>p.id));
  for(const style of ids){
    await page.evaluate(style=>updateState({style,fontSize:14,items:['候选一','候选二','候选三'],cur:0,session:style+100,hostRoute:5}),style);
    await expect(page.locator('.cand-item')).toHaveCount(3);
    await page.waitForTimeout(150);
    for(const menuOpen of [true,false]){
      const measured=await page.evaluate(menuOpen=>{
        if(menuOpen)openMenu();else closeMenu();
        refreshIMESize();
        const m=__messages.filter(m=>m.action==='resize').at(-1);
        const nodes=[document.querySelector('.ime-card')];if(menuOpen)nodes.push(document.getElementById('web-menu'));
        return {message:m,rects:nodes.map(n=>{const r=n.getBoundingClientRect();return {left:r.left,top:r.top,right:r.right,bottom:r.bottom};})};
      },menuOpen);
      const m=measured.message;
      expect(m.visible).toBe(true);expect(m.hostRoute).toBe(5);expect(m.session).toBe(style+100);
      for(const r of measured.rects){
        expect(m.visibleLeft).toBeLessThanOrEqual(r.left+1);expect(m.visibleTop).toBeLessThanOrEqual(r.top+1);
        expect(m.visibleRight).toBeGreaterThanOrEqual(r.right-1);expect(m.visibleBottom).toBeGreaterThanOrEqual(r.bottom-1);
      }
      expect(m.visibleLeft).toBeGreaterThanOrEqual(0);expect(m.visibleTop).toBeGreaterThanOrEqual(0);
      expect(m.visibleRight).toBeLessThanOrEqual(m.width);expect(m.visibleBottom).toBeLessThanOrEqual(m.height);
    }
  }
});

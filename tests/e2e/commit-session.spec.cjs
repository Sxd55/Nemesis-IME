const {test,expect}=require('@playwright/test');

async function open(page,style=8){
  await page.addInitScript(()=>{
    window.__messages=[];
    window.chrome={webview:{postMessage:m=>__messages.push(m),addEventListener:()=>{}}};
  });
  await page.goto('/cand_web.html');
  await page.evaluate(style=>updateState({style,items:['甲','乙','丙'],cur:0,page:0,pages:3,session:11,hostRoute:41}),style);
  await expect(page.locator('.cand-item')).toHaveCount(3);
  await expect.poll(()=>page.evaluate(()=>getIMERenderRoute())).toEqual({session:11,hostRoute:41});
}
const commitMessages=page=>page.evaluate(()=>__messages.filter(m=>['pick','pageRequested'].includes(m.action)));

test('candidate pointerdown plus click commits once with rendered session',async({page})=>{
  await open(page);
  await page.locator('.cand-item').nth(1).click();
  expect(await commitMessages(page)).toEqual([{action:'pick',index:1,session:11,hostRoute:41}]);
  await expect(page.locator('.ime-card')).toBeVisible();
});

test('pending animation-frame state never retargets an old candidate click',async({page})=>{
  await open(page);
  const result=await page.evaluate(()=>{
    const oldItem=document.querySelectorAll('.cand-item')[1];
    updateState({items:['丁','戊','己'],session:12,hostRoute:42});
    const queued=getIMEState();
    oldItem.dispatchEvent(new PointerEvent('pointerdown',{button:0,isPrimary:true,bubbles:true,cancelable:true}));
    oldItem.dispatchEvent(new MouseEvent('click',{button:0,detail:1,bubbles:true,cancelable:true}));
    return {queuedSession:queued.session,route:getIMERenderRoute(),messages:__messages.filter(m=>m.action==='pick')};
  });
  expect(result.queuedSession).toBe(12);
  expect(result.route).toEqual({session:11,hostRoute:41});
  expect(result.messages).toEqual([{action:'pick',index:1,session:11,hostRoute:41}]);
  await expect(page.locator('.cand-word').first()).toHaveText('丁');
  await expect.poll(()=>page.evaluate(()=>getIMERenderRoute())).toEqual({session:12,hostRoute:42});
  await page.locator('.cand-item').nth(2).click();
  expect((await commitMessages(page)).at(-1)).toEqual({action:'pick',index:2,session:12,hostRoute:42});
});

test('page buttons and keyboard page requests retain the rendered route',async({page})=>{
  await open(page,26);
  await page.getByRole('button',{name:'下一页',exact:true}).click();
  expect(await commitMessages(page)).toEqual([{action:'pageRequested',delta:1,session:11,hostRoute:41}]);
  await page.evaluate(()=>{
    const oldButton=document.querySelector('.micro-page-button:not(:disabled)');
    updateState({items:['丁','戊','己'],page:1,session:12,hostRoute:42});
    oldButton.dispatchEvent(new PointerEvent('pointerdown',{button:0,isPrimary:true,bubbles:true,cancelable:true}));
    oldButton.dispatchEvent(new MouseEvent('click',{button:0,detail:1,bubbles:true,cancelable:true}));
  });
  expect((await commitMessages(page)).at(-1)).toEqual({action:'pageRequested',delta:1,session:11,hostRoute:41});
  await expect.poll(()=>page.evaluate(()=>getIMERenderRoute())).toEqual({session:12,hostRoute:42});
  await page.evaluate(()=>dispatchEvent(new KeyboardEvent('keydown',{key:'PageUp',bubbles:true,cancelable:true})));
  expect((await commitMessages(page)).at(-1)).toEqual({action:'pageRequested',delta:-1,session:12,hostRoute:42});
});

test('legacy browser preview has no fabricated native route',async({page})=>{
  await open(page);
  await page.evaluate(()=>updateState({items:['测试'],session:undefined,hostRoute:undefined}));
  await expect(page.locator('.cand-item')).toHaveCount(1);
  await expect.poll(()=>page.evaluate(()=>getIMERenderRoute())).toEqual({});
  await page.evaluate(()=>{__messages.length=0;notifyHost({action:'pick',index:0})});
  expect(await commitMessages(page)).toEqual([{action:'pick',index:0}]);
});


test('resize measurements belong to rendered DOM and are resent for equal-size sessions',async({page})=>{
  await open(page);
  await expect.poll(()=>page.evaluate(()=>__messages.filter(m=>m.action==='resize').at(-1)?.hostRoute)).toBe(41);
  await page.evaluate(()=>new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(resolve))));
  const prior=await page.evaluate(()=>__messages.filter(m=>m.action==='resize'&&m.hostRoute===41).at(-1));
  const queued=await page.evaluate(()=>{
    const before=__messages.filter(m=>m.action==='resize').length;
    updateState({items:['甲','乙','丙'],session:12,hostRoute:42});
    refreshIMESize();
    return {before,after:__messages.filter(m=>m.action==='resize').length};
  });
  expect(queued.after).toBe(queued.before);
  await expect.poll(()=>page.evaluate(()=>__messages.filter(m=>m.action==='resize').at(-1)?.hostRoute)).toBe(42);
  const messages=await page.evaluate(()=>__messages.filter(m=>m.action==='resize'&&[41,42].includes(m.hostRoute)));
  expect(messages.find(m=>m.hostRoute===41)?.session).toBe(11);
  expect(messages.find(m=>m.hostRoute===42)?.session).toBe(12);
  expect(messages.filter(m=>m.hostRoute===42).at(-1)?.width).toBe(prior.width);
});


test('explicit learning undo uses rendered receipt and route, with a single pending action',async({page})=>{
  await open(page);
  await page.evaluate(()=>openMenu());
  const undo=page.getByRole('button',{name:'撤销上次学习',exact:true});
  await expect(undo).toBeDisabled();
  await page.evaluate(()=>updateState({undoAvailable:true,undoToken:77,undoResult:''}));
  await expect(undo).toBeEnabled();
  await undo.click();
  await expect(undo).toBeDisabled();
  await page.evaluate(()=>{refreshPresetMenu();updateIME({activeIndex:1})});
  await expect(undo).toBeDisabled();
  await expect(page.locator('.preset-memory-status')).toHaveText('正在撤销学习…');
  expect(await page.evaluate(()=>__messages.filter(m=>m.action==='undoLearning'))).toEqual([{action:'undoLearning',undoToken:77,session:11,hostRoute:41}]);
  await page.evaluate(()=>updateState({undoAvailable:false,undoToken:0,undoResult:'undone'}));
  await expect(page.locator('.preset-memory-status')).toHaveText('已撤销本次学习，文字保持原样。');
  await expect(page.locator('.cand-word').first()).toHaveText('甲');
  await page.screenshot({path:'artifacts/learning-undo-menu.png'});
  await page.getByRole('button',{name:'词条记忆',exact:true}).click();
  expect(await page.evaluate(()=>__messages.filter(m=>m.action==='openMemoryManager'))).toEqual([{action:'openMemoryManager'}]);
});

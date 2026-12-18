// 28/29 正式渲染检查 + 菜单/设置缩略图截取（使用正式 cand_web.html）
const { chromium } = require(process.cwd() + '/node_modules/playwright');
const { pathToFileURL } = require('node:url');
const path = require('node:path');
const fs = require('node:fs');
const shots = process.argv[2];
(async () => {
  const browser = await chromium.launch({ channel: 'msedge', headless: true });
  const page = await browser.newPage({ viewport: { width: 920, height: 260 }, deviceScaleFactor: 2 });
  const errors = [];
  page.on('pageerror', e => errors.push(String(e)));
  page.on('console', m => { if (m.type() === 'error') errors.push(m.text()); });
  await page.goto(pathToFileURL(path.resolve('cand_web.html')).href);
  await page.waitForTimeout(300);
  const res = {};
  res.presets = await page.evaluate(() => window.IMEPresets.map(p => p.id + ':' + p.name));
  for (const id of [28, 29]) {
    await page.evaluate(id => window.updateState({ style: id, items: ['你好', '拟好', '你号', '四', '时', '十', '+'], cur: 2, page: 0, pages: 1, fontSize: 14, anim: false }), id);
    await page.waitForTimeout(250);
    res['look' + id] = await page.$eval('.ime-card', c => c.dataset.look);
    res['size' + id] = await page.$eval('.ime-card', c => { const r = c.getBoundingClientRect(); return [Math.round(r.width), Math.round(r.height)]; });
    res['bg' + id] = await page.$eval('.ime-card', c => getComputedStyle(c).backgroundColor + ' | ' + getComputedStyle(c).boxShadow.slice(0, 60));
    res['activeColors' + id] = await page.$eval('.cand-item.active', c => { const s = getComputedStyle(c); return [s.color, s.backgroundColor]; });
    await page.locator('.ime-wrapper').screenshot({ path: path.resolve(`proposals/menu-redesign/assets/preset-${id}.png`) });
    fs.copyFileSync(path.resolve(`proposals/menu-redesign/assets/preset-${id}.png`), path.resolve(`proposals/mnemosyne-review/round-2/assets/preset-${id}.png`));
    { const b = await page.$eval('.ime-card', c => { const r = c.getBoundingClientRect(); return { x: Math.max(0, r.x - 14), y: Math.max(0, r.y - 14), width: r.width + 28, height: r.height + 28 }; });
      await page.screenshot({ path: `${shots}/formal-${id}.png`, clip: b }); }
    // 中英混输与剪贴板预览
    await page.evaluate(id => window.updateState({ style: id, items: ['打开VSCode', 'dakaiVSCode'], cur: 0, page: 0, pages: 1, fontSize: 14, anim: true }), id);
    await page.waitForTimeout(200);
    await page.locator('.ime-wrapper').screenshot({ path: `${shots}/formal-${id}-mixed.png` });
  }
  // 墨水屏翻页刷新：页码变化时出现 eink-refresh，选词不触发
  await page.evaluate(() => window.updateState({ style: 28, items: ['输入法', '输入', '书', '树', '数', '属', '熟'], cur: 0, page: 0, pages: 3, fontSize: 14, anim: true }));
  await page.waitForTimeout(300);
  await page.evaluate(() => window.updateState({ cur: 2 })); await page.waitForTimeout(60);
  res.einkSelectFlash = await page.$eval('.ime-card', c => c.classList.contains('eink-refresh'));
  await page.evaluate(() => window.updateState({ items: ['舒', '叔', '殊', '蔬', '淑', '枢', '梳'], cur: 0, page: 1 })); await page.waitForTimeout(60);
  res.einkPageFlash = await page.$eval('.ime-card', c => c.classList.contains('eink-refresh'));
  await page.waitForTimeout(400);
  res.einkFlashCleared = await page.$eval('.ime-card', c => !c.classList.contains('eink-refresh'));
  // 其余 10 套仍可渲染
  res.others = [];
  for (const id of [8, 10, 11, 17, 18, 19, 21, 25, 26, 27]) {
    await page.evaluate(id => window.updateState({ style: id, items: ['你好', '拟好'], cur: 0, page: 0, pages: 1 }), id);
    await page.waitForTimeout(80);
    res.others.push(id + ':' + await page.$eval('.ime-card', c => c.dataset.look));
  }
  res.errors = errors;
  console.log(JSON.stringify(res, null, 1));
  await browser.close();
})().catch(e => { console.error(e); process.exit(1); });

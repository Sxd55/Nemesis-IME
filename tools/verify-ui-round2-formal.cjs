// 正式 cand_web.html 第二轮功能回归检查（A 剪贴板竖排/角标/切回横排、B 混输西文等宽、
// C1 电池模式、C3 亮度滞回自动深色字、D2 Micro Slats 安全区 21px、28/29 渲染，0 报错）
const { chromium } = require(process.cwd() + '/node_modules/playwright');
const { pathToFileURL } = require('node:url');
const path = require('node:path');
function ok(cond, msg) { if (!cond) { console.error('FAIL:', msg); process.exit(1); } console.log('PASS:', msg); }
(async () => {
  const browser = await chromium.launch({ channel: 'msedge', headless: true });
  const page = await browser.newPage({ viewport: { width: 920, height: 420 }, deviceScaleFactor: 2 });
  const errors = [];
  page.on('pageerror', e => errors.push(String(e)));
  page.on('console', m => { if (m.type() === 'error') errors.push(m.text()); });
  await page.goto(pathToFileURL(path.resolve('cand_web.html')).href);
  await page.waitForTimeout(300);

  // 1. 16 套预设完整（含 7 套新版老预设 + 5 套响应式微场；ID 21 已淘汰）
  const presetCount = await page.evaluate(() => window.IMEPresets.length);
  ok(presetCount === 16, '16 formal presets registered');

  // 2. A: 剪贴板面板竖排 + 角标 + 切回普通拼音恢复横排（覆盖新版老预设及响应式微场）
  for (const id of [8, 10, 11, 17, 18, 19, 25, 27, 28, 29, 30, 31, 32, 33, 34]) {
    await page.evaluate(id => window.updateState({
      style: id, items: ['会议改到周四下午三点，地点…', 'https://github.com/mnemosy…', '第一行 第二行'],
      cur: 0, page: 0, pages: 2, fontSize: 14, anim: false, clipboard: true, clipboardEmpty: false
    }), id);
    await page.waitForTimeout(160);
    const clip = await page.evaluate(() => ({
      dir: getComputedStyle(document.querySelector('.cand-list')).flexDirection,
      badge: document.querySelector('.clip-badge')?.textContent || '',
      hasClip: document.querySelector('.ime-card').classList.contains('clip-panel'),
      r2: window.getIMERound2State()
    }));
    ok(clip.dir === 'column' && clip.badge === '剪贴板' && clip.hasClip && clip.r2.clipboard, `preset ${id} vertical clipboard + badge`);
  }
  // 暂无记录占位
  await page.evaluate(() => window.updateState({
    style: 28, items: ['（剪贴板暂无记录）'], cur: 0, page: 0, pages: 1, clipboard: true, clipboardEmpty: true
  }));
  await page.waitForTimeout(120);
  ok(await page.evaluate(() => document.querySelector('.ime-card').classList.contains('clip-empty')), 'empty clipboard sets clip-empty class');
  // 切回拼音：移除 clip-panel、移除角标、恢复横排
  await page.evaluate(() => window.updateState({
    style: 28, items: ['打开VSCode', 'dakaiVSCode', '输入法'], cur: 0, page: 0, pages: 1, clipboard: false, clipboardEmpty: false
  }));
  await page.waitForTimeout(160);
  const back = await page.evaluate(() => ({
    dir: getComputedStyle(document.querySelector('.cand-list')).flexDirection,
    badge: !!document.querySelector('.clip-badge'),
    latin0: document.querySelectorAll('.cand-item')[0].querySelector('.latin')?.textContent || '',
    text0: document.querySelectorAll('.cand-item')[0].querySelector('.cand-text,.cand-word').textContent,
    latin1: document.querySelectorAll('.cand-item')[1].querySelector('.latin')?.textContent || '',
    latin2: document.querySelectorAll('.cand-item')[2].querySelector('.latin')
  }));
  ok(back.dir === 'row' && !back.badge, 'returning to pinyin restores horizontal layout and removes badge');
  ok(back.latin0 === 'VSCode' && back.text0 === '打开VSCode', 'mixed Chinese+English wraps VSCode in .latin and preserves textContent');
  ok(back.latin1 === 'dakaiVSCode', 'mixed-case literal wraps .latin');
  ok(!back.latin2, 'pure Chinese candidate has no .latin span');

  // 3. C1 + C3: 27 液态光学亮度滞回与电池模式
  await page.evaluate(() => window.updateState({ style: 27, items: ['输入法', '书写'], cur: 0, page: 0, pages: 1, clipboard: false }));
  await page.waitForTimeout(160);
  const glassCheck = await page.evaluate(() => {
    const g = window.IMEGlassSurface;
    g.setBackdropLuma(70); const high = g.diagnostics().darkText;
    g.setBackdropLuma(58); const hyst = g.diagnostics().darkText; // 54..62 滞回保持
    g.setBackdropLuma(40); const low = g.diagnostics().darkText;
    g.setBatteryMode(true); const bat = g.diagnostics().batteryMode; const capBat = g.diagnostics().capture;
    g.setBatteryMode(false); const ac = g.diagnostics().batteryMode;
    return { high, hyst, low, bat, capBat, ac };
  });
  ok(glassCheck.high && glassCheck.hyst && !glassCheck.low, 'preset 27 auto dark-text luma hysteresis (70->on, 58->stay, 40->off)');
  ok(glassCheck.bat && !glassCheck.capBat && !glassCheck.ac, 'preset 27 battery mode stops capture and restores on AC');

  // 4. D2: 26 Micro Slats 安全区收窄至 21px
  await page.evaluate(() => window.updateState({ style: 26, items: ['输入法', '书写', '树木'], cur: 0, page: 0, pages: 1, clipboard: false }));
  await page.waitForTimeout(350);
  const gutter26 = await page.evaluate(() => getComputedStyle(document.querySelector('.ime-wrapper')).marginLeft);
  ok(gutter26 === '21px', 'preset 26 transparent gutter tightened to 21px (got ' + gutter26 + ')');

  ok(errors.length === 0, 'zero console/page errors: ' + JSON.stringify(errors));
  console.log('PASS formal cand_web.html round-2 UI verification');
  await browser.close();
})().catch(e => { console.error(e); process.exit(1); });

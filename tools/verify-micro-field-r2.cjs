'use strict';
const fs = require('fs');
const path = require('path');
const { chromium } = require('playwright');

const ROOT = path.resolve(__dirname, '..');
const HTML = path.join(ROOT, 'proposals', 'micro-field-20261218', 'round-2.html');
const OUT_DIR = 'C:/Users/24122/.gemini/antigravity/brain/b5438709-456a-4bbc-a227-541922d8f6a5/shots';
fs.mkdirSync(OUT_DIR, { recursive: true });

(async () => {
  const browser = await chromium.launch({ channel: 'msedge', headless: true });
  const context = await browser.newContext({ viewport: { width: 1360, height: 960 }, deviceScaleFactor: 2 });
  const page = await context.newPage();

  const errors = [];
  page.on('console', m => { if (m.type() === 'error') errors.push('console: ' + m.text()); });
  page.on('pageerror', e => errors.push('pageerror: ' + e.message));

  await page.goto('file:///' + HTML.replace(/\\/g, '/'), { waitUntil: 'load' });
  await page.waitForTimeout(300);

  const revSkins = ['mf02-bayer-r2', 'mf05-topo-r2', 'mf06-halftone-r2'];

  // 1. Measure real idle pixel animation delta (t0 vs t0+320ms) via PNG buffer diff!
  for (const skin of revSkins) {
    const ime = page.locator(`.mf-ime[data-skin="${skin}"]`);
    await ime.scrollIntoViewIfNeeded();
    const b1 = await ime.screenshot();
    await page.waitForTimeout(320);
    const b2 = await ime.screenshot();
    if (b1.equals(b2)) throw new Error(`Idle frame appears completely static on ${skin}!`);
    console.log(`PASS idle motion confirmed on ${skin} (frame1=${b1.length}B vs frame2=${b2.length}B, non-identical)`);
  }

  // 2. Hover item 3 + trigger typing impulse and capture mid-wave action shot!
  for (const skin of revSkins) {
    const card = page.locator(`.card:has(.mf-ime[data-skin="${skin}"])`);
    await card.scrollIntoViewIfNeeded();
    await card.locator('.mf-item').nth(0).hover();
    await page.waitForTimeout(100);
    await card.locator('.mf-item').nth(4).hover();
    await card.locator('[data-act="type"]').click();
    await page.waitForTimeout(110); // capture right mid-glide & mid-wave!
    await card.locator('.stage').screenshot({ path: path.join(OUT_DIR, `r2-motion-${skin}.png`) });
  }

  // 3. Trigger commit shockwave and capture mid-shockwave!
  for (const skin of revSkins) {
    const card = page.locator(`.card:has(.mf-ime[data-skin="${skin}"])`);
    await card.scrollIntoViewIfNeeded();
    await card.locator('[data-act="commit"]').click();
    await page.waitForTimeout(120);
    await card.locator('.stage').screenshot({ path: path.join(OUT_DIR, `r2-shock-${skin}.png`) });
  }

  // 4. Vertical clipboard alignment check
  await page.locator('#modeSeg button[data-mode="clip"]').click();
  await page.waitForTimeout(220);
  for (const skin of revSkins) {
    await page.locator(`.mf-ime[data-skin="${skin}"] .mf-item`).nth(3).hover();
  }
  await page.waitForTimeout(280);
  const clipAlign = await page.evaluate(() => {
    return ['mf02-bayer-r2', 'mf05-topo-r2', 'mf06-halftone-r2'].map(skin => {
      const ime = document.querySelector(`.mf-ime[data-skin="${skin}"]`);
      const a = ime.querySelector('.mf-item.active').getBoundingClientRect();
      const p = ime.querySelector('.mf-probe').getBoundingClientRect();
      return { skin, dy: Number((p.top - a.top).toFixed(1)), dx: Number((p.left - a.left).toFixed(1)) };
    });
  });
  for (const m of clipAlign) {
    if (Math.abs(m.dy) > 1.5 || Math.abs(m.dx) > 1.5) throw new Error('Clip misaligned on ' + m.skin);
    console.log(`PASS clipboard ${m.skin}: dx=${m.dx} dy=${m.dy}`);
  }

  const diag = await page.evaluate(() => window.__MF_R2_DIAG__());
  if (!diag.storageEmpty) throw new Error('Round-2 storage was mutated!');
  if (errors.length) throw new Error('Browser errors: ' + errors.join('; '));
  console.log(`PASS round-2 verified (WebGL2=${diag.skins.filter(s => s.useGL).length}/2, 0 errors, storage untouched)`);
  await browser.close();
})().catch(e => { console.error('FAIL:', e); process.exit(1); });

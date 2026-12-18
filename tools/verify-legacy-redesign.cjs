'use strict';
const fs = require('fs');
const path = require('path');
const { chromium } = require('playwright');

const ROOT = path.resolve(__dirname, '..');
const HTML = path.join(ROOT, 'proposals', 'legacy-redesign-20261218', 'index.html');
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
  await page.waitForTimeout(320);

  // 1. Check all 9 before-images loaded
  const brokenImgs = await page.evaluate(() =>
    [...document.querySelectorAll('.compare-strip img')].filter(i => !i.complete || i.naturalWidth === 0).map(i => i.src)
  );
  if (brokenImgs.length) throw new Error('Broken before thumbnails: ' + brokenImgs.join(', '));

  const skins = ['crt', 'fractal-light', 'fractal-dark', 'acid', 'pop', 'synthwave', 'electric', 'eink', 'swiss'];

  // 2. Verify real live idle animation on all 9
  for (const skin of skins) {
    const ime = page.locator(`.lr-ime[data-skin="${skin}"]`);
    await ime.scrollIntoViewIfNeeded();
    const b1 = await ime.screenshot();
    await page.waitForTimeout(300);
    const b2 = await ime.screenshot();
    if (b1.equals(b2)) throw new Error(`Idle frame appears static on ${skin}!`);
    console.log(`PASS idle motion on ${skin} (${b1.length}B vs ${b2.length}B)`);
  }

  // 3. Glide to item 3 + typing pulse + capture stage screenshot for all 9
  for (const skin of skins) {
    const card = page.locator(`.card:has(.lr-ime[data-skin="${skin}"])`);
    await card.scrollIntoViewIfNeeded();
    await card.locator('.lr-item').nth(0).hover();
    await page.waitForTimeout(80);
    await card.locator('.lr-item').nth(3).hover();
    await card.locator('[data-act="type"]').click();
    await page.waitForTimeout(110);
    await card.locator('.stage').screenshot({ path: path.join(OUT_DIR, `legacy-new-${skin}.png`) });
  }

  // 4. Verify vertical clipboard alignment on all 9
  await page.locator('#modeSeg button[data-mode="clip"]').click();
  await page.waitForTimeout(220);
  for (const skin of skins) {
    await page.locator(`.lr-ime[data-skin="${skin}"] .lr-item`).nth(3).hover();
  }
  await page.waitForTimeout(280);

  const clipChecks = await page.evaluate(() => {
    return [...document.querySelectorAll('.lr-ime')].map(ime => {
      const a = ime.querySelector('.lr-item.active').getBoundingClientRect();
      const p = ime.querySelector('.lr-probe').getBoundingClientRect();
      return { skin: ime.dataset.skin, isClip: ime.classList.contains('clip-panel'), dx: Number((p.left - a.left).toFixed(1)), dy: Number((p.top - a.top).toFixed(1)) };
    });
  });
  for (const m of clipChecks) {
    if (!m.isClip || Math.abs(m.dx) > 1.5 || Math.abs(m.dy) > 1.5) {
      throw new Error(`Clipboard alignment failed on ${m.skin}: ${JSON.stringify(m)}`);
    }
    console.log(`PASS clipboard ${m.skin}: dx=${m.dx} dy=${m.dy}`);
  }

  // Capture vertical clipboard sample shots (17 acid, 19 synthwave, 21 electric, 29 swiss)
  for (const skin of ['acid', 'synthwave', 'electric', 'swiss']) {
    const card = page.locator(`.card:has(.lr-ime[data-skin="${skin}"])`);
    await card.scrollIntoViewIfNeeded();
    await page.waitForTimeout(90);
    await card.locator('.stage').screenshot({ path: path.join(OUT_DIR, `legacy-clip-${skin}.png`) });
  }

  const diag = await page.evaluate(() => window.__LEGACY_REDESIGN_DIAG__());
  if (diag.count !== 9) throw new Error('Expected 9 legacy redesign cards, got ' + diag.count);
  if (!diag.storageEmpty) throw new Error('localStorage must stay untouched!');
  const glCount = diag.skins.filter(s => s.useGL).length;
  if (glCount !== 3) throw new Error('Expected 3 WebGL2 shaders active, got ' + glCount);
  if (errors.length) throw new Error('Browser errors: ' + errors.join('; '));

  console.log(`PASS all 9 legacy redesign prototypes verified (WebGL2=${glCount}/3, 0 errors, storage untouched)`);
  await browser.close();
})().catch(e => { console.error('FAIL:', e); process.exit(1); });

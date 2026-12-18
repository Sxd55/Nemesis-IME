'use strict';
const fs = require('fs');
const path = require('path');
const { chromium } = require('playwright');

const ROOT = path.resolve(__dirname, '..');
const HTML = path.join(ROOT, 'proposals', 'micro-field-20261218', 'index.html');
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
  await page.waitForTimeout(350);

  // 1. Basic diagnostics & zero preedit
  const diag0 = await page.evaluate(() => window.__MICRO_FIELD_DIAG__());
  if (diag0.count !== 7) throw new Error('Expected 7 cards (1 ref + 6 new), got ' + diag0.count);
  if (!diag0.storageEmpty) throw new Error('Review localStorage must stay empty!');
  const preeditCount = await page.locator('.preedit,.pinyin-bar').count();
  if (preeditCount !== 0) throw new Error('Found forbidden preedit DOM: ' + preeditCount);

  // Move active selection to index 2 across all cards and capture horizontal dark-desktop shots
  const skins = ['dot-field', 'mf01-needles', 'mf02-bayer', 'mf03-grid', 'mf04-caustic', 'mf05-topo', 'mf06-halftone'];
  for (const skin of skins) {
    const item = page.locator(`.mf-ime[data-skin="${skin}"] .mf-item`).nth(2);
    await item.hover();
  }
  await page.waitForTimeout(280);

  // Verify probe alignment and non-blank canvases
  const metrics = await page.evaluate(() => {
    const out = [];
    document.querySelectorAll('.mf-ime').forEach(ime => {
      const skin = ime.dataset.skin;
      const active = ime.querySelector('.mf-item.active');
      const probe = ime.querySelector('.mf-probe');
      const canvas = ime.querySelector('.mf-canvas');
      const ir = ime.getBoundingClientRect();
      const ar = active.getBoundingClientRect();
      const pr = probe.getBoundingClientRect();
      out.push({
        skin,
        imeW: Math.round(ir.width),
        imeH: Math.round(ir.height),
        canvasW: canvas.width,
        canvasH: canvas.height,
        dx: Number((pr.left - ar.left).toFixed(1)),
        dy: Number((pr.top - ar.top).toFixed(1)),
        dw: Number((pr.width - ar.width).toFixed(1))
      });
    });
    return out;
  });

  for (const m of metrics) {
    if (m.canvasW <= 0 || m.canvasH <= 0) throw new Error('Blank canvas dims on ' + m.skin);
    if (Math.abs(m.dx) > 1.5 || Math.abs(m.dy) > 1.5) {
      throw new Error(`Probe misalignment on ${m.skin}: dx=${m.dx} dy=${m.dy}`);
    }
    console.log(`PASS horizontal ${m.skin}: ${m.imeW}x${m.imeH}px probe(dx=${m.dx},dy=${m.dy},dw=${m.dw})`);
  }

  // Capture each card stage in horizontal dark mode
  for (const skin of skins) {
    const stage = page.locator(`.card:has(.mf-ime[data-skin="${skin}"]) .stage`);
    await stage.scrollIntoViewIfNeeded();
    await page.waitForTimeout(120);
    await stage.screenshot({ path: path.join(OUT_DIR, `mf-horiz-dark-${skin}.png`) });
  }

  // Switch to light desktop & capture MF01, MF02, MF04, MF05, MF06
  await page.locator('#deskSeg button[data-desk="light"]').click();
  await page.waitForTimeout(220);
  for (const skin of ['mf01-needles', 'mf02-bayer', 'mf04-caustic', 'mf05-topo', 'mf06-halftone']) {
    const stage = page.locator(`.card:has(.mf-ime[data-skin="${skin}"]) .stage`);
    await stage.scrollIntoViewIfNeeded();
    await page.waitForTimeout(100);
    await stage.screenshot({ path: path.join(OUT_DIR, `mf-horiz-light-${skin}.png`) });
  }

  // Switch to vertical clipboard mode on dark desktop & verify vertical probe alignment
  await page.locator('#deskSeg button[data-desk="dark"]').click();
  await page.locator('#modeSeg button[data-mode="clip"]').click();
  await page.waitForTimeout(250);
  for (const skin of skins) {
    await page.locator(`.mf-ime[data-skin="${skin}"] .mf-item`).nth(3).hover();
  }
  await page.waitForTimeout(300);

  const clipMetrics = await page.evaluate(() => {
    const out = [];
    document.querySelectorAll('.mf-ime').forEach(ime => {
      const skin = ime.dataset.skin;
      const active = ime.querySelector('.mf-item.active');
      const probe = ime.querySelector('.mf-probe');
      const ar = active.getBoundingClientRect();
      const pr = probe.getBoundingClientRect();
      out.push({
        skin,
        isClip: ime.classList.contains('clip-panel'),
        dy: Number((pr.top - ar.top).toFixed(1)),
        dx: Number((pr.left - ar.left).toFixed(1))
      });
    });
    return out;
  });
  for (const m of clipMetrics) {
    if (!m.isClip) throw new Error('Missing clip-panel on ' + m.skin);
    if (Math.abs(m.dy) > 1.5 || Math.abs(m.dx) > 1.5) {
      throw new Error(`Clipboard probe misalignment on ${m.skin}: dx=${m.dx} dy=${m.dy}`);
    }
    console.log(`PASS clipboard ${m.skin}: dx=${m.dx} dy=${m.dy}`);
  }

  // Capture vertical clipboard shots for MF01, MF03, MF04, MF06
  for (const skin of ['mf01-needles', 'mf03-grid', 'mf04-caustic', 'mf06-halftone']) {
    const stage = page.locator(`.card:has(.mf-ime[data-skin="${skin}"]) .stage`);
    await stage.scrollIntoViewIfNeeded();
    await page.waitForTimeout(100);
    await stage.screenshot({ path: path.join(OUT_DIR, `mf-clip-${skin}.png`) });
  }

  // Final check: zero console/page errors & storage still untouched
  const diagEnd = await page.evaluate(() => window.__MICRO_FIELD_DIAG__());
  if (!diagEnd.storageEmpty) throw new Error('localStorage was mutated during test!');
  if (errors.length) throw new Error('Browser errors: ' + errors.join('; '));

  const glCount = diagEnd.skins.filter(s => s.useGL).length;
  console.log(`PASS all 6 micro-field prototypes verified (WebGL2 active on ${glCount}/2 shader skins, 0 console errors, storage untouched)`);
  await browser.close();
})().catch(err => {
  console.error('FAIL:', err);
  process.exit(1);
});

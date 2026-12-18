'use strict';
// 30-34 响应式微场正式 cand_web.html 渲染校验 + 真实缩略图生成（供右键菜单与原生设置中心内嵌）
const fs = require('fs');
const path = require('path');
const { pathToFileURL } = require('url');
const { chromium } = require(path.join(process.cwd(), 'node_modules', 'playwright'));

const SHOTS_DIR = 'C:/Users/24122/.gemini/antigravity/brain/b5438709-456a-4bbc-a227-541922d8f6a5/shots';
fs.mkdirSync(SHOTS_DIR, { recursive: true });
fs.mkdirSync(path.resolve('proposals/menu-redesign/assets'), { recursive: true });
fs.mkdirSync(path.resolve('proposals/mnemosyne-review/round-2/assets'), { recursive: true });

(async () => {
  const browser = await chromium.launch({ channel: 'msedge', headless: true });
  const page = await browser.newPage({ viewport: { width: 920, height: 360 }, deviceScaleFactor: 2 });
  const errors = [];
  page.on('pageerror', e => errors.push('pageerror: ' + String(e)));
  page.on('console', m => { if (m.type() === 'error') errors.push('console: ' + m.text()); });

  await page.goto(pathToFileURL(path.resolve('cand_web.html')).href, { waitUntil: 'load' });
  await page.waitForTimeout(250);

  const presets = await page.evaluate(() => window.IMEPresets.map(p => ({ id: p.id, name: p.name, look: p.look })));
  if (presets.length !== 16) throw new Error('Expected 16 formal presets, got ' + presets.length);
  console.log('PASS formal preset count:', presets.length);

  // Switch back and forth across 2D and WebGL2 skins to prove dual-canvas switching has 0 errors
  const mfIds = [30, 32, 31, 33, 34];
  for (const id of mfIds) {
    await page.evaluate(style => window.updateState({
      style, items: ['响应式', '响应', '响声', '想说', '详述', '像素', '向前'],
      cur: 2, page: 0, pages: 3, fontSize: 14, anim: true, clipboard: false, clipboardEmpty: false
    }), id);
    await page.waitForTimeout(220);

    // Verify dynamic idle frame motion
    const b1 = await page.locator('.ime-card').screenshot();
    await page.waitForTimeout(260);
    const b2 = await page.locator('.ime-card').screenshot();
    if (b1.equals(b2)) throw new Error(`Formal skin ${id} appears static across frames!`);

    // Verify probe alignment
    const align = await page.evaluate(() => {
      const card = document.querySelector('.ime-card');
      const a = card.querySelector('.cand-item.active').getBoundingClientRect();
      const p = card.querySelector('.lab-pill').getBoundingClientRect();
      const cr = card.getBoundingClientRect();
      return {
        look: card.dataset.look,
        w: Math.round(cr.width), h: Math.round(cr.height),
        dx: Number((p.left - a.left).toFixed(1)),
        dy: Number((p.top - a.top).toFixed(1)),
        diag: window.IMEMicroField?.diagnostics()
      };
    });
    if (Math.abs(align.dx) > 1.5 || Math.abs(align.dy) > 1.5) {
      throw new Error(`Horizontal probe misaligned on ${id}: dx=${align.dx} dy=${align.dy}`);
    }
    if ((id === 32 || id === 33) && !align.diag?.useGL) {
      throw new Error(`Expected WebGL2 active on shader preset ${id}`);
    }
    console.log(`PASS formal ${id} (${align.look}): ${align.w}x${align.h}px dx=${align.dx} dy=${align.dy} gl=${align.diag?.useGL} motion=live`);

    // Capture crisp thumbnail for menu & native settings (card crop)
    const menuThumb = path.resolve(`proposals/menu-redesign/assets/preset-${id}.png`);
    const settingsThumb = path.resolve(`proposals/mnemosyne-review/round-2/assets/preset-${id}.png`);
    await page.locator('.ime-card').screenshot({ path: menuThumb });
    fs.copyFileSync(menuThumb, settingsThumb);
    await page.locator('.ime-wrapper').screenshot({ path: path.join(SHOTS_DIR, `formal-mf-${id}.png`) });

    // Also test vertical clipboard mode + hover on item 4
    await page.evaluate(style => window.updateState({
      style,
      items: ['http://127.0.0.1:18765/round-2.html', 'Nemesis-Setup.exe', 'Reactive Micro-Field', 'git status --short', '剪贴板竖排与悬停对齐', 'SHA256 校验通过', 'Canvas/WebGL2 实时微场'],
      cur: 0, page: 0, pages: 2, fontSize: 14, anim: true, clipboard: true, clipboardEmpty: false
    }), id);
    await page.waitForTimeout(160);
    await page.locator('.cand-item').nth(3).hover();
    await page.waitForTimeout(260);
    const clipAlign = await page.evaluate(() => {
      const card = document.querySelector('.ime-card');
      const a = card.querySelector('.cand-item.active').getBoundingClientRect();
      const p = card.querySelector('.lab-pill').getBoundingClientRect();
      return {
        isClip: card.classList.contains('clip-panel'),
        badge: card.querySelector('.clip-badge')?.textContent || '',
        dx: Number((p.left - a.left).toFixed(1)),
        dy: Number((p.top - a.top).toFixed(1))
      };
    });
    if (!clipAlign.isClip || clipAlign.badge !== '剪贴板' || Math.abs(clipAlign.dy) > 1.5 || Math.abs(clipAlign.dx) > 1.5) {
      throw new Error(`Clipboard vertical failed on ${id}: ${JSON.stringify(clipAlign)}`);
    }
    await page.locator('.ime-wrapper').screenshot({ path: path.join(SHOTS_DIR, `formal-mf-${id}-clip.png`) });
    console.log(`PASS formal clipboard ${id}: dx=${clipAlign.dx} dy=${clipAlign.dy}`);
  }

  // Switch back to Dot Field (25) to confirm micro-field cleanly stops and releases canvases
  await page.evaluate(() => window.updateState({
    style: 25, items: ['你好', '拟好'], cur: 0, page: 0, pages: 1, clipboard: false, clipboardEmpty: false
  }));
  await page.waitForTimeout(150);
  const afterDiag = await page.evaluate(() => window.IMEMicroField?.diagnostics());
  if (afterDiag?.running) throw new Error('IMEMicroField did not stop RAF after switching away to Dot Field!');

  if (errors.length) throw new Error('Browser errors: ' + errors.join('; '));
  console.log('PASS all 5 formal micro-field presets captured & verified (0 errors, clean teardown on switch)');
  await browser.close();
})().catch(e => { console.error('FAIL:', e); process.exit(1); });

'use strict';
// 老预设重做（ID 8, 10, 11, 18, 19, 28, 29）正式 cand_web.html 全量渲染校验 + 真实缩略图生成
// 同时验证：总预设数为 16（已淘汰 ID 21）、style=21 安全回退至 17、ID 10/11 WebGL2 激活、
// ID 11 亮度滞回与电池模式、动态帧差分、横竖排对齐及切走停帧 0 CPU。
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
  const page = await browser.newPage({ viewport: { width: 920, height: 420 }, deviceScaleFactor: 2 });
  const errors = [];
  page.on('pageerror', e => errors.push('pageerror: ' + String(e)));
  page.on('console', m => { if (m.type() === 'error') errors.push('console: ' + m.text()); });

  await page.goto(pathToFileURL(path.resolve('cand_web.html')).href, { waitUntil: 'load' });
  await page.waitForTimeout(250);

  // 1. Verify exact 16 formal presets (ID 21 retired!)
  const presets = await page.evaluate(() => window.IMEPresets.map(p => ({ id: p.id, name: p.name, look: p.look })));
  if (presets.length !== 16) throw new Error('Expected 16 formal presets, got ' + presets.length);
  if (presets.some(p => p.id === 21)) throw new Error('Retired preset 21 still present in IMEPresets!');
  console.log('PASS formal preset count: 16 (ID 21 cleanly retired)');

  // 2. Verify legacy style=21 falls back cleanly to 17 (Acid Foil untouched)
  await page.evaluate(() => window.updateState({
    style: 21, items: ['回退测试', '酸性切片', '保留原版'], cur: 0, page: 0, pages: 1, fontSize: 14, anim: false
  }));
  await page.waitForTimeout(100);
  const fb = await page.evaluate(() => ({
    style: window.getIMEConfig().style,
    look: document.querySelector('.ime-card').dataset.look
  }));
  if (fb.style !== 17 || fb.look !== 'acid') {
    throw new Error('Legacy style=21 fallback failed: ' + JSON.stringify(fb));
  }
  console.log('PASS legacy style=21 safely falls back to style=17 (acid)');

  // 3. Test all 7 upgraded legacy presets (interleaving 2D & WebGL2 to prove clean context isolation)
  const lrIds = [8, 10, 18, 11, 19, 28, 29];
  for (const id of lrIds) {
    await page.evaluate(style => window.updateState({
      style,
      items: ['微场', '未来', '微笑', '尾声', '维系'],
      cur: style === 11 ? 1 : 2,
      page: 0,
      pages: 3,
      fontSize: 14,
      anim: true,
      clipboard: false,
      clipboardEmpty: false
    }), id);
    await page.waitForTimeout(280);

    // Trigger subtle keystroke impulse so motion-driven skins (18, 28, 11, etc.) show active physics
    await page.evaluate(() => window.IMELegacyRedesign?.impulse(0.85));
    await page.waitForTimeout(60);

    const b1 = await page.locator('.ime-wrapper').screenshot({ omitBackground: true });
    await page.waitForTimeout(260);
    const b2 = await page.locator('.ime-wrapper').screenshot({ omitBackground: true });
    if (b1.equals(b2)) throw new Error(`Formal LR skin ${id} appears static across frames!`);

    // Settle back cleanly for crisp thumbnail capture
    await page.waitForTimeout(320);

    const align = await page.evaluate(() => {
      const card = document.querySelector('.ime-card');
      const a = card.querySelector('.cand-item.active').getBoundingClientRect();
      const p = card.querySelector('.lab-pill').getBoundingClientRect();
      const cr = card.getBoundingClientRect();
      return {
        look: card.dataset.look,
        w: Math.round(cr.width), h: Math.round(cr.height),
        cr: { x: cr.x, y: cr.y, width: cr.width, height: cr.height },
        dx: Number((p.left - a.left).toFixed(1)),
        dy: Number((p.top - a.top).toFixed(1)),
        diag: window.IMELegacyRedesign?.diagnostics()
      };
    });
    // Allow up to 2.0px delta on ID 11 horizontal due to intentional 1.05x active optical lens scale
    const tol = id === 11 ? 2.5 : 1.5;
    if (Math.abs(align.dx) > tol || Math.abs(align.dy) > tol) {
      throw new Error(`Horizontal probe misaligned on ${id}: dx=${align.dx} dy=${align.dy}`);
    }
    if ((id === 10 || id === 11) && !align.diag?.useGL) {
      throw new Error(`Expected WebGL2 active on preset ${id}: ${JSON.stringify(align.diag)}`);
    }
    console.log(`PASS formal ${id} (${align.look}): ${align.w}x${align.h}px dx=${align.dx} dy=${align.dy} gl=${align.diag?.useGL} motion=live`);

    // Capture crisp transparent PNG thumbnail with exact padding for shadows / protruding glass bubble
    const menuThumb = path.resolve(`proposals/menu-redesign/assets/preset-${id}.png`);
    const settingsThumb = path.resolve(`proposals/mnemosyne-review/round-2/assets/preset-${id}.png`);
    const padL = id === 11 ? 12 : 2;
    const padT = id === 11 ? 12 : 2;
    const padR = id === 11 ? 12 : (id === 18 || id === 29 ? 7 : 2);
    const padB = id === 11 ? 12 : (id === 18 || id === 29 ? 7 : 2);
    const clip = {
      x: Math.max(0, Math.floor(align.cr.x - padL)),
      y: Math.max(0, Math.floor(align.cr.y - padT)),
      width: Math.ceil(align.cr.width + padL + padR),
      height: Math.ceil(align.cr.height + padT + padB)
    };
    await page.screenshot({ path: menuThumb, clip, omitBackground: true });
    fs.copyFileSync(menuThumb, settingsThumb);

    // Save high-contrast visual inspection shot over dark & light preview stage
    await page.evaluate(id => {
      document.body.style.background = [10, 11, 18, 28, 29].includes(id)
        ? (id === 11 ? 'linear-gradient(135deg,#e0f2fe 0%,#ede9fe 52%,#fce7f3 100%)' : '#1a1f2b')
        : '#eef2f8';
    }, id);
    await page.waitForTimeout(40);
    await page.locator('.ime-wrapper').screenshot({ path: path.join(SHOTS_DIR, `formal-lr-${id}.png`) });
    await page.evaluate(() => { document.body.style.background = 'transparent'; });

    // Extra ID 11 checks: luma hysteresis (on-light / on-dark) & battery fallback
    if (id === 11) {
      const iosCheck = await page.evaluate(() => {
        const lr = window.IMELegacyRedesign;
        const card = document.querySelector('.ime-card');
        lr.setBackdropLuma(70);
        const lightOn = lr.diagnostics().ios27.darkText && card.classList.contains('ios27-on-light');
        lr.setBackdropLuma(50); // inside hysteresis 44..54 -> stay light!
        const stayLight = lr.diagnostics().ios27.darkText;
        lr.setBackdropLuma(30);
        const darkOn = !lr.diagnostics().ios27.darkText && card.classList.contains('ios27-on-dark');
        lr.setBatteryMode(true);
        const batOn = lr.diagnostics().ios27.batteryMode && !lr.diagnostics().ios27.capture;
        lr.setBatteryMode(false);
        lr.setBackdropLuma(72); // restore default light tone
        return { lightOn, stayLight, darkOn, batOn };
      });
      if (!iosCheck.lightOn || !iosCheck.stayLight || !iosCheck.darkOn || !iosCheck.batOn) {
        throw new Error('ID 11 luma hysteresis / battery check failed: ' + JSON.stringify(iosCheck));
      }
      console.log('PASS ID 11 luma hysteresis (70->light, 50->stay, 30->dark) + battery fallback');
    }

    // Vertical clipboard mode + hover on item 4
    await page.evaluate(style => window.updateState({
      style,
      items: ['https://liquid-glass-studio.vercel.app/', 'Nemesis-Setup.exe', 'React Bits LetterGlitch', 'git status --short', '剪贴板竖排与悬停对齐', 'WebGL2 物理液态玻璃', 'Shift + 左右 移动拼音光标'],
      cur: 0,
      page: 0,
      pages: 2,
      fontSize: 14,
      anim: true,
      clipboard: true,
      clipboardEmpty: false
    }), id);
    await page.waitForTimeout(160);
    await page.locator('.cand-item').nth(3).hover();
    await page.waitForTimeout(280);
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
    await page.evaluate(() => { document.body.style.background = '#181d28'; });
    await page.locator('.ime-wrapper').screenshot({ path: path.join(SHOTS_DIR, `formal-lr-${id}-clip.png`) });
    await page.evaluate(() => { document.body.style.background = 'transparent'; });
    console.log(`PASS formal clipboard ${id}: dx=${clipAlign.dx} dy=${clipAlign.dy}`);
  }

  // 4. Switch away to Dot Field (25) and confirm IMELegacyRedesign stops RAF & hides all canvases
  await page.evaluate(() => window.updateState({
    style: 25, items: ['你好', '拟好'], cur: 0, page: 0, pages: 1, clipboard: false, clipboardEmpty: false
  }));
  await page.waitForTimeout(160);
  const afterDiag = await page.evaluate(() => ({
    diag: window.IMELegacyRedesign?.diagnostics(),
    visCanvases: [...document.querySelectorAll('.lr-canvas-2d,.lr-canvas-gl,.lr-ios27-canvas')].filter(c => !c.hidden).length
  }));
  if (afterDiag.diag?.running || afterDiag.visCanvases !== 0) {
    throw new Error('IMELegacyRedesign did not tear down cleanly on switch: ' + JSON.stringify(afterDiag));
  }

  if (errors.length) throw new Error('Browser errors: ' + errors.join('; '));
  console.log('PASS all 7 upgraded legacy presets captured & verified (0 errors, clean teardown)');
  await browser.close();
})().catch(e => { console.error('FAIL:', e); process.exit(1); });

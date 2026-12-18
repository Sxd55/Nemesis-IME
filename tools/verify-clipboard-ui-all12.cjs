// 全面验证全部 12 套正式预设在剪贴板竖排、键盘上下选词、鼠标悬停(pointerover)、以及切回横排拼音时的选框定位与布局稳定性。
const path = require('path');
const fs = require('fs');
const { chromium } = require('playwright');

const ROOT = path.resolve(__dirname, '..');
const HTML = 'file:///' + path.join(ROOT, 'cand_web.html').replace(/\\/g, '/');
const SHOTS = 'C:/Users/24122/.gemini/antigravity/brain/b5438709-456a-4bbc-a227-541922d8f6a5/shots';
fs.mkdirSync(SHOTS, { recursive: true });

const PRESETS = [8, 10, 11, 17, 18, 19, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34];
const ITEMS = [
  'http://127.0.0.1:876…',
  'PIPEA',
  'https://8.217.21.218…',
  '我需要你帮我做一个gif图片，内容是奶蛙…',
  'Trajectory ID: 2e8d9…',
  '我发送哦if',
  'Nemesis'
];

function assert(cond, msg) {
  if (!cond) { console.error('FAIL:', msg); process.exit(1); }
}

(async () => {
  const browser = await chromium.launch({ channel: 'msedge', headless: true });
  const page = await browser.newPage({ viewport: { width: 900, height: 600 }, deviceScaleFactor: 2 });
  const errors = [];
  page.on('pageerror', e => errors.push(String(e)));
  page.on('console', m => { if (m.type() === 'error') errors.push(m.text()); });

  await page.goto(HTML);
  await page.waitForTimeout(150);

  for (const id of PRESETS) {
    // 1. 打开竖排剪贴板，选中第 1 项
    await page.evaluate(({ id, items }) => {
      window.updateState({ items, cur: 0, style: id, fontSize: 14, pages: 2, page: 0, anim: false, clipboard: true, clipboardEmpty: false });
    }, { id, items: ITEMS });
    await page.waitForTimeout(90);

    // 2. 模拟键盘向下移动到第 3 项 (cur: 2)
    await page.evaluate(({ id, items }) => {
      window.updateState({ items, cur: 2, style: id, fontSize: 14, pages: 2, page: 0, anim: false, clipboard: true, clipboardEmpty: false });
    }, { id, items: ITEMS });
    await page.waitForTimeout(90);

    if (id === 25) {
      await page.locator('.ime-wrapper').screenshot({ path: path.join(SHOTS, 'clip-fix-25-key2.png') });
    }

    // 3. 先将鼠标移出面板，再悬停到第 5 项 (index 4) —— 复现原图 2 悬停/截图触发 updateIME({activeIndex}) 变横排的 exact 路径！
    await page.mouse.move(4, 4);
    await page.waitForTimeout(30);
    const item4 = page.locator('.cand-item').nth(4);
    await item4.hover();
    await page.waitForTimeout(120);

    const check = await page.evaluate((presetId) => {
      const card = document.querySelector('.ime-card');
      const items = [...document.querySelectorAll('.cand-item')].map(el => {
        const r = el.getBoundingClientRect();
        return { top: r.top, left: r.left, width: r.width, height: r.height, active: el.classList.contains('active') };
      });
      const cardRect = card.getBoundingClientRect();
      // 检测当前实际生效的高亮层
      const pill = document.querySelector('.lab-pill');
      const reviewFill = document.querySelector('.review-fill');
      const glassFill = document.querySelector('.glass-optic-fill');
      const oldHL = document.getElementById('hl');
      let hlRect = null, hlSource = 'item-active';
      const visibleRect = el => {
        if (!el || el.hidden) return null;
        const st = getComputedStyle(el);
        if (st.display === 'none' || st.visibility === 'hidden' || parseFloat(st.opacity) === 0) return null;
        const r = el.getBoundingClientRect();
        return r.width > 5 && r.height > 5 ? { top: r.top, left: r.left, width: r.width, height: r.height } : null;
      };
      if (presetId === 27) { hlRect = visibleRect(glassFill); hlSource = 'glass-optic-fill'; }
      else if (visibleRect(pill)) { hlRect = visibleRect(pill); hlSource = 'lab-pill'; }
      else if (card.classList.contains('use-hl') && visibleRect(oldHL)) { hlRect = visibleRect(oldHL); hlSource = 'old-hl'; }
      else {
        const act = items.find(i => i.active);
        hlRect = act ? { top: act.top, left: act.left, width: act.width, height: act.height } : null;
      }
      const dotCanvas = document.querySelector('.dot-field-canvas');
      const dotCanvasRect = (dotCanvas && !dotCanvas.hidden) ? dotCanvas.getBoundingClientRect() : null;
      return {
        hasClipClass: card.classList.contains('clip-panel'),
        hasBadge: !!card.querySelector('.clip-badge'),
        cardHeight: cardRect.height,
        cardWidth: cardRect.width,
        items,
        activeIndex: items.findIndex(i => i.active),
        hlRect,
        hlSource,
        dotCanvasHeight: dotCanvasRect ? dotCanvasRect.height : null,
      };
    }, id);

    assert(check.hasClipClass, `preset ${id}: lost .clip-panel after hover!`);
    assert(check.hasBadge, `preset ${id}: missing .clip-badge after hover!`);
    assert(check.activeIndex === 4, `preset ${id}: expected activeIndex 4 after hover, got ${check.activeIndex}`);
    assert(check.items[0].top < check.items[1].top && check.items[1].top < check.items[4].top && check.items[4].top < check.items[6].top,
           `preset ${id}: items are NOT stacked vertically after hover! tops=${check.items.map(i=>Math.round(i.top)).join(',')}`);
    assert(check.hlRect !== null, `preset ${id}: highlight element (${check.hlSource}) missing/invisible`);
    const targetItem = check.items[4];
    const dy = Math.abs(check.hlRect.top - targetItem.top);
    const dh = Math.abs(check.hlRect.height - targetItem.height);
    assert(dy <= 2.5 && dh <= 3.5,
           `preset ${id} (${check.hlSource}): highlight misaligned! hl=(top:${check.hlRect.top.toFixed(1)},h:${check.hlRect.height.toFixed(1)}) vs item4=(top:${targetItem.top.toFixed(1)},h:${targetItem.height.toFixed(1)})`);
    if (id === 25) {
      assert(Math.abs(check.dotCanvasHeight - check.cardHeight) <= 2,
             `preset 25 dot-field canvas height (${check.dotCanvasHeight}) != cardHeight (${check.cardHeight})`);
      await page.locator('.ime-wrapper').screenshot({ path: path.join(SHOTS, 'clip-fix-25-hover4.png') });
    }
    if ([11, 17, 26, 27, 28, 29].includes(id)) {
      await page.locator('.ime-wrapper').screenshot({ path: path.join(SHOTS, `clip-fix-${id}-hover4.png`) });
    }

    // 4. 切回普通拼音横排，确认恢复横排且不再残余 clip-panel / clip-badge
    await page.evaluate(({ id }) => {
      window.updateState({ items: ['你好', '拟好', '你号', '打开VSCode'], cur: 1, style: id, fontSize: 14, pages: 1, page: 0, anim: false, clipboard: false, clipboardEmpty: false });
    }, { id });
    await page.waitForTimeout(80);
    const back = await page.evaluate(() => {
      const card = document.querySelector('.ime-card');
      const items = [...document.querySelectorAll('.cand-item')].map(el => el.getBoundingClientRect());
      return {
        hasClipClass: card.classList.contains('clip-panel'),
        hasBadge: !!card.querySelector('.clip-badge'),
        sameRow: items.length >= 2 && Math.abs(items[0].top - items[1].top) <= 3 && items[1].left > items[0].left,
      };
    });
    assert(!back.hasClipClass && !back.hasBadge && back.sameRow, `preset ${id}: failed to restore horizontal pinyin layout`);
    console.log(`PASS preset ${id}: vertical clipboard + hover(idx=4) + ${check.hlSource} aligned (dy=${dy.toFixed(1)}px) + horizontal restore`);
  }

  assert(errors.length === 0, `console/page errors: ${JSON.stringify(errors)}`);
  console.log(`PASS ALL ${PRESETS.length} PRESETS clipboard vertical highlight & hover regression`);
  await browser.close();
})();

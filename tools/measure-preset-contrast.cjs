// 12 套正式预设可读性测量（WCAG 对比度）：用截图像素统计文字与背景的实际颜色，
// 不依赖 CSS 计算值（渐变、WebGL、混合模式都能覆盖）。只读，不改任何预设。
const { chromium } = require(process.cwd() + '/node_modules/playwright');
const { pathToFileURL } = require('node:url');
const path = require('node:path');
(async () => {
  const browser = await chromium.launch({ channel: 'msedge', headless: true });
  const page = await browser.newPage({ viewport: { width: 900, height: 260 }, deviceScaleFactor: 2 });
  await page.goto(pathToFileURL(path.resolve('cand_web.html')).href);
  await page.waitForTimeout(300);
  const ids = [8, 10, 11, 17, 18, 19, 21, 25, 26, 27, 28, 29];
  const names = await page.evaluate(() => Object.fromEntries(window.IMEPresets.map(p => [p.id, p.name])));
  const rows = [];
  for (const id of ids) {
    await page.evaluate(id => window.updateState({ style: id, items: ['输入法', '书写', '树木', '数据', '属性'], cur: 0, page: 0, pages: 1, fontSize: 14, anim: false }), id);
    await page.waitForTimeout(700);
    const boxes = await page.$$eval('.cand-item', els => els.slice(0, 2).map(e => { const t = e.querySelector('.cand-text,.cand-word') || e; const r = t.getBoundingClientRect(); return { x: r.x, y: r.y, w: r.width, h: r.height }; }));
    const result = { id, name: names[id] };
    for (const [key, box] of [['selected', boxes[0]], ['normal', boxes[1]]]) {
      if (!box) continue;
      const buf = await page.screenshot({ clip: { x: box.x, y: box.y, width: Math.max(1, box.w), height: Math.max(1, box.h) } });
      const px = await page.evaluate(async b64 => {
        const img = new Image(); img.src = 'data:image/png;base64,' + b64; await img.decode();
        const c = document.createElement('canvas'); c.width = img.width; c.height = img.height;
        const g = c.getContext('2d'); g.drawImage(img, 0, 0); const d = g.getImageData(0, 0, c.width, c.height).data;
        const lum = (r, gg, b) => { const f = v => { v /= 255; return v <= .03928 ? v / 12.92 : ((v + .055) / 1.055) ** 2.4; }; return .2126 * f(r) + .7152 * f(gg) + .0722 * f(b); };
        const list = []; for (let i = 0; i < d.length; i += 4) list.push([lum(d[i], d[i + 1], d[i + 2]), d[i], d[i + 1], d[i + 2]]);
        list.sort((a, b) => a[0] - b[0]);
        // 背景取占多数的像素（中位附近），文字取与背景反差最大的 5% 像素均值
        const mid = list[Math.floor(list.length / 2)][0];
        const n = Math.max(1, Math.floor(list.length * .05));
        const dark = list.slice(0, n), light = list.slice(-n);
        const avg = a => a.reduce((s, x) => s + x[0], 0) / a.length;
        const bg = mid, fg = Math.abs(avg(dark) - mid) > Math.abs(avg(light) - mid) ? avg(dark) : avg(light);
        const hi = Math.max(bg, fg), lo = Math.min(bg, fg);
        return Math.round(((hi + .05) / (lo + .05)) * 100) / 100;
      }, buf.toString('base64'));
      result[key] = px;
    }
    rows.push(result);
  }
  console.log(JSON.stringify(rows, null, 1));
  await browser.close();
})().catch(e => { console.error(e); process.exit(1); });

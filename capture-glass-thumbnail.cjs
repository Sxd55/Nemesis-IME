const { chromium } = require('@playwright/test');
const { pathToFileURL } = require('node:url');
const path = require('node:path');

(async () => {
  const browser = await chromium.launch({ channel: 'msedge', headless: true });
  const page = await browser.newPage({ viewport: { width: 920, height: 260 }, deviceScaleFactor: 2 });
  await page.goto(pathToFileURL(path.resolve('proposals/fractal-edge-review/round-6/glass.html')).href);
  await page.evaluate(() => window.updateState({ style: 17, items: ['你好','拟好','你号','四','时','十','+'], cur: 2, page: 0, pages: 1, fontSize: 14, anim: false }));
  await page.waitForTimeout(120);
  await page.locator('.ime-wrapper').screenshot({ path: path.resolve('proposals/menu-redesign/assets/preset-27.png'), omitBackground: false });
  await browser.close();
})().catch(error => { console.error(error); process.exit(1); });

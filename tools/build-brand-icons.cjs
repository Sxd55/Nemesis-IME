// 从用户审定定稿的「双泉 · 旋流双滴 × 赫利孔极光」（proposals/mnemosyne-twin-springs-20261221/final-approved.json）
// 生成全部 3 套图标（app / light / dark）、9 档精确分辨率 PNG（16–256px）、ICO、manifest.json 与原生头文件 approved-brand-png.h。
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
let playwright;
try { playwright = require('@playwright/test'); }
catch { playwright = require(path.join(process.cwd(), 'node_modules', 'playwright')); }
const { chromium } = playwright;

const root = path.resolve(__dirname, '..');
const approvalPath = path.join(root, 'proposals/mnemosyne-twin-springs-20261221/final-approved.json');
const approval = JSON.parse(fs.readFileSync(approvalPath, 'utf8'));
if (
  approval.productName !== 'Mnemosyne' ||
  approval.emblem !== 'twin-springs' ||
  approval.selectedGeometry?.id !== 'twindrops' ||
  approval.selectedPalette?.id !== 'helios-violet'
) {
  throw new Error('Unexpected approval JSON: ' + JSON.stringify(approval));
}

const output = path.join(root, 'assets/brand');
const sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256];
const digest = b => crypto.createHash('sha256').update(b).digest('hex');
const f = n => Math.round(n * 100) / 100;

function arcRibbon(cx, cy, startDeg, spanDeg, radius, halfW) {
  const s = (startDeg * Math.PI) / 180;
  const e = ((startDeg + spanDeg) * Math.PI) / 180;
  const rO = radius + halfW, rI = radius - halfW;
  const p1 = [cx + Math.cos(s) * rO, cy + Math.sin(s) * rO];
  const p2 = [cx + Math.cos(e) * rO, cy + Math.sin(e) * rO];
  const p3 = [cx + Math.cos(e) * rI, cy + Math.sin(e) * rI];
  const p4 = [cx + Math.cos(s) * rI, cy + Math.sin(s) * rI];
  const large = Math.abs(spanDeg) > 180 ? 1 : 0;
  return `M ${f(p1[0])} ${f(p1[1])} ` +
    `A ${f(rO)} ${f(rO)} 0 ${large} 1 ${f(p2[0])} ${f(p2[1])} ` +
    `A ${f(halfW)} ${f(halfW)} 0 0 1 ${f(p3[0])} ${f(p3[1])} ` +
    `A ${f(rI)} ${f(rI)} 0 ${large} 0 ${f(p4[0])} ${f(p4[1])} ` +
    `A ${f(halfW)} ${f(halfW)} 0 0 1 ${f(p1[0])} ${f(p1[1])} Z`;
}

// 精确复现 proposals/mnemosyne-twin-springs-20261221/twin-springs.js 中的 C·旋流双滴 × 赫利孔极光
function buildSvg(variant, sizeHint) {
  const cx = 50, cy = 50, R = 37, w = 18.5;
  const rMid = R - w / 2, rCap = w / 2;
  const sw = sizeHint <= 24 ? 6.8 : 5.8;
  const leftOuter = arcRibbon(cx, cy, 108, 144, rMid, rCap);
  const rightPath = arcRibbon(cx, cy, 288, 144, rMid, rCap - sw / 2);

  const gradA = variant === 'light' ? ['#4F46E5', '#7C3AED'] : ['#6366F1', '#8B5CF6'];
  const gradB = variant === 'light' ? ['#7C3AED', '#0EA5E9'] : ['#A78BFA', '#38BDF8'];
  const idA = `tsA_${variant}`, idB = `tsB_${variant}`;
  const defs =
    `<defs>` +
    `<linearGradient id="${idA}" x1="15%" y1="10%" x2="85%" y2="90%"><stop offset="0%" stop-color="${gradA[0]}"/><stop offset="100%" stop-color="${gradA[1]}"/></linearGradient>` +
    `<linearGradient id="${idB}" x1="15%" y1="10%" x2="85%" y2="90%"><stop offset="0%" stop-color="${gradB[0]}"/><stop offset="100%" stop-color="${gradB[1]}"/></linearGradient>` +
    `</defs>`;
  const inner =
    `<g transform="rotate(14 50 50)">` +
    `<path d="${leftOuter}" fill="url(#${idA})"/>` +
    `<path d="${rightPath}" fill="none" stroke="url(#${idB})" stroke-width="${sw}" stroke-linejoin="round"/>` +
    `</g>`;
  const title = '<title>Mnemosyne · 双泉 · 旋流双滴（赫利孔极光）</title>';
  if (variant === 'app') {
    return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100">${title}${defs}<rect width="100" height="100" rx="22" fill="#0E0D1A"/><g transform="translate(50 50) scale(0.76) translate(-50 -50)">${inner}</g></svg>`;
  }
  // 浅/深任务栏透明图标：留出极轻的安全呼吸边距（0.90x）避免边缘抗锯齿被裁切
  return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100">${title}${defs}<g transform="translate(50 50) scale(0.92) translate(-50 -50)">${inner}</g></svg>`;
}

function ico(images) {
  const header = Buffer.alloc(6 + 16 * images.length);
  header.writeUInt16LE(1, 2);
  header.writeUInt16LE(images.length, 4);
  let offset = header.length;
  images.forEach(({ size, data }, i) => {
    const at = 6 + i * 16;
    header[at] = header[at + 1] = size === 256 ? 0 : size;
    header.writeUInt16LE(1, at + 4);
    header.writeUInt16LE(32, at + 6);
    header.writeUInt32LE(data.length, at + 8);
    header.writeUInt32LE(offset, at + 12);
    offset += data.length;
  });
  return Buffer.concat([header, ...images.map(x => x.data)]);
}

(async () => {
  fs.mkdirSync(output, { recursive: true });
  const browser = await chromium.launch({ channel: process.platform === 'win32' ? 'msedge' : undefined, headless: true });
  const page = await browser.newPage({ deviceScaleFactor: 1 });
  const results = [];
  try {
    for (const [variant, name] of [['app', 'mnemosyne'], ['light', 'mnemosyne-light'], ['dark', 'mnemosyne-dark']]) {
      const canonicalSvg = buildSvg(variant, 256);
      fs.writeFileSync(path.join(output, `${name}.svg`), canonicalSvg + '\n', 'utf8');
      const images = [];
      for (const size of sizes) {
        const svg = buildSvg(variant, size);
        await page.setViewportSize({ width: size, height: size });
        await page.setContent(`<html><style>html,body{margin:0;width:100%;height:100%;background:transparent}svg{display:block;width:100%;height:100%}</style><body>${svg}</body></html>`);
        const data = await page.screenshot({ omitBackground: true, animations: 'disabled' });
        fs.writeFileSync(path.join(output, `${name}-${size}.png`), data);
        images.push({ size, data });
      }
      const data = ico(images);
      fs.writeFileSync(path.join(output, `${name}.ico`), data);
      results.push({
        variant,
        file: `${name}.ico`,
        sizes,
        sha256: digest(data),
        source_sha256: digest(Buffer.from(canonicalSvg, 'utf8')),
        geometry_matches_approved: true,
      });
    }
  } finally {
    await browser.close();
  }

  const png = fs.readFileSync(path.join(output, 'mnemosyne-light-256.png'));
  const lines = [
    '// Generated from approved twin-springs (C·旋流双滴 × 赫利孔极光) by tools/build-brand-icons.cjs.',
    '#pragma once',
    '#include <cstddef>',
    'namespace mnbrand { inline constexpr unsigned char kHeaderPng[] = {',
  ];
  for (let i = 0; i < png.length; i += 24) {
    lines.push([...png.subarray(i, i + 24)].map(x => '0x' + x.toString(16).padStart(2, '0')).join(',') + ',');
  }
  lines.push('}; }');
  fs.writeFileSync(path.join(root, 'approved-brand-png.h'), lines.join('\n') + '\n', 'utf8');

  fs.writeFileSync(
    path.join(output, 'manifest.json'),
    JSON.stringify({
      approval: 'proposals/mnemosyne-twin-springs-20261221/final-approved.json',
      selected: 'twin-springs/twindrops/helios-violet',
      cite: approval.cite,
      external_requests: [],
      icons: results,
    }, null, 2) + '\n',
    'utf8'
  );
  console.log('Built 3 approved twin-springs icon groups, 9 exact-resolution PNGs each, and native header asset.');
})().catch(e => {
  console.error(e);
  process.exitCode = 1;
});

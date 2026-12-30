'use strict';
// 单一权威缩略图捕获脚本：从正式 cand_web.html 统一重捕全部 16 套留用预设的纯透明 RGBA PNG（已移除 27 液态光学）。
// 输出同步写入 proposals/menu-redesign/assets/ 与 proposals/mnemosyne-review/round-2/assets/，
// 并在落盘后自动执行四角透明与零白角像素级硬校验。
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const { pathToFileURL } = require('url');
const { chromium } = require(path.join(process.cwd(), 'node_modules', 'playwright'));

const MENU_DIR = path.resolve('proposals/menu-redesign/assets');
const SETTINGS_DIR = path.resolve('proposals/mnemosyne-review/round-2/assets');
fs.mkdirSync(MENU_DIR, { recursive: true });
fs.mkdirSync(SETTINGS_DIR, { recursive: true });

// 16 套保留预设的统一抓图配置（全部 fontSize=14、5 词均衡比例、含翻页标识；已删除 27 液态光学）
const PRESET_SPECS = [
  { id: 35, name: '赫利孔极光液', items: ['双泉', '记忆之泉', '遗忘之泉', '赫利孔', '旋流'], cur: 0, pages: 4 },
  { id: 8,  name: '字符故障',     items: ['微场', '未来', '微笑', '尾声', '维系'], cur: 2, pages: 3 },
  { id: 10, name: '分形脉冲',     items: ['微场', '未来', '微笑', '尾声', '维系'], cur: 2, pages: 3 },
  { id: 11, name: '液态玻璃',     items: ['微场', '未来', '微笑', '尾声', '维系'], cur: 1, pages: 3 },
  { id: 17, name: '酸性切片',     items: ['微场', '未来', '微笑', '尾声', '维系'], cur: 0, pages: 3 },
  { id: 18, name: '波普艺术',     items: ['微场', '未来', '微笑', '尾声', '维系'], cur: 2, pages: 3 },
  { id: 19, name: '合成波',       items: ['微场', '未来', '微笑', '尾声', '维系'], cur: 2, pages: 3 },
  { id: 25, name: 'Dot Field',    items: ['你好', '拟好', '你号', '霓好', '泥蒿'], cur: 0, pages: 3 },
  { id: 26, name: 'Micro Slats',  items: ['你好', '拟好', '输入法', '光栅', '微板'], cur: 2, pages: 3 },
  { id: 28, name: '电子墨水屏',   items: ['微场', '未来', '微笑', '尾声', '维系'], cur: 2, pages: 3 },
  { id: 29, name: '瑞士网格',     items: ['微场', '未来', '微笑', '尾声', '维系'], cur: 2, pages: 3 },
  { id: 30, name: '磁针场',       items: ['响应式', '响应', '响声', '想说', '详述'], cur: 2, pages: 3 },
  { id: 31, name: '有序抖动场',   items: ['响应式', '响应', '响声', '想说', '详述'], cur: 2, pages: 3 },
  { id: 32, name: '水下焦散',     items: ['响应式', '响应', '响声', '想说', '详述'], cur: 2, pages: 3 },
  { id: 33, name: '测绘等高线',   items: ['响应式', '响应', '响声', '想说', '详述'], cur: 2, pages: 3 },
  { id: 34, name: '半调印刷',     items: ['响应式', '响应', '响声', '想说', '详述'], cur: 2, pages: 3 },
];

// 纯标准库 CRC32 / PNG 编解码工具，实现无损紧致透明裁剪与像素验收
const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
    t[n] = c >>> 0;
  }
  return t;
})();

function crc32(buf) {
  let c = 0xffffffff;
  for (let i = 0; i < buf.length; i++) c = CRC_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}

function makeChunk(type, data) {
  const lenBuf = Buffer.alloc(4);
  lenBuf.writeUInt32BE(data.length, 0);
  const typeBuf = Buffer.from(type, 'ascii');
  const crcBuf = Buffer.alloc(4);
  crcBuf.writeUInt32BE(crc32(Buffer.concat([typeBuf, data])), 0);
  return Buffer.concat([lenBuf, typeBuf, data, crcBuf]);
}

function decodeRgbaPng(buf) {
  if (!buf.subarray(0, 8).equals(Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]))) {
    throw new Error('无效 PNG 文件头');
  }
  let pos = 8, ihdr = null;
  const idat = [];
  while (pos < buf.length) {
    const len = buf.readUInt32BE(pos);
    const type = buf.toString('ascii', pos + 4, pos + 8);
    const data = buf.subarray(pos + 8, pos + 8 + len);
    pos += 12 + len;
    if (type === 'IHDR') {
      ihdr = { w: data.readUInt32BE(0), h: data.readUInt32BE(4), bd: data[8], ct: data[9], interlace: data[12] };
    } else if (type === 'IDAT') {
      idat.push(data);
    } else if (type === 'IEND') {
      break;
    }
  }
  if (!ihdr || ihdr.ct !== 6 || ihdr.bd !== 8 || ihdr.interlace !== 0) {
    throw new Error(`期望 8-bit RGBA PNG，实际: ${JSON.stringify(ihdr)}`);
  }
  const { w, h } = ihdr;
  const raw = zlib.inflateSync(Buffer.concat(idat));
  const bpp = 4, stride = w * bpp;
  const recon = Buffer.alloc(h * stride);
  const paeth = (a, b, c) => {
    const p = a + b - c;
    const pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c);
    return (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
  };
  let ip = 0;
  for (let y = 0; y < h; y++) {
    const ft = raw[ip++];
    const rs = y * stride, ps = (y - 1) * stride;
    for (let i = 0; i < stride; i++) {
      const x = raw[ip + i];
      const a = i >= bpp ? recon[rs + i - bpp] : 0;
      const b = y > 0 ? recon[ps + i] : 0;
      const c = (y > 0 && i >= bpp) ? recon[ps + i - bpp] : 0;
      let v = x;
      if (ft === 1) v = (x + a) & 255;
      else if (ft === 2) v = (x + b) & 255;
      else if (ft === 3) v = (x + ((a + b) >> 1)) & 255;
      else if (ft === 4) v = (x + paeth(a, b, c)) & 255;
      recon[rs + i] = v;
    }
    ip += stride;
  }
  return { w, h, ct: ihdr.ct, rgba: recon };
}

function encodeRgbaPng(w, h, rgba) {
  const sig = Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]);
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0);
  ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8; // bit depth
  ihdr[9] = 6; // RGBA
  ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;

  const stride = w * 4;
  const raw = Buffer.alloc(h * (stride + 1));
  for (let y = 0; y < h; y++) {
    const dst = y * (stride + 1);
    raw[dst] = 1; // Sub filter 压缩更紧凑
    const src = y * stride;
    for (let i = 0; i < stride; i++) {
      const cur = rgba[src + i];
      const left = i >= 4 ? rgba[src + i - 4] : 0;
      raw[dst + 1 + i] = (cur - left) & 255;
    }
  }
  const compressed = zlib.deflateSync(raw, { level: 9 });
  return Buffer.concat([sig, makeChunk('IHDR', ihdr), makeChunk('IDAT', compressed), makeChunk('IEND', Buffer.alloc(0))]);
}

// 紧致透明裁切：按可见像素包围盒保留纯净透明外框（确保 4 个顶点与外圈严格 α=0，且绝不裁断本体或硬阴影）
function tightTransparentCrop(pngBuf, alphaThreshold = 4, outerMarginPx = 4) {
  const { w, h, rgba } = decodeRgbaPng(pngBuf);
  let minX = w, minY = h, maxX = -1, maxY = -1;
  for (let y = 0; y < h; y++) {
    const row = y * w * 4;
    for (let x = 0; x < w; x++) {
      const a = rgba[row + x * 4 + 3];
      if (a > alphaThreshold) {
        if (x < minX) minX = x;
        if (x > maxX) maxX = x;
        if (y < minY) minY = y;
        if (y > maxY) maxY = y;
      }
    }
  }
  if (maxX < minX || maxY < minY) {
    throw new Error('截屏结果全透明，未检测到候选窗像素');
  }
  const contentW = maxX - minX + 1;
  const contentH = maxY - minY + 1;
  const outW = contentW + outerMarginPx * 2;
  const outH = contentH + outerMarginPx * 2;
  const out = Buffer.alloc(outW * outH * 4, 0);

  for (let y = 0; y < contentH; y++) {
    const srcOff = ((minY + y) * w + minX) * 4;
    const dstOff = ((y + outerMarginPx) * outW + outerMarginPx) * 4;
    rgba.copy(out, dstOff, srcOff, srcOff + contentW * 4);
  }

  // 对最外 2px 过渡边做柔和归零淡出，杜绝超长柔影在紧致裁切边界留下突兀台阶
  const fadeRing = Math.min(4, outerMarginPx);
  for (let y = 0; y < outH; y++) {
    for (let x = 0; x < outW; x++) {
      const dEdge = Math.min(x, y, outW - 1 - x, outH - 1 - y);
      if (dEdge < outerMarginPx) {
        const idx = (y * outW + x) * 4;
        out[idx] = 0; out[idx + 1] = 0; out[idx + 2] = 0; out[idx + 3] = 0;
      } else if (dEdge < outerMarginPx + fadeRing) {
        const idx = (y * outW + x) * 4;
        const a = out[idx + 3];
        // 仅柔和衰减低透明度柔影边缘，不损伤任何实心本体/硬阴影像素（a >= 180）
        if (a > 0 && a < 80) {
          const factor = (dEdge - outerMarginPx + 1) / (fadeRing + 1);
          out[idx + 3] = Math.round(a * factor);
        }
      }
    }
  }
  return encodeRgbaPng(outW, outH, out);
}

// 像素验收：返回诊断摘要，不达标直接抛错
function auditPng(id, pngBuf) {
  const { w, h, ct, rgba } = decodeRgbaPng(pngBuf);
  const px = (x, y) => {
    const o = (y * w + x) * 4;
    return [rgba[o], rgba[o + 1], rgba[o + 2], rgba[o + 3]];
  };
  const corners = { tl: px(0, 0), tr: px(w - 1, 0), bl: px(0, h - 1), br: px(w - 1, h - 1) };
  for (const [k, c] of Object.entries(corners)) {
    if (c[3] !== 0) throw new Error(`preset-${id} 顶点 ${k} alpha=${c[3]} != 0`);
  }
  let whiteCorner = 0, opqCorner = 0;
  for (const yr of [[0, 4], [h - 4, h]]) {
    for (const xr of [[0, 4], [w - 4, w]]) {
      for (let y = yr[0]; y < yr[1]; y++) {
        for (let x = xr[0]; x < xr[1]; x++) {
          const [r, g, b, a] = px(x, y);
          if (a >= 200 && r >= 240 && g >= 240 && b >= 240) whiteCorner++;
          if (a >= 200) opqCorner++;
        }
      }
    }
  }
  if (whiteCorner > 0 || opqCorner > 0) {
    throw new Error(`preset-${id} 四角 4x4 存在不透明像素: white=${whiteCorner}, opq=${opqCorner}`);
  }
  return { id, w, h, ct, bytes: pngBuf.length, ...corners };
}

(async () => {
  const browser = await chromium.launch({
    channel: 'msedge',
    headless: true,
    args: ['--enable-unsafe-swiftshader']
  });
  const page = await browser.newPage({ viewport: { width: 1120, height: 360 }, deviceScaleFactor: 2 });
  const errors = [];
  page.on('pageerror', e => errors.push('pageerror: ' + String(e)));
  page.on('console', m => { if (m.type() === 'error') errors.push('console: ' + m.text()); });

  await page.goto(pathToFileURL(path.resolve('cand_web.html')).href, { waitUntil: 'load' });
  await page.waitForTimeout(260);

  // 注入抓图专用轻度收敛样式：仅让超长模糊外影在合理边距内干净消散、同时保证 ID 27 液态光学胶囊严格裁切、绝不改动本体材质与硬阴影
  await page.addStyleTag({
    content: `
      html, body { background: transparent !important; }
      #stage { padding: 48px !important; }
      .ime-wrapper { margin: 0 !important; }
      body.lab-composed .ime-card[data-look="ds-ether"] {
        box-shadow: 0 3px 8px rgba(7, 6, 18, .36) !important;
      }
      body.lab-composed .ime-card[data-look="micro-slats"] {
        box-shadow: 0 3px 9px rgba(0, 0, 0, .62), 0 0 8px rgba(168, 85, 247, .34) !important;
      }
      body.lab-composed .ime-card[data-look="lr-letterglitch"] {
        box-shadow: 0 3px 8px rgba(0, 0, 0, .44), inset 0 1px 0 rgba(97, 220, 163, .16) !important;
      }
      body.lab-composed .ime-card[data-look="lr-synth-hyper"] {
        box-shadow: 0 0 0 1px rgba(46, 242, 255, .24), 0 3px 8px rgba(8, 2, 22, .46) !important;
      }
      body.lab-composed .ime-card[data-look="lr-eink-rm"] {
        box-shadow: 0 0 0 1px #9e9688, inset 0 1px 3px rgba(0, 0, 0, .16), 0 3px 7px rgba(0, 0, 0, .20) !important;
      }
      body.lab-composed .ime-card[data-look="lr-fractal-light"] {
        box-shadow: 0 3px 8px rgba(130, 90, 185, .22) !important;
      }
      /* ID 27 液态光学：仅在圆角胶囊内显示 WebGL2 折射光景，胶囊外严格 100% 透明 */
      .glass-optic-surface, .glass-optic-fill {
        overflow: hidden !important;
        box-shadow:
          0 0 2px 1px rgba(255, 255, 255, .42) inset,
          0 0 10px 3px rgba(255, 255, 255, .18) inset,
          0 3px 9px rgba(10, 22, 46, .28) !important;
      }
    `
  });

  // 为 ID 27 液态光学准备一张离屏高颜值折射场景纹理（只供 WebGL2 胶囊内折射采样，绝不画到页面背景）
  await page.evaluate(async () => {
    const c = document.createElement('canvas');
    c.width = 1120;
    c.height = 360;
    const ctx = c.getContext('2d');
    const bg = ctx.createLinearGradient(0, 0, c.width, c.height);
    bg.addColorStop(0.0, '#12284d');
    bg.addColorStop(0.28, '#1e426c');
    bg.addColorStop(0.58, '#17345e');
    bg.addColorStop(1.0, '#0f2344');
    ctx.fillStyle = bg;
    ctx.fillRect(0, 0, c.width, c.height);

    // 折射高光彩斑与斜向光学细线（经 WebGL2 透镜色散后会呈现细腻彩虹光晕）
    const blobs = [
      { x: 115, y: 76, r: 120, c0: 'rgba(195,224,96,0.92)', c1: 'rgba(92,165,120,0)' },
      { x: 255, y: 82, r: 130, c0: 'rgba(108,182,255,0.68)', c1: 'rgba(42,108,220,0)' },
      { x: 405, y: 74, r: 118, c0: 'rgba(244,114,182,0.58)', c1: 'rgba(99,102,241,0)' },
      { x: 540, y: 80, r: 140, c0: 'rgba(56,189,248,0.64)', c1: 'rgba(14,116,144,0)' }
    ];
    for (const b of blobs) {
      const g = ctx.createRadialGradient(b.x, b.y, 8, b.x, b.y, b.r);
      g.addColorStop(0, b.c0);
      g.addColorStop(1, b.c1);
      ctx.fillStyle = g;
      ctx.fillRect(b.x - b.r, b.y - b.r, b.r * 2, b.r * 2);
    }
    ctx.strokeStyle = 'rgba(255,255,255,0.16)';
    ctx.lineWidth = 1.2;
    for (let x = -200; x < c.width + 200; x += 14) {
      ctx.beginPath();
      ctx.moveTo(x, 0);
      ctx.lineTo(x - 160, c.height);
      ctx.stroke();
    }
    const img = new Image();
    img.src = c.toDataURL('image/png');
    await img.decode();
    window.__thumbGlassScene = img;
  });

  const report = [];
  for (const spec of PRESET_SPECS) {
    await page.evaluate(s => {
      window.dispatchEvent(new CustomEvent('ime-host-visibility', { detail: true }));
      window.updateState({
        style: s.id,
        items: s.items,
        cur: s.cur,
        page: 0,
        pages: s.pages,
        fontSize: 14,
        anim: true,
        clipboard: false,
        clipboardEmpty: false,
        narrowVertical: false
      });
    }, spec);
    await page.waitForTimeout(260);

    // 针对 27 液态光学：注入离屏折射纹理，让生产级 WebGL2 色散玻璃在纯透明背景上渲染到圆角胶囊内
    if (spec.id === 27) {
      await page.evaluate(() => {
        window.IMEGlassDesktopSource = window.__thumbGlassScene;
        window.IMEGlassSurface?.setBackdropLuma?.(28); // 深色背景保持高对比度白字
        window.dispatchEvent(new Event('ime-glass-source'));
      });
      await page.waitForTimeout(220);
      const liveOk = await page.evaluate(() => {
        const d = window.liveGlassDiagnostics?.();
        const wrap = document.querySelector('.ime-wrapper');
        return { draws: d?.draws || 0, mode: d?.mode, liveClass: wrap?.classList.contains('live-refraction') };
      });
      if (!liveOk.liveClass || liveOk.draws < 1) {
        throw new Error(`ID 27 液态光学未进入 WebGL2 实时折射渲染态: ${JSON.stringify(liveOk)}`);
      }
    }

    // 针对 11 液态玻璃：确保明背景态下高对比深色字 + WebGL2 渲染就绪
    if (spec.id === 11) {
      await page.evaluate(() => {
        window.IMELegacyRedesign?.setBackdropLuma?.(74);
      });
      await page.waitForTimeout(160);
    }

    // 计算带充足安全边距的包围盒（ID 11 含突出水滴画布，ID 27 含 glass-optic-surface）
    const box = await page.evaluate(id => {
      const card = document.querySelector('.ime-card');
      const cr = card.getBoundingClientRect();
      let left = cr.left, top = cr.top, right = cr.right, bottom = cr.bottom;
      if (id === 11) {
        const c = document.querySelector('.lr-ios27-canvas');
        if (c) {
          const r = c.getBoundingClientRect();
          left = Math.min(left, r.left); top = Math.min(top, r.top);
          right = Math.max(right, r.right); bottom = Math.max(bottom, r.bottom);
        }
      } else if (id === 27) {
        for (const el of document.querySelectorAll('.glass-optic-surface, .glass-optic-fill')) {
          const r = el.getBoundingClientRect();
          left = Math.min(left, r.left); top = Math.min(top, r.top);
          right = Math.max(right, r.right); bottom = Math.max(bottom, r.bottom);
        }
      }
      const pad = 28;
      return {
        x: Math.max(0, Math.floor(left - pad)),
        y: Math.max(0, Math.floor(top - pad)),
        width: Math.ceil(right - left + pad * 2),
        height: Math.ceil(bottom - top + pad * 2)
      };
    }, spec.id);

    const rawBuf = await page.screenshot({ clip: box, omitBackground: true });
    // 不同预设匹配最优透明留白与阈值：保留硬阴影(18/29)与柔和立体影，四周外缘严格归零 α=0
    const alphaThresh = [11, 25, 26, 35, 8, 10, 19, 28].includes(spec.id) ? 8 : 3;
    const cleanBuf = tightTransparentCrop(rawBuf, alphaThresh, 4);
    const diag = auditPng(spec.id, cleanBuf);

    const menuPath = path.join(MENU_DIR, `preset-${spec.id}.png`);
    const settingsPath = path.join(SETTINGS_DIR, `preset-${spec.id}.png`);
    fs.writeFileSync(menuPath, cleanBuf);
    fs.writeFileSync(settingsPath, cleanBuf);
    report.push({ ...diag, name: spec.name });
  }

  if (errors.length) {
    throw new Error('捕获过程中发生页面错误: ' + errors.join('; '));
  }

  console.log(`PASS: Captured & audited all ${report.length} transparent RGBA thumbnails (0 white corners, 0 errors):`);
  for (const r of report) {
    console.log(
      `  ID=${String(r.id).padStart(2)} (${r.name.padEnd(11)}) | ${String(r.w).padStart(4)}x${String(r.h).padEnd(3)} | ct=${r.ct} | ${String(r.bytes).padStart(6)}B | TL=${JSON.stringify(r.tl)} TR=${JSON.stringify(r.tr)} BL=${JSON.stringify(r.bl)} BR=${JSON.stringify(r.br)}`
    );
  }
  await browser.close();
})().catch(e => {
  console.error('FAIL:', e);
  process.exit(1);
});

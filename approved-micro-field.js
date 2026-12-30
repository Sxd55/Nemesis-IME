// 2026-12-18 响应式微场皮肤（Reactive Micro-Field）正式运行时引擎：
// 统一驱动已审定留用的 5 套皮肤：30 磁针场、31 有序抖动场、32 水下焦散、33 测绘等高线、34 半调印刷。
// 零外部依赖；独立维护 Canvas 2D 与 WebGL2 双画布避免上下文冲突；隐藏/失焦/减少动态时即时停帧 0 CPU。
(() => {
'use strict';

const MF_LOOKS = new Set(['mf-needles', 'mf-bayer', 'mf-caustic', 'mf-topo', 'mf-halftone']);
const GL_LOOKS = new Set(['mf-caustic', 'mf-topo']);
const BAYER4 = [
   0/16,  8/16,  2/16, 10/16,
  12/16,  4/16, 14/16,  6/16,
   3/16, 11/16,  1/16,  9/16,
  15/16,  7/16, 13/16,  5/16
];
const reduced = matchMedia('(prefers-reduced-motion: reduce)');

const VERT_SRC = `#version 300 es
in vec2 a_pos;
out vec2 v_uv;
void main(){ v_uv = a_pos * 0.5 + 0.5; gl_Position = vec4(a_pos, 0.0, 1.0); }`;

const CAUSTIC_FRAG = `#version 300 es
precision highp float;
in vec2 v_uv;
out vec4 outColor;
uniform vec2 u_res;
uniform float u_time;
uniform vec2 u_probe;
uniform vec2 u_probeSize;
uniform float u_energy;
uniform float u_shock;
uniform vec2 u_shockOrigin;

float causticLayer(vec2 p, float t) {
  vec2 i = p;
  float c = 0.0;
  float inten = 0.045;
  for (int n = 0; n < 4; n++) {
    float tn = t * (1.0 - (2.4 / float(n + 1)));
    i = p + vec2(cos(tn - i.x) + sin(tn + i.y), sin(tn - i.y) + cos(tn + i.x));
    c += 1.0 / max(0.06, length(vec2(p.x / (sin(i.x + tn) / inten), p.y / (cos(i.y + tn) / inten))));
  }
  c /= 4.0;
  c = 1.15 - pow(c, 1.38);
  return clamp(pow(abs(c), 6.5), 0.0, 1.0);
}

void main() {
  vec2 px = vec2(v_uv.x * u_res.x, (1.0 - v_uv.y) * u_res.y);
  vec2 rel = px - u_probe;
  vec2 normRel = rel / max(vec2(26.0), u_probeSize * 0.72 + vec2(24.0, 16.0));
  float dist = length(normRel);
  float focus = exp(-dist * dist * 1.15);
  vec2 refractPx = px - rel * focus * 0.14;
  float shockRing = 0.0;
  if (u_shock > 0.001) {
    float sd = length(px - u_shockOrigin);
    float radius = (1.0 - u_shock) * max(u_res.x, u_res.y) * 1.15;
    float band = exp(-pow((sd - radius) / 14.0, 2.0));
    shockRing = band * u_shock;
    refractPx += normalize(px - u_shockOrigin + 0.001) * shockRing * 9.0;
  }
  vec2 uvScaled = refractPx / 34.0;
  float t = u_time * 0.72;
  float c1 = causticLayer(uvScaled, t);
  float c2 = causticLayer(uvScaled * 1.32 + vec2(1.7, -0.9), -t * 0.68 + 2.1);
  float web = clamp(pow(c1 * 0.64 + c2 * 0.54, 1.25), 0.0, 1.0);
  vec3 deepBase = vec3(0.022, 0.088, 0.124);
  vec3 tealMid = vec3(0.052, 0.27, 0.35);
  vec3 aquaGlow = vec3(0.46, 0.93, 0.99);
  float ambientMask = 0.22 + u_energy * 0.18;
  float boostMask = focus * (0.64 + u_energy * 0.24) + shockRing * 0.9;
  vec3 col = deepBase + tealMid * (0.14 + focus * 0.24);
  col += mix(tealMid, aquaGlow, clamp(focus * 0.85 + shockRing, 0.0, 1.0)) * web * (ambientMask + boostMask);
  col += vec3(0.55, 0.95, 1.0) * shockRing * 0.34;
  outColor = vec4(col, 1.0);
}`;

const TOPO_FRAG = `#version 300 es
precision highp float;
in vec2 v_uv;
out vec4 outColor;
uniform vec2 u_res;
uniform float u_time;
uniform vec2 u_probe;
uniform vec2 u_probeSize;
uniform vec2 u_trail;
uniform float u_energy;
uniform float u_pulsePos;
uniform float u_pulseAmp;
uniform float u_shock;
uniform vec2 u_shockOrigin;

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123); }
float noise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(
    mix(hash(i), hash(i + vec2(1.0, 0.0)), u.x),
    mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), u.x),
    u.y
  );
}
float fbm(vec2 p) {
  float v = 0.0, a = 0.52;
  for (int i = 0; i < 3; i++) {
    v += a * noise(p);
    p = mat2(0.8, 0.6, -0.6, 0.8) * p * 1.92 + vec2(4.1, 1.9);
    a *= 0.48;
  }
  return v;
}

void main() {
  vec2 px = vec2(v_uv.x * u_res.x, (1.0 - v_uv.y) * u_res.y);
  vec2 p = px / 58.0;
  float t1 = fbm(p + vec2(u_time * 0.46, -u_time * 0.24));
  float t2 = fbm(p * 1.35 + vec2(-u_time * 0.34 + 3.1, u_time * 0.30));
  float swell = 0.42 * sin(px.x * 0.022 - u_time * 2.1 + px.y * 0.018);
  float terrain = (t1 * 1.15 + t2 * 0.85) + swell;

  vec2 halfSize = max(vec2(15.0, 10.0), u_probeSize * 0.42);
  vec2 dBox = abs(px - u_probe) - halfSize * 0.42;
  float sd = length(max(dBox, 0.0)) + min(max(dBox.x, dBox.y), 0.0);
  float peak = 3.1 * exp(-pow(max(0.0, sd) / 42.0, 2.0) * 1.1);

  float dTrail = length((px - u_trail) / vec2(44.0, 28.0));
  float trailRidge = 1.65 * exp(-dTrail * dTrail * 1.25) * clamp(length(u_probe - u_trail) / 14.0, 0.0, 1.0);

  float seismic = 0.0;
  if (u_pulseAmp > 0.005) {
    float pd = (px.x - u_pulsePos) / 36.0;
    seismic = exp(-pd * pd) * u_pulseAmp * 1.85;
  }

  float shockCrest = 0.0;
  if (u_shock > 0.001) {
    float rDist = length(px - u_shockOrigin);
    float radius = (1.0 - u_shock) * max(u_res.x, u_res.y) * 1.18;
    shockCrest = exp(-pow((rDist - radius) / 15.0, 2.0)) * u_shock * 2.4;
  }

  float elev = terrain + peak + trailRidge + seismic + shockCrest;
  float levels = elev * 3.6;
  float f = abs(fract(levels - 0.5) - 0.5) / max(0.0001, fwidth(levels));
  float line = 1.0 - smoothstep(0.0, 1.35, f);

  float majorLvl = elev * 1.2;
  float fm = abs(fract(majorLvl - 0.5) - 0.5) / max(0.0001, fwidth(majorLvl));
  float majorLine = 1.0 - smoothstep(0.0, 1.65, fm);

  float energyMask = clamp(peak / 2.2 + trailRidge * 0.55 + seismic * 0.65 + shockCrest * 0.75, 0.0, 1.0);
  vec3 baseCol = vec3(0.055, 0.075, 0.086);
  vec3 ambientMint = vec3(0.28, 0.56, 0.50);
  vec3 brightMint = vec3(0.42, 0.96, 0.76);
  vec3 whiteCrest = vec3(0.86, 1.0, 0.95);

  vec3 col = baseCol + vec3(0.04, 0.16, 0.13) * energyMask * 0.65;
  float lineAlpha = 0.30 + energyMask * 0.58 + majorLine * 0.18;
  vec3 lineCol = mix(ambientMint, brightMint, clamp(energyMask * 0.95 + majorLine * 0.45, 0.0, 1.0));
  lineCol = mix(lineCol, whiteCrest, clamp(shockCrest * 0.5 + seismic * 0.35, 0.0, 0.85));
  col = mix(col, lineCol, clamp((line * 0.78 + majorLine * 0.52) * lineAlpha, 0.0, 0.95));
  outColor = vec4(col, 1.0);
}`;

let card = null, list = null, pill = null;
let canvas2d = null, ctx2d = null;
let canvasGL = null, gl = null, glReady = false, glProgs = {};
let activeLook = '';
let frame = 0, lastNow = 0, enabled = false, hostVisible = true, initialized = false, lastVertical = false;
let w = 0, h = 0, dpr = 1;

// Probe spring & kinetic state
let px = 0, py = 0, pw = 60, ph = 26;
let tx = 0, ty = 0, tw = 60, th = 26;
let trailX = 0, trailY = 0, vx = 0, vy = 0;
let time = 1.6, energy = 0, targetEnergy = 0;
let pulsePos = -120, pulseAmp = 0;
let shock = 0, shockOriginX = 0, shockOriginY = 0;

// Needles angular physics state
let needleAngles = null, needleVels = null, needleCols = 0, needleRows = 0;

function compileGL(context, fragSrc) {
  const mk = (type, src) => {
    const s = context.createShader(type);
    context.shaderSource(s, src);
    context.compileShader(s);
    if (!context.getShaderParameter(s, context.COMPILE_STATUS)) { context.deleteShader(s); return null; }
    return s;
  };
  const vs = mk(context.VERTEX_SHADER, VERT_SRC);
  const fs = mk(context.FRAGMENT_SHADER, fragSrc);
  if (!vs || !fs) return null;
  const prog = context.createProgram();
  context.attachShader(prog, vs);
  context.attachShader(prog, fs);
  context.linkProgram(prog);
  if (!context.getProgramParameter(prog, context.LINK_STATUS)) return null;
  return {
    prog,
    posLoc: context.getAttribLocation(prog, 'a_pos'),
    uRes: context.getUniformLocation(prog, 'u_res'),
    uTime: context.getUniformLocation(prog, 'u_time'),
    uProbe: context.getUniformLocation(prog, 'u_probe'),
    uProbeSize: context.getUniformLocation(prog, 'u_probeSize'),
    uTrail: context.getUniformLocation(prog, 'u_trail'),
    uEnergy: context.getUniformLocation(prog, 'u_energy'),
    uPulsePos: context.getUniformLocation(prog, 'u_pulsePos'),
    uPulseAmp: context.getUniformLocation(prog, 'u_pulseAmp'),
    uShock: context.getUniformLocation(prog, 'u_shock'),
    uShockOrigin: context.getUniformLocation(prog, 'u_shockOrigin')
  };
}

function ensure2D() {
  if (!canvas2d) {
    canvas2d = document.createElement('canvas');
    canvas2d.className = 'mf-field-canvas mf-field-2d';
    canvas2d.setAttribute('aria-hidden', 'true');
    ctx2d = canvas2d.getContext('2d');
  }
  if (card && canvas2d.parentNode !== card) card.prepend(canvas2d);
}

function ensureGL() {
  if (!canvasGL) {
    canvasGL = document.createElement('canvas');
    canvasGL.className = 'mf-field-canvas mf-field-gl';
    canvasGL.setAttribute('aria-hidden', 'true');
    gl = canvasGL.getContext('webgl2', { alpha: true, antialias: true, premultipliedAlpha: true });
    if (gl) {
      const buf = gl.createBuffer();
      gl.bindBuffer(gl.ARRAY_BUFFER, buf);
      gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);
      glProgs['mf-caustic'] = compileGL(gl, CAUSTIC_FRAG);
      glProgs['mf-topo'] = compileGL(gl, TOPO_FRAG);
      glReady = !!(glProgs['mf-caustic'] && glProgs['mf-topo']);
    }
  }
  if (card && canvasGL.parentNode !== card) card.prepend(canvasGL);
  return glReady;
}

function drawNeedles(dt) {
  if (!ctx2d) return;
  ctx2d.clearRect(0, 0, w, h);
  const stepX = 11.5, stepY = 10.5;
  const cols = Math.max(6, Math.floor((w - 10) / stepX) + 1);
  const rows = Math.max(4, Math.floor((h - 8) / stepY) + 1);
  if (!needleAngles || needleCols !== cols || needleRows !== rows) {
    needleCols = cols; needleRows = rows;
    needleAngles = new Float32Array(cols * rows);
    needleVels = new Float32Array(cols * rows);
  }
  const ox = (w - (cols - 1) * stepX) * 0.5, oy = (h - (rows - 1) * stepY) * 0.5;
  const cx = px + pw * 0.5, cy = py + ph * 0.5;
  const maxR = Math.max(w, h) * 1.15, shockR = (1 - shock) * maxR;
  const damp = Math.exp(-10 * dt);
  ctx2d.lineCap = 'round';
  for (let r = 0; r < rows; r++) {
    const y = oy + r * stepY;
    for (let c = 0; c < cols; c++) {
      const x = ox + c * stepX, idx = r * cols + c;
      const dx = cx - x, dy = cy - y, dist = Math.hypot(dx, dy);
      const ambient = Math.sin(time * 0.9 + c * 0.28 + r * 0.35) * 0.22;
      const poleAngle = Math.atan2(dy, dx);
      const influence = Math.exp(-(dist * dist) / (74 * 74));
      const gust = Math.sin(c * 0.55 - time * 8.5) * energy * 0.85;
      let shockSpin = 0, shockGlow = 0;
      if (shock > 0.005) {
        const sd = Math.hypot(x - shockOriginX, y - shockOriginY);
        const band = Math.exp(-Math.pow((sd - shockR) / 16, 2)) * shock;
        shockSpin = band * Math.PI; shockGlow = band;
      }
      const target = ambient * (1 - influence) + poleAngle * influence + gust + shockSpin;
      if (dt <= 0) {
        needleAngles[idx] = target; needleVels[idx] = 0;
      } else {
        let diff = target - needleAngles[idx];
        while (diff > Math.PI) diff -= Math.PI * 2;
        while (diff < -Math.PI) diff += Math.PI * 2;
        needleVels[idx] = (needleVels[idx] + diff * 120 * dt) * damp;
        needleAngles[idx] += needleVels[idx] * dt;
      }
      const a = needleAngles[idx];
      const coreEye = Math.exp(-(dist * dist) / (22 * 22));
      const rimHighlight = influence * (1 - coreEye * 0.55);
      const halfLen = 2.8 + rimHighlight * 1.65 + shockGlow * 1.4;
      const cosA = Math.cos(a), sinA = Math.sin(a);
      const alpha = Math.min(0.92, 0.22 + rimHighlight * 0.64 + energy * 0.14 + shockGlow * 0.65);
      ctx2d.lineWidth = 1.0 + rimHighlight * 0.45;
      ctx2d.strokeStyle = (rimHighlight > 0.28 || shockGlow > 0.25)
        ? `rgba(188,224,255,${alpha.toFixed(3)})`
        : `rgba(128,148,176,${alpha.toFixed(3)})`;
      ctx2d.beginPath();
      ctx2d.moveTo(x - cosA * halfLen, y - sinA * halfLen);
      ctx2d.lineTo(x + cosA * halfLen, y + sinA * halfLen);
      ctx2d.stroke();
      if (rimHighlight > 0.34 || shockGlow > 0.3) {
        ctx2d.fillStyle = `rgba(224,242,254,${Math.min(1, alpha + 0.15).toFixed(3)})`;
        ctx2d.fillRect(x + cosA * halfLen - 0.65, y + sinA * halfLen - 0.65, 1.3, 1.3);
      }
    }
  }
}

function drawBayer() {
  if (!ctx2d) return;
  ctx2d.clearRect(0, 0, w, h);
  const cell = 3, cols = Math.ceil(w / cell), rows = Math.ceil(h / cell);
  const cx = px + pw * 0.5, cy = py + ph * 0.5;
  const rx = Math.max(28, pw * 0.72), ry = Math.max(16, ph * 0.85);
  const maxR = Math.max(w, h) * 1.2, shockR = (1 - shock) * maxR;
  const trailMag = Math.min(1, Math.hypot(cx - trailX, cy - trailY) / 16);
  for (let r = 0; r < rows; r++) {
    const y = r * cell + 1.5, by = (r & 3) << 2;
    for (let c = 0; c < cols; c++) {
      const x = c * cell + 1.5, threshold = BAYER4[by | (c & 3)];
      const w1 = 0.5 + 0.5 * Math.sin(x * 0.048 - time * 2.9 + y * 0.05);
      const w2 = 0.5 + 0.5 * Math.cos(x * 0.026 + time * 1.8 - y * 0.08);
      const ambient = 0.07 + 0.25 * (w1 * w2);
      const ndx = (x - cx) / rx, ndy = (y - cy) / ry;
      const probeLight = 0.96 * Math.exp(-(ndx * ndx + ndy * ndy) * 1.25);
      let comet = 0;
      if (trailMag > 0.04) {
        const tdx = (x - trailX) / (rx * 1.15), tdy = (y - trailY) / (ry * 1.1);
        comet = 0.72 * trailMag * Math.exp(-(tdx * tdx + tdy * tdy) * 1.15);
      }
      let surge = 0;
      if (pulseAmp > 0.005) {
        const pd = (x - pulsePos) / 42;
        surge = 0.78 * pulseAmp * Math.exp(-pd * pd);
      }
      let ring = 0;
      if (shock > 0.005) {
        const sd = Math.hypot(x - shockOriginX, y - shockOriginY);
        ring = 1.05 * shock * Math.exp(-Math.pow((sd - shockR) / 18, 2));
      }
      const lum = Math.min(1.0, ambient + probeLight + comet + surge + ring);
      if (lum > threshold) {
        const hot = probeLight + comet * 0.8 + surge * 0.9 + ring * 1.1;
        if (ring > 0.45 || (probeLight > 0.72 && threshold > 0.55)) ctx2d.fillStyle = 'rgba(254,240,138,0.88)';
        else if (hot > 0.42) ctx2d.fillStyle = `rgba(245,158,11,${(0.46 + Math.min(0.42, hot * 0.42)).toFixed(3)})`;
        else if (hot > 0.16) ctx2d.fillStyle = 'rgba(217,119,6,0.46)';
        else ctx2d.fillStyle = 'rgba(180,130,68,0.34)';
        ctx2d.fillRect(c * cell, r * cell, cell - 0.5, cell - 0.5);
      }
    }
  }
}

function drawHalftone() {
  if (!ctx2d) return;
  ctx2d.clearRect(0, 0, w, h);
  const pitch = 7.4, cos45 = Math.SQRT1_2, sin45 = Math.SQRT1_2;
  const cx = px + pw * 0.5, cy = py + ph * 0.5;
  const rx = Math.max(32, pw * 0.74), ry = Math.max(18, ph * 0.88);
  const maxR = Math.max(w, h) * 1.2, shockR = (1 - shock) * maxR;
  const shearX = Math.max(-4.5, Math.min(4.5, vx * 0.0085));
  const shearY = Math.max(-3.0, Math.min(3.0, vy * 0.0085));
  const kineticMag = Math.min(1, Math.hypot(vx, vy) / 220 + energy * 0.65);
  const span = Math.ceil(Math.hypot(w, h) / pitch) + 2;
  const halfW = w * 0.5, halfH = h * 0.5;
  for (let gy = -span; gy <= span; gy++) {
    for (let gx = -span; gx <= span; gx++) {
      const lx = gx * pitch, ly = gy * pitch;
      const x = halfW + lx * cos45 - ly * sin45;
      const y = halfH + lx * sin45 + ly * cos45;
      if (x < -6 || x > w + 6 || y < -6 || y > h + 6) continue;
      const wave = 0.5 + 0.5 * Math.sin(gx * 0.44 - time * 3.5 + gy * 0.28);
      const wave2 = 0.5 + 0.5 * Math.cos(gx * 0.24 + time * 2.1 - gy * 0.36);
      const ambientPulse = wave * 0.85 + wave2 * 0.35;
      const ndx = (x - cx) / rx, ndy = (y - cy) / ry;
      const focus = Math.exp(-(ndx * ndx + ndy * ndy) * 1.18);
      let roller = 0;
      if (pulseAmp > 0.005) {
        const pd = (x - pulsePos) / 38;
        roller = pulseAmp * Math.exp(-pd * pd);
      }
      let ring = 0;
      if (shock > 0.005) {
        const sd = Math.hypot(x - shockOriginX, y - shockOriginY);
        ring = shock * Math.exp(-Math.pow((sd - shockR) / 16, 2));
      }
      const radius = 0.52 + ambientPulse * 0.92 + focus * 1.48 + roller * 1.45 + ring * 1.85;
      const plateActivity = Math.min(1, ambientPulse * 0.38 + focus * 0.85 + roller * 0.95 + ring * 1.1 + kineticMag * 0.45);
      if (plateActivity > 0.24) {
        const baseShift = 0.9 + focus * 0.85 + ring * 1.8;
        const ox = baseShift + Math.abs(shearX), oy = 0.35 + Math.abs(shearY) * 0.6;
        const dirX = shearX >= 0 ? 1 : -1;
        const cAlpha = Math.min(0.62, 0.14 + plateActivity * 0.44);
        const mAlpha = Math.min(0.46, 0.08 + plateActivity * 0.34);
        ctx2d.beginPath();
        ctx2d.arc(x - ox * dirX, y - oy, radius * 0.94, 0, Math.PI * 2);
        ctx2d.fillStyle = `rgba(37,99,235,${cAlpha.toFixed(3)})`;
        ctx2d.fill();
        ctx2d.beginPath();
        ctx2d.arc(x + ox * dirX, y + oy, radius * 0.84, 0, Math.PI * 2);
        ctx2d.fillStyle = `rgba(225,29,72,${mAlpha.toFixed(3)})`;
        ctx2d.fill();
      }
      const inkAlpha = Math.min(0.55, 0.15 + ambientPulse * 0.14 + focus * 0.22 + roller * 0.22 + ring * 0.32);
      ctx2d.beginPath();
      ctx2d.arc(x, y, Math.max(0.4, radius * 0.92), 0, Math.PI * 2);
      ctx2d.fillStyle = `rgba(24,24,27,${inkAlpha.toFixed(3)})`;
      ctx2d.fill();
    }
  }
}

function drawGL(look) {
  const p = glProgs[look];
  if (!gl || !p) return;
  gl.viewport(0, 0, canvasGL.width, canvasGL.height);
  gl.useProgram(p.prog);
  gl.enableVertexAttribArray(p.posLoc);
  gl.vertexAttribPointer(p.posLoc, 2, gl.FLOAT, false, 0, 0);
  gl.uniform2f(p.uRes, w, h);
  gl.uniform1f(p.uTime, time);
  gl.uniform2f(p.uProbe, px + pw * 0.5, py + ph * 0.5);
  gl.uniform2f(p.uProbeSize, pw, ph);
  if (p.uTrail) gl.uniform2f(p.uTrail, trailX, trailY);
  gl.uniform1f(p.uEnergy, energy);
  if (p.uPulsePos) gl.uniform1f(p.uPulsePos, pulsePos);
  if (p.uPulseAmp) gl.uniform1f(p.uPulseAmp, pulseAmp);
  gl.uniform1f(p.uShock, shock);
  gl.uniform2f(p.uShockOrigin, shockOriginX, shockOriginY);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
}

function drawFallback() {
  if (!ctx2d) return;
  ctx2d.clearRect(0, 0, w, h);
  const cx = px + pw * 0.5, cy = py + ph * 0.5;
  const g = ctx2d.createRadialGradient(cx, cy, 4, cx, cy, 90);
  g.addColorStop(0, activeLook === 'mf-topo' ? 'rgba(110,231,183,0.34)' : 'rgba(103,232,249,0.34)');
  g.addColorStop(1, 'rgba(0,0,0,0)');
  ctx2d.fillStyle = g;
  ctx2d.fillRect(0, 0, w, h);
}

function paint(dt) {
  if (pill) {
    pill.style.transform = `translate3d(${px.toFixed(2)}px,${py.toFixed(2)}px,0)`;
    pill.style.width = pw.toFixed(2) + 'px';
    pill.style.height = ph.toFixed(2) + 'px';
  }
  if (GL_LOOKS.has(activeLook) && glReady) drawGL(activeLook);
  else if (activeLook === 'mf-needles') drawNeedles(dt);
  else if (activeLook === 'mf-bayer') drawBayer();
  else if (activeLook === 'mf-halftone') drawHalftone();
  else drawFallback();
}

function stepPhysics(dt) {
  dt = Math.min(0.032, Math.max(0, dt));
  targetEnergy *= Math.max(0, 1 - 2.4 * dt);
  if (targetEnergy < 0.004) targetEnergy = 0;
  if (energy < targetEnergy) energy += (targetEnergy - energy) * Math.min(1, 16 * dt);
  else { energy *= Math.max(0, 1 - 2.2 * dt); if (energy < 0.003) energy = 0; }
  if (pulseAmp > 0.003) {
    pulsePos += Math.max(w, 380) * 1.85 * dt;
    pulseAmp *= Math.max(0, 1 - 1.65 * dt);
    if (pulsePos > w + 90) pulseAmp *= 0.6;
  } else pulseAmp = 0;
  if (shock > 0) shock = Math.max(0, shock - dt * 1.75);
  time += dt * (1 + energy * 1.4);

  const k = 1 - Math.exp(-20 * dt);
  const ox = px, oy = py;
  px += (tx - px) * k;
  py += (ty - py) * k;
  pw += (tw - pw) * k;
  ph += (th - ph) * k;
  const rvx = dt > 0 ? (px - ox) / dt : 0;
  const rvy = dt > 0 ? (py - oy) / dt : 0;
  vx += (rvx - vx) * Math.min(1, 18 * dt);
  vy += (rvy - vy) * Math.min(1, 18 * dt);

  const kt = 1 - Math.exp(-5.8 * dt);
  trailX += ((px + pw * 0.5) - trailX) * kt;
  trailY += ((py + ph * 0.5) - trailY) * kt;
}

function tick(now) {
  frame = 0;
  if (!enabled || !hostVisible || document.hidden) return;
  const dt = lastNow ? Math.min(0.032, (now - lastNow) / 1000) : 0.016;
  lastNow = now;
  stepPhysics(dt);
  paint(dt);
  frame = requestAnimationFrame(tick);
}

function cancel() {
  if (frame) cancelAnimationFrame(frame);
  frame = 0; lastNow = 0;
}

function impulse(strength = 0.95) {
  if (!MF_LOOKS.has(activeLook)) return;
  targetEnergy = Math.min(1.8, targetEnergy + strength);
  pulsePos = -30;
  pulseAmp = Math.min(1.4, pulseAmp * 0.4 + strength);
}

function commit() {
  if (!MF_LOOKS.has(activeLook) || !enabled) return;
  shock = 1.0;
  shockOriginX = px + pw * 0.5;
  shockOriginY = py + ph * 0.5;
  impulse(1.15);
}

function sync(el, state, motion) {
  if (!MF_LOOKS.has(state.look) || !state.candidates.length) {
    activeLook = '';
    enabled = false;
    initialized = false;
    cancel();
    if (canvas2d) canvas2d.hidden = true;
    if (canvasGL) canvasGL.hidden = true;
    return;
  }
  const lookChanged = activeLook !== state.look;
  activeLook = state.look;
  card = el;
  list = card.querySelector('.cand-list');
  pill = card.querySelector('.lab-pill');

  const wantGL = GL_LOOKS.has(activeLook) && ensureGL();
  if (!wantGL) ensure2D();
  if (canvas2d) canvas2d.hidden = wantGL;
  if (canvasGL) canvasGL.hidden = !wantGL;

  const prevH = h;
  const nw = Math.max(1, card.clientWidth);
  const nh = Math.max(1, card.clientHeight);
  const ndpr = Math.min(2, window.devicePixelRatio || 1);
  const activeCanvas = wantGL ? canvasGL : canvas2d;
  if (w !== nw || h !== nh || dpr !== ndpr ||
      activeCanvas.width !== Math.round(nw * ndpr) || activeCanvas.height !== Math.round(nh * ndpr)) {
    w = nw; h = nh; dpr = ndpr;
    activeCanvas.width = Math.round(w * dpr);
    activeCanvas.height = Math.round(h * dpr);
    activeCanvas.style.width = w + 'px';
    activeCanvas.style.height = h + 'px';
    if (!wantGL && ctx2d) ctx2d.setTransform(dpr, 0, 0, dpr, 0, 0);
    needleAngles = null;
  }

  const isVertical = card.classList.contains('clip-panel') || card.classList.contains('narrow-vertical');
  const verticalChanged = isVertical !== lastVertical;
  lastVertical = isVertical;
  const active = list?.querySelector('.active');
  if (!active) return;
  let ax = active.offsetLeft, ay = active.offsetTop, ap = active.offsetParent;
  while (ap && ap !== card) { ax += ap.offsetLeft; ay += ap.offsetTop; ap = ap.offsetParent; }
  tx = ax; ty = ay; tw = active.offsetWidth; th = active.offsetHeight;
  const canRun = !!motion && !reduced.matches && hostVisible && !document.hidden;
  if (!initialized || lookChanged || verticalChanged || !canRun || Math.abs(nh - prevH) > 30) {
    px = tx; py = ty; pw = tw; ph = th;
    trailX = px + pw * 0.5; trailY = py + ph * 0.5;
    vx = 0; vy = 0;
    initialized = true;
  }
  if (pill) pill.hidden = false;
  paint(0);

  enabled = !!motion && !reduced.matches;
  if (enabled && hostVisible && !frame && !document.hidden) frame = requestAnimationFrame(tick);
  else if (!enabled || !hostVisible || document.hidden) cancel();
}

window.IMEMicroField = {
  sync, impulse, commit,
  diagnostics: () => ({
    look: activeLook, running: !!frame, useGL: GL_LOOKS.has(activeLook) && glReady,
    w, h, energy: Number(energy.toFixed(3)), shock: Number(shock.toFixed(3)),
    probe: { x: Math.round(px), y: Math.round(py), w: Math.round(pw), h: Math.round(ph) }
  })
};

document.addEventListener('visibilitychange', () => {
  if (document.hidden) cancel();
  else if (enabled && hostVisible && !frame) frame = requestAnimationFrame(tick);
});
window.addEventListener('ime-host-visibility', e => {
  hostVisible = typeof e.detail === 'boolean' ? e.detail : e.detail?.visible !== false;
  if (!hostVisible) cancel();
  else if (enabled && !frame && !document.hidden) frame = requestAnimationFrame(tick);
});
window.addEventListener('pagehide', cancel);
})();

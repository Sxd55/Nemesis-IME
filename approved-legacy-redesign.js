// 2026-12-18 老预设重做全套审定通过正式运行时引擎（window.IMELegacyRedesign）：
// 统一驱动 7 套重做升级皮肤：
//   ID  8: lr-letterglitch  — React Bits LetterGlitch（三色平滑 RGB 字符矩阵 + 双层暗角）
//   ID 10: lr-fractal-light — WebGL2 Iridescent Silk（浅底珠光域扭曲丝绸）
//   ID 11: lr-ios27-glass   — 32位浮点多通道 WebGL2 苹果 iOS 26/27 真物理液态玻璃（直连实时桌面采景）
//   ID 18: lr-pop-silk      — 安迪·沃霍尔丝网刮墨波普（对角刮刀色块刷新）
//   ID 19: lr-synth-hyper   — 合成波超空间星轨 + 透视网格线条能量脉冲
//   ID 28: lr-eink-rm       — reMarkable 硬件电子纸 + 朱砂标线 + 4x4 Bayer 电泳局刷
//   ID 29: lr-swiss-grid    — 瑞士动态模数网格 + 信号红游标标尺 + 正交冲击波
// 严格双/三画布隔离（绝不混用 2D 与 WebGL2 上下文）；隐藏/切走/减少动态时即时停帧 0 CPU 并释放桌面采景。
(() => {
'use strict';

const LR_LOOKS = new Set([
  'lr-letterglitch',
  'lr-fractal-light',
  'lr-ios27-glass',
  'lr-pop-silk',
  'lr-synth-hyper',
  'lr-eink-rm',
  'lr-swiss-grid'
]);
const reduced = matchMedia('(prefers-reduced-motion: reduce)');
const host = window.chrome?.webview;

const BAYER4 = [
  0, 8, 2, 10,
  12, 4, 14, 6,
  3, 11, 1, 9,
  15, 7, 13, 5
];

/* ============================================================================
   GLSL Shaders: ID 10 (Iridescent Silk) & ID 11 (Apple iOS 26/27 Liquid Glass)
   ============================================================================ */
const VERT_SRC = `#version 300 es
in vec2 aPos;
out vec2 vUv;
void main() {
  vUv = aPos * 0.5 + 0.5;
  gl_Position = vec4(aPos, 0.0, 1.0);
}`;

const FRACTAL_LIGHT_FRAG = `#version 300 es
precision highp float;
in vec2 vUv;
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

void main() {
  vec2 px = vec2(vUv.x * u_res.x, (1.0 - vUv.y) * u_res.y);
  vec2 p = px / vec2(120.0, 56.0);
  float t = u_time * 0.65;

  vec2 q = vec2(sin(p.y * 2.2 + t), cos(p.x * 1.9 - t * 0.8));
  vec2 r = vec2(sin((p.x + q.x * 0.8) * 2.4 - t * 1.1), cos((p.y + q.y * 0.8) * 2.1 + t * 0.9));
  float f = 0.5 + 0.5 * sin(dot(p + r * 0.75, vec2(2.3, 1.7)) + t);

  vec2 rel = (px - u_probe) / max(vec2(32.0, 18.0), u_probeSize * 0.68);
  float d = length(rel);
  float lens = exp(-d * d * 1.15);
  float dTrail = length((px - u_trail) / vec2(52.0, 26.0));
  float trail = exp(-dTrail * dTrail * 1.2) * clamp(length(u_probe - u_trail) / 14.0, 0.0, 1.0);

  float sweep = 0.0;
  if (u_pulseAmp > 0.005) {
    float pd = (px.x - u_pulsePos) / 48.0;
    sweep = exp(-pd * pd) * u_pulseAmp;
  }
  float ring = 0.0;
  if (u_shock > 0.001) {
    float sd = length(px - u_shockOrigin);
    float rad = (1.0 - u_shock) * max(u_res.x, u_res.y) * 1.15;
    ring = exp(-pow((sd - rad) / 18.0, 2.0)) * u_shock;
  }

  float phase = f * 6.2831 + lens * 2.2 + trail * 1.8 + sweep * 2.5 + ring * 4.5 + u_time * 0.7;
  vec3 irid = 0.5 + 0.5 * cos(phase + vec3(0.0, 1.9, 3.8));
  vec3 pearlBase = vec3(0.965, 0.945, 0.985);
  vec3 pastelRose = vec3(0.98, 0.76, 0.87);
  vec3 pastelLilac = vec3(0.82, 0.75, 0.98);
  vec3 pastelAqua = vec3(0.70, 0.91, 0.98);

  vec3 silk = mix(pastelRose, pastelLilac, smoothstep(0.15, 0.85, f));
  silk = mix(silk, pastelAqua, 0.42 * (0.5 + 0.5 * sin(r.x * 3.1 + t)));
  vec3 col = mix(pearlBase, silk, 0.46 + 0.24 * lens + 0.22 * trail + 0.28 * sweep);
  col = mix(col, mix(vec3(1.0), irid, 0.58), clamp(ring * 0.85 + sweep * 0.35 + trail * 0.3, 0.0, 0.85));
  col += vec3(0.14, 0.08, 0.20) * (1.0 - smoothstep(0.0, 0.9, d)) * 0.06;
  outColor = vec4(col, 1.0);
}`;

const IOS27_BLUR_FRAG = `#version 300 es
precision highp float;
in vec2 vUv;
out vec4 fragColor;
uniform sampler2D uTex;
uniform vec2 uDir;
void main() {
  vec4 acc = texture(uTex, vUv) * 0.227027;
  acc += texture(uTex, clamp(vUv + uDir * 1.384615, 0.001, 0.999)) * 0.316216;
  acc += texture(uTex, clamp(vUv - uDir * 1.384615, 0.001, 0.999)) * 0.316216;
  acc += texture(uTex, clamp(vUv + uDir * 3.230769, 0.001, 0.999)) * 0.070270;
  acc += texture(uTex, clamp(vUv - uDir * 3.230769, 0.001, 0.999)) * 0.070270;
  fragColor = acc;
}`;

// Alpha-composited physical iOS 26/27 Liquid Glass shader for transparent Windows HWND!
const IOS27_GLASS_FRAG = `#version 300 es
precision highp float;
in vec2 vUv;
out vec4 fragColor;

uniform sampler2D uSharpTex;
uniform sampler2D uBlurTex;
uniform vec2 uRes;
uniform vec2 uOrigin;
uniform vec2 uSpan;

uniform vec4 uTray;
uniform float uTrayRad;
uniform vec4 uLens;
uniform float uLensRad;
uniform vec2 uLensVel;

uniform float uThickness;
uniform float uIOR;
uniform float uDispersion;
uniform float uFrost;
uniform float uDarkEdge;
uniform float uFresnel;
uniform float uGlare;
uniform float uGlareAngle;
uniform vec4 uRipple;

float sdRoundBox(vec2 p, vec2 b, float r) {
  float rr = min(r, min(b.x, b.y));
  vec2 q = abs(p) - b + vec2(rr);
  return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - rr;
}

vec2 gradBox(vec2 p, vec2 c, vec2 b, float r) {
  const float e = 0.65;
  float dx = sdRoundBox(p + vec2(e, 0.0) - c, b, r) - sdRoundBox(p - vec2(e, 0.0) - c, b, r);
  float dy = sdRoundBox(p + vec2(0.0, e) - c, b, r) - sdRoundBox(p - vec2(0.0, e) - c, b, r);
  vec2 g = vec2(dx, dy);
  float l = length(g);
  return l > 1e-5 ? g / l : vec2(0.0, 1.0);
}

vec3 adjustSaturation(vec3 c, float sat) {
  float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));
  return clamp(mix(vec3(lum), c, sat), 0.0, 1.0);
}

float squircleSlope(float distIn, float thickness) {
  if (distIn <= 0.0 || distIn >= thickness) return 0.0;
  float t = clamp(distIn / thickness, 0.004, 1.0);
  float u = 1.0 - t;
  float denom = pow(max(0.008, 1.0 - pow(u, 4.0)), 0.75);
  return pow(u, 3.0) / denom;
}

vec3 sampleScene(sampler2D tex, vec2 pxPos) {
  vec2 norm = pxPos / max(uRes, vec2(1.0));
  vec2 vp = uOrigin + norm * uSpan;
  vec2 uv = vec2(vp.x, 1.0 - vp.y);
  return texture(tex, clamp(uv, vec2(0.001), vec2(0.999))).rgb;
}

vec3 shadeGlassSurface(
  vec2 p,
  vec2 center,
  vec2 halfSize,
  float sd,
  vec2 grad2D,
  float thickness,
  float ior,
  float dispGain,
  float blurMix,
  float zoomFactor,
  float baseTintStrength,
  bool refractTrayBoundary
) {
  float distIn = max(0.0, -sd);
  float bevelT = 1.0 - smoothstep(0.0, thickness, distIn);

  float slope = squircleSlope(distIn, thickness);
  vec2 rippleN = vec2(0.0);
  if (uRipple.w > 0.005) {
    vec2 rd = p - uRipple.xy;
    float rDist = length(rd);
    float ring = exp(-pow((rDist - uRipple.z) / 14.0, 2.0)) * uRipple.w;
    rippleN = (rDist > 0.5 ? rd / rDist : vec2(0.0)) * sin((rDist - uRipple.z) * 0.35) * ring * 0.45;
  }
  vec3 N = normalize(vec3(grad2D * slope * 1.15 + rippleN, 1.0));

  vec3 I = vec3(0.0, 0.0, -1.0);
  float dispDelta = dispGain * 0.0055 * (0.25 + 0.75 * bevelT);
  vec3 refrR = refract(I, N, 1.0 / max(1.02, ior - dispDelta));
  vec3 refrG = refract(I, N, 1.0 / ior);
  vec3 refrB = refract(I, N, 1.0 / (ior + dispDelta));

  float dispScale = thickness * 1.65;
  vec2 relNorm = (p - center) / max(halfSize, vec2(1.0));
  vec2 zoomShift = -relNorm * halfSize * zoomFactor * (1.0 - 0.35 * bevelT);

  vec2 pR = p + refrR.xy * dispScale + zoomShift;
  vec2 pG = p + refrG.xy * dispScale + zoomShift;
  vec2 pB = p + refrB.xy * dispScale + zoomShift;

  vec3 sharpCol = vec3(
    sampleScene(uSharpTex, pR).r,
    sampleScene(uSharpTex, pG).g,
    sampleScene(uSharpTex, pB).b
  );
  vec3 blurCol = vec3(
    sampleScene(uBlurTex, pR).r,
    sampleScene(uBlurTex, pG).g,
    sampleScene(uBlurTex, pB).b
  );

  float effBlur = clamp(blurMix + bevelT * 0.14, 0.0, 1.0);
  vec3 col = mix(sharpCol, blurCol, effBlur);

  if (refractTrayBoundary) {
    float refrTraySd = sdRoundBox(pG - uTray.xy, uTray.zw, uTrayRad);
    float inRefrTray = smoothstep(1.2, -1.2, refrTraySd);
    float trayEdgeLine = exp(-abs(refrTraySd) / 1.4) * (0.28 + 0.45 * bevelT);
    float bgLum = dot(col, vec3(0.2126, 0.7152, 0.0722));
    vec3 trayTint = vec3(0.975, 0.985, 1.0);
    col = mix(col, mix(col, trayTint, bgLum > 0.5 ? 0.16 : 0.06), inRefrTray * 0.45);
    col += vec3(1.0) * trayEdgeLine * (bgLum > 0.5 ? 0.25 : 0.45);
  }

  float rimBand = smoothstep(thickness * 0.65, 0.0, distIn);
  vec3 satCol = adjustSaturation(col, 2.35);
  col = mix(col, satCol, rimBand * 0.48);

  float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
  float adaptWhite = baseTintStrength * mix(0.22, 1.0, smoothstep(0.35, 0.80, lum));
  col = mix(col, vec3(0.985, 0.992, 1.0), adaptWhite);

  float outerHairDark = exp(-distIn / 1.6);
  vec2 lightDir = vec2(cos(uGlareAngle), sin(uGlareAngle));
  float align = abs(dot(grad2D, lightDir));
  float darkMask = outerHairDark * (0.45 + 0.55 * (1.0 - align * 0.65));
  float darkStrength = uDarkEdge * mix(0.18, 0.42, smoothstep(0.30, 0.85, lum));
  col *= (1.0 - darkMask * darkStrength);
  float innerGroove = exp(-pow((distIn - 2.6) / 1.4, 2.0)) * 0.09 * mix(0.3, 1.0, smoothstep(0.3, 0.85, lum));
  col *= (1.0 - innerGroove);

  float ndotv = clamp(N.z, 0.0, 1.0);
  float fresnelTerm = pow(1.0 - ndotv, 2.6) * smoothstep(thickness * 0.55, 0.0, distIn);
  col = mix(col, vec3(1.0), clamp(fresnelTerm * uFresnel * 1.45, 0.0, 0.65));

  float cosA = dot(grad2D, lightDir);
  float mainLobe = pow(max(0.0, cosA), 2.4);
  float oppLobe = pow(max(0.0, -cosA), 2.4) * 0.80;
  float glareBand = exp(-distIn / 2.2) + exp(-distIn / 5.5) * 0.22;
  float glareHit = (mainLobe + oppLobe) * glareBand * uGlare;
  vec3 glareTint = mix(vec3(1.0), adjustSaturation(col + 0.35, 1.8), 0.16);
  col = mix(col, glareTint, clamp(glareHit * 0.82, 0.0, 0.92));

  float peakRim = exp(-distIn / 0.95) * (0.28 + 0.72 * (mainLobe + oppLobe));
  col += vec3(1.0) * peakRim * (uGlare * 0.36);

  return clamp(col, 0.0, 1.0);
}

void main() {
  vec2 p = vec2(vUv.x * uRes.x, (1.0 - vUv.y) * uRes.y);
  vec2 stretch = vec2(
    1.0 + clamp(abs(uLensVel.x) * 0.00028, 0.0, 0.18),
    1.0 - clamp(abs(uLensVel.x) * 0.00014, 0.0, 0.10)
  );
  vec2 lensHalf = uLens.zw * stretch;

  float sdTray = sdRoundBox(p - uTray.xy, uTray.zw, uTrayRad);
  float sdLens = sdRoundBox(p - uLens.xy, lensHalf, uLensRad);

  // 1. Soft transparent drop shadow beneath outer tray (strictly inside 18px halo -> zero edge clip)
  float sdTraySh = sdRoundBox((p - vec2(0.0, 4.5)) - uTray.xy, uTray.zw, uTrayRad);
  float traySh = exp(-max(0.0, sdTraySh) / 6.0) * 0.19 * smoothstep(-1.5, 2.0, sdTray);
  vec4 outPx = vec4(0.0, 0.0, 0.0, traySh);

  // 2. Outer glass tray (Porter-Duff premultiplied over shadow)
  float trayAlpha = smoothstep(0.85, -0.85, sdTray);
  if (trayAlpha > 0.001) {
    vec2 gTray = gradBox(p, uTray.xy, uTray.zw, uTrayRad);
    vec3 trayCol = shadeGlassSurface(
      p, uTray.xy, uTray.zw, sdTray, gTray,
      max(10.0, uThickness * 0.85),
      uIOR,
      uDispersion * 0.78,
      uFrost,
      0.03,
      0.46,
      false
    );
    outPx.rgb = trayCol * trayAlpha + outPx.rgb * (1.0 - trayAlpha);
    outPx.a = trayAlpha + outPx.a * (1.0 - trayAlpha);
  }

  // 3. Floating contact shadow cast by protruding crystal bubble onto tray & real desktop
  float sdLensSh = sdRoundBox((p - vec2(0.0, 4.0)) - uLens.xy, lensHalf, uLensRad);
  float lensSh = exp(-max(0.0, sdLensSh) / 5.5) * 0.22 * smoothstep(-1.5, 2.5, sdLens);
  outPx.rgb *= (1.0 - lensSh);
  outPx.a = outPx.a + lensSh * (1.0 - outPx.a);

  // 4. Protruding floating active crystal lens bubble
  float lensAlpha = smoothstep(0.85, -0.85, sdLens);
  if (lensAlpha > 0.001) {
    vec2 gLens = gradBox(p, uLens.xy, lensHalf, uLensRad);
    vec3 lensCol = shadeGlassSurface(
      p, uLens.xy, lensHalf, sdLens, gLens,
      uThickness,
      uIOR + 0.04,
      uDispersion,
      0.04,
      0.11,
      0.03,
      true
    );
    outPx.rgb = lensCol * lensAlpha + outPx.rgb * (1.0 - lensAlpha);
    outPx.a = lensAlpha + outPx.a * (1.0 - lensAlpha);
  }

  fragColor = outPx;
}`;

/* ============================================================================
   Shared State & Isolated Canvas Resources
   ============================================================================ */
let card = null, wrapper = null, list = null, pill = null;
let canvas2d = null, ctx2d = null;
let canvasGL10 = null, gl10 = null, gl10Pack = null;
let canvasIOS = null, iosGL = null;

let activeLook = '';
let activeIndex = 0;
let lastPage = null;
let isClip = false;
let enabled = false, hostVisible = true, initialized = false, frame = 0, lastNow = 0;
let w = 0, h = 0, dpr = 1;

// Probe spring & kinetic state
let px = 0, py = 0, pw = 60, ph = 26;
let tx = 0, ty = 0, tw = 60, th = 26;
let trailX = 0, trailY = 0, vx = 0, vy = 0;
let time = 1.4, energy = 0, targetEnergy = 0;
let pulsePos = -60, pulseAmp = 0;
let shock = 0, shockOriginX = 0, shockOriginY = 0;

// Per-skin interactive sub-states
const LG_CHARS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$&*()-_+=/[]{};:<>.,0123456789';
const LG_PALETTE = [[43, 69, 57], [97, 220, 163], [97, 179, 220]];
const lgState = { cols: 0, rows: 0, charW: 10, charH: 12, cells: null, lastTick: 0, switchFlash: 0 };

const popState = { wipe: 0, swatchIdx: 0, swatches: ['#ff2478', '#00d0ff', '#ffde00'], typePass: 0 };

const synthState = {
  phase: 0,
  gridPulses: [],
  stars: Array.from({ length: 26 }, (_, i) => ({
    ang: (i / 26) * Math.PI * 2 + Math.random() * 0.2,
    d: 0.15 + Math.random() * 0.85,
    sp: 0.4 + Math.random() * 0.9
  }))
};

const einkState = { partFlash: 0, fullFlash: 0 };

const IOS_PAD = 18;
const iosState = {
  capture: false,
  batteryMode: false,
  hasLiveDesktop: false,
  darkText: true, // true = on-light (dark ink), false = on-dark (light ink)
  ripple: { x: 0, y: 0, r: 0, a: 0 },
  params: {
    thickness: 20.0,
    ior: 1.42,
    dispersion: 7.0,
    frost: 0.72,
    darkEdge: 0.58,
    fresnel: 0.22,
    glare: 0.90,
    glareAngle: -0.785
  }
};

/* ============================================================================
   WebGL2 Helpers
   ============================================================================ */
function compileShader(gl, type, src) {
  const sh = gl.createShader(type);
  gl.shaderSource(sh, src);
  gl.compileShader(sh);
  if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) {
    console.warn('LR shader compile error:', gl.getShaderInfoLog(sh));
    gl.deleteShader(sh);
    return null;
  }
  return sh;
}

function makeProgram(gl, fragSrc) {
  const vs = compileShader(gl, gl.VERTEX_SHADER, VERT_SRC);
  const fs = compileShader(gl, gl.FRAGMENT_SHADER, fragSrc);
  if (!vs || !fs) return null;
  const p = gl.createProgram();
  gl.attachShader(p, vs);
  gl.attachShader(p, fs);
  gl.linkProgram(p);
  gl.deleteShader(vs);
  gl.deleteShader(fs);
  if (!gl.getProgramParameter(p, gl.LINK_STATUS)) {
    console.warn('LR program link error:', gl.getProgramInfoLog(p));
    gl.deleteProgram(p);
    return null;
  }
  return p;
}

function makeTex(gl) {
  const t = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, t);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
  return t;
}

function ensure2D() {
  if (!canvas2d) {
    canvas2d = document.createElement('canvas');
    canvas2d.className = 'lr-canvas-2d';
    canvas2d.setAttribute('aria-hidden', 'true');
    ctx2d = canvas2d.getContext('2d');
  }
  if (card && canvas2d.parentNode !== card) card.prepend(canvas2d);
}

function ensureGL10() {
  if (!canvasGL10) {
    canvasGL10 = document.createElement('canvas');
    canvasGL10.className = 'lr-canvas-gl';
    canvasGL10.setAttribute('aria-hidden', 'true');
    gl10 = canvasGL10.getContext('webgl2', { alpha: true, antialias: true, premultipliedAlpha: true });
    if (gl10) {
      const prog = makeProgram(gl10, FRACTAL_LIGHT_FRAG);
      if (prog) {
        const vbo = gl10.createBuffer();
        gl10.bindBuffer(gl10.ARRAY_BUFFER, vbo);
        gl10.bufferData(gl10.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl10.STATIC_DRAW);
        gl10Pack = {
          prog, vbo,
          posLoc: gl10.getAttribLocation(prog, 'aPos'),
          uRes: gl10.getUniformLocation(prog, 'u_res'),
          uTime: gl10.getUniformLocation(prog, 'u_time'),
          uProbe: gl10.getUniformLocation(prog, 'u_probe'),
          uProbeSize: gl10.getUniformLocation(prog, 'u_probeSize'),
          uTrail: gl10.getUniformLocation(prog, 'u_trail'),
          uEnergy: gl10.getUniformLocation(prog, 'u_energy'),
          uPulsePos: gl10.getUniformLocation(prog, 'u_pulsePos'),
          uPulseAmp: gl10.getUniformLocation(prog, 'u_pulseAmp'),
          uShock: gl10.getUniformLocation(prog, 'u_shock'),
          uShockOrigin: gl10.getUniformLocation(prog, 'u_shockOrigin')
        };
      }
    }
  }
  if (card && canvasGL10.parentNode !== card) card.prepend(canvasGL10);
  return !!gl10Pack;
}

/* ============================================================================
   ID 11 — Multi-Pass Physical WebGL2 iOS 26/27 Liquid Glass Controller
   ============================================================================ */
function rrect(ctx, x, y, rw, rh, r) {
  const rr = Math.min(r, rw * 0.5, rh * 0.5);
  ctx.beginPath();
  ctx.moveTo(x + rr, y);
  ctx.arcTo(x + rw, y, x + rw, y + rh, rr);
  ctx.arcTo(x + rw, y + rh, x, y + rh, rr);
  ctx.arcTo(x, y + rh, x, y, rr);
  ctx.arcTo(x, y, x + rw, y, rr);
  ctx.closePath();
}

// High-aesthetic Apple studio refraction scene used when live desktop capture is unavailable
// (battery mode, headless Playwright thumbnail rendering, or first frame before desktop BMP arrives)
function paintIOS27StudioBackdrop(sceneCanvas, cw, ch, scale) {
  sceneCanvas.width = Math.max(4, Math.round(cw * scale));
  sceneCanvas.height = Math.max(4, Math.round(ch * scale));
  const ctx = sceneCanvas.getContext('2d');
  ctx.setTransform(scale, 0, 0, scale, 0, 0);

  // Crisp bright Apple iOS 26/27 light glass surface studio gradient
  const bg = ctx.createLinearGradient(0, 0, cw, ch);
  bg.addColorStop(0, '#eef4fc');
  bg.addColorStop(0.48, '#f6f8fd');
  bg.addColorStop(1, '#ecf2fb');
  ctx.fillStyle = bg;
  ctx.fillRect(0, 0, cw, ch);

  // Subtle architectural light hairline grid so bevel Snell refraction bends visible lines!
  ctx.strokeStyle = 'rgba(15,23,42,0.08)';
  ctx.lineWidth = 1;
  for (let x = 14; x < cw; x += 22) {
    ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, ch); ctx.stroke();
  }
  for (let y = 12; y < ch; y += 20) {
    ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(cw, y); ctx.stroke();
  }

  // Tasteful iOS-inspired colorful refraction targets placed near tray rim for realistic prism caustics
  const accents = [
    { x: cw * 0.16, y: ch * 0.24, w: 38, h: 22, c0: '#38bdf8', c1: '#2563eb' },
    { x: cw * 0.48, y: ch * 0.72, w: 46, h: 24, c0: '#60a5fa', c1: '#818cf8' },
    { x: cw * 0.78, y: ch * 0.26, w: 40, h: 22, c0: '#34d399', c1: '#0284c7' },
    { x: cw * 0.30, y: ch * 0.76, w: 32, h: 20, c0: '#fb7185', c1: '#f59e0b' }
  ];
  ctx.save();
  ctx.globalAlpha = 0.42;
  for (const a of accents) {
    const g = ctx.createLinearGradient(a.x - a.w * 0.5, a.y - a.h * 0.5, a.x + a.w * 0.5, a.y + a.h * 0.5);
    g.addColorStop(0, a.c0);
    g.addColorStop(1, a.c1);
    rrect(ctx, a.x - a.w * 0.5, a.y - a.h * 0.5, a.w, a.h, 10);
    ctx.fillStyle = g;
    ctx.fill();
  }
  ctx.restore();
}

function ensureIOS27GL() {
  if (!canvasIOS) {
    canvasIOS = document.createElement('canvas');
    canvasIOS.className = 'lr-ios27-canvas';
    canvasIOS.setAttribute('aria-hidden', 'true');
    const gl = canvasIOS.getContext('webgl2', { alpha: true, antialias: true, premultipliedAlpha: true });
    if (gl) {
      const blurProg = makeProgram(gl, IOS27_BLUR_FRAG);
      const mainProg = makeProgram(gl, IOS27_GLASS_FRAG);
      if (blurProg && mainProg) {
        const vbo = gl.createBuffer();
        gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
        gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), gl.STATIC_DRAW);
        const uMain = {};
        [
          'uSharpTex', 'uBlurTex', 'uRes', 'uOrigin', 'uSpan',
          'uTray', 'uTrayRad', 'uLens', 'uLensRad', 'uLensVel',
          'uThickness', 'uIOR', 'uDispersion', 'uFrost', 'uDarkEdge',
          'uFresnel', 'uGlare', 'uGlareAngle', 'uRipple'
        ].forEach(name => { uMain[name] = gl.getUniformLocation(mainProg, name); });
        iosGL = {
          gl, blurProg, mainProg, vbo,
          sharpTex: makeTex(gl),
          blurTexA: makeTex(gl),
          blurTexB: makeTex(gl),
          fboA: gl.createFramebuffer(),
          fboB: gl.createFramebuffer(),
          uBlurTex: gl.getUniformLocation(blurProg, 'uTex'),
          uBlurDir: gl.getUniformLocation(blurProg, 'uDir'),
          uMain,
          sceneCanvas: document.createElement('canvas'),
          bw: 0, bh: 0, cw: 0, ch: 0, cdpr: 0,
          studioDirty: true
        };
      }
    }
  }
  if (wrapper && card && canvasIOS.parentNode !== wrapper) {
    wrapper.style.position = 'relative';
    card.before(canvasIOS);
  }
  return !!iosGL;
}

function bindIOSQuad(prog) {
  const gl = iosGL.gl;
  gl.useProgram(prog);
  gl.bindBuffer(gl.ARRAY_BUFFER, iosGL.vbo);
  const loc = gl.getAttribLocation(prog, 'aPos');
  gl.enableVertexAttribArray(loc);
  gl.vertexAttribPointer(loc, 2, gl.FLOAT, false, 0, 0);
}

function uploadIOS27Source(source, srcW, srcH) {
  if (!iosGL) return;
  const gl = iosGL.gl;
  gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, true);
  gl.activeTexture(gl.TEXTURE0);
  gl.bindTexture(gl.TEXTURE_2D, iosGL.sharpTex);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, source);

  const bw = Math.max(2, Math.round(srcW * 0.5));
  const bh = Math.max(2, Math.round(srcH * 0.5));
  if (bw !== iosGL.bw || bh !== iosGL.bh) {
    iosGL.bw = bw;
    iosGL.bh = bh;
    [[iosGL.fboA, iosGL.blurTexA], [iosGL.fboB, iosGL.blurTexB]].forEach(([fbo, tex]) => {
      gl.bindTexture(gl.TEXTURE_2D, tex);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, bw, bh, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0);
    });
  }

  // Separable 2-pass Gaussian pre-blur (kube.io & liquid-glass-studio pipeline)
  const r = 1.85;
  bindIOSQuad(iosGL.blurProg);
  gl.viewport(0, 0, bw, bh);
  gl.uniform1i(iosGL.uBlurTex, 0);

  gl.bindFramebuffer(gl.FRAMEBUFFER, iosGL.fboA);
  gl.activeTexture(gl.TEXTURE0);
  gl.bindTexture(gl.TEXTURE_2D, iosGL.sharpTex);
  gl.uniform2f(iosGL.uBlurDir, r / bw, 0);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);

  gl.bindFramebuffer(gl.FRAMEBUFFER, iosGL.fboB);
  gl.bindTexture(gl.TEXTURE_2D, iosGL.blurTexA);
  gl.uniform2f(iosGL.uBlurDir, 0, r / bh);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);

  gl.bindFramebuffer(gl.FRAMEBUFFER, iosGL.fboA);
  gl.bindTexture(gl.TEXTURE_2D, iosGL.blurTexB);
  gl.uniform2f(iosGL.uBlurDir, (r * 1.4) / bw, 0);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);

  gl.bindFramebuffer(gl.FRAMEBUFFER, iosGL.fboB);
  gl.bindTexture(gl.TEXTURE_2D, iosGL.blurTexA);
  gl.uniform2f(iosGL.uBlurDir, 0, (r * 1.4) / bh);
  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);

  gl.bindFramebuffer(gl.FRAMEBUFFER, null);
}

function applyIOS27Luma(luma) {
  if (typeof luma !== 'number' || !Number.isFinite(luma)) return;
  if (luma >= 54) iosState.darkText = true;
  else if (luma <= 44) iosState.darkText = false;
  if (card && activeLook === 'lr-ios27-glass') {
    card.classList.toggle('ios27-on-light', iosState.darkText);
    card.classList.toggle('ios27-on-dark', !iosState.darkText);
  }
}

function wantsIOS27Capture() {
  return activeLook === 'lr-ios27-glass' && hostVisible && !document.hidden && !!card && !card.hidden && !iosState.batteryMode;
}

function syncIOS27Capture() {
  const want = wantsIOS27Capture();
  if (iosState.capture !== want) {
    iosState.capture = want;
    host?.postMessage({ action: 'glassCapture', enabled: want });
  }
}

host?.addEventListener('message', async event => {
  if (event.data?.type === 'glass-power') {
    iosState.batteryMode = !!event.data.battery;
    if (iosState.batteryMode) {
      iosState.hasLiveDesktop = false;
      if (iosGL) iosGL.studioDirty = true;
    }
    syncIOS27Capture();
    return;
  }
  if (event.data?.type !== 'desktop-frame') return;
  if (activeLook !== 'lr-ios27-glass') return;
  applyIOS27Luma(event.data.luma);
  try {
    if (!wantsIOS27Capture() || !ensureIOS27GL()) return;
    const img = new Image();
    img.src = event.data.url;
    await img.decode();
    if (wantsIOS27Capture() && img.naturalWidth > 0 && img.naturalHeight > 0) {
      uploadIOS27Source(img, img.naturalWidth, img.naturalHeight);
      iosState.hasLiveDesktop = true;
      drawIOS27Glass();
    }
  } catch (err) {
    console.warn('IOS27 desktop frame decode failed:', err);
  } finally {
    host?.postMessage({ action: 'glassFrameReady' });
  }
});

function drawIOS27Glass() {
  if (!iosGL || !canvasIOS || !card) return;
  const cw = Math.max(2, w + IOS_PAD * 2);
  const ch = Math.max(2, h + IOS_PAD * 2);
  if (iosGL.cw !== cw || iosGL.ch !== ch || iosGL.cdpr !== dpr) {
    iosGL.cw = cw;
    iosGL.ch = ch;
    iosGL.cdpr = dpr;
    canvasIOS.width = Math.round(cw * dpr);
    canvasIOS.height = Math.round(ch * dpr);
    canvasIOS.style.left = (-IOS_PAD) + 'px';
    canvasIOS.style.top = (-IOS_PAD) + 'px';
    canvasIOS.style.width = cw + 'px';
    canvasIOS.style.height = ch + 'px';
    iosGL.studioDirty = true;
  }

  if (!iosState.hasLiveDesktop && iosGL.studioDirty) {
    paintIOS27StudioBackdrop(iosGL.sceneCanvas, cw, ch, dpr);
    uploadIOS27Source(iosGL.sceneCanvas, iosGL.sceneCanvas.width, iosGL.sceneCanvas.height);
    iosGL.studioDirty = false;
  }

  const gl = iosGL.gl, u = iosGL.uMain, p = iosState.params;
  gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  gl.viewport(0, 0, canvasIOS.width, canvasIOS.height);
  gl.clearColor(0, 0, 0, 0);
  gl.clear(gl.COLOR_BUFFER_BIT);
  bindIOSQuad(iosGL.mainProg);

  gl.activeTexture(gl.TEXTURE0);
  gl.bindTexture(gl.TEXTURE_2D, iosGL.sharpTex);
  gl.uniform1i(u.uSharpTex, 0);
  gl.activeTexture(gl.TEXTURE1);
  gl.bindTexture(gl.TEXTURE_2D, iosGL.blurTexB);
  gl.uniform1i(u.uBlurTex, 1);

  let ox = 0, oy = 0, sx = 1, sy = 1;
  if (iosState.hasLiveDesktop) {
    const rect = canvasIOS.getBoundingClientRect();
    const vw = Math.max(1, window.innerWidth);
    const vh = Math.max(1, window.innerHeight);
    ox = rect.left / vw;
    oy = rect.top / vh;
    sx = rect.width / vw;
    sy = rect.height / vh;
  }
  gl.uniform2f(u.uRes, cw, ch);
  gl.uniform2f(u.uOrigin, ox, oy);
  gl.uniform2f(u.uSpan, sx, sy);

  const trayRad = isClip ? 20 : h * 0.5;
  gl.uniform4f(u.uTray, IOS_PAD + w * 0.5, IOS_PAD + h * 0.5, w * 0.5, h * 0.5);
  gl.uniform1f(u.uTrayRad, trayRad);

  const padX = isClip ? 3 : 6;
  const padY = isClip ? 2 : 7;
  const lensW = pw + padX * 2;
  const lensH = ph + padY * 2;
  gl.uniform4f(u.uLens, IOS_PAD + px + pw * 0.5, IOS_PAD + py + ph * 0.5, lensW * 0.5, lensH * 0.5);
  gl.uniform1f(u.uLensRad, isClip ? 12 : lensH * 0.5);
  gl.uniform2f(u.uLensVel, vx, vy);

  gl.uniform1f(u.uThickness, p.thickness);
  gl.uniform1f(u.uIOR, p.ior);
  gl.uniform1f(u.uDispersion, p.dispersion);
  gl.uniform1f(u.uFrost, p.frost);
  gl.uniform1f(u.uDarkEdge, p.darkEdge);
  gl.uniform1f(u.uFresnel, p.fresnel);
  gl.uniform1f(u.uGlare, p.glare);
  // Subtle real-time studio light shimmer along curved rim (keeps optical glass alive!)
  gl.uniform1f(u.uGlareAngle, p.glareAngle + Math.sin(time * 0.85) * 0.09);
  gl.uniform4f(u.uRipple, iosState.ripple.x, iosState.ripple.y, iosState.ripple.r, iosState.ripple.a);

  gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
}

/* ============================================================================
   ID 10 — WebGL2 Iridescent Silk (with 2D Fallback)
   ============================================================================ */
function drawFractalLight() {
  if (gl10 && gl10Pack && !canvasGL10.hidden) {
    const p = gl10Pack;
    gl10.viewport(0, 0, canvasGL10.width, canvasGL10.height);
    gl10.useProgram(p.prog);
    gl10.bindBuffer(gl10.ARRAY_BUFFER, p.vbo);
    gl10.enableVertexAttribArray(p.posLoc);
    gl10.vertexAttribPointer(p.posLoc, 2, gl10.FLOAT, false, 0, 0);
    gl10.uniform2f(p.uRes, w, h);
    gl10.uniform1f(p.uTime, time);
    gl10.uniform2f(p.uProbe, px + pw * 0.5, py + ph * 0.5);
    gl10.uniform2f(p.uProbeSize, pw, ph);
    gl10.uniform2f(p.uTrail, trailX, trailY);
    gl10.uniform1f(p.uEnergy, energy);
    gl10.uniform1f(p.uPulsePos, pulsePos);
    gl10.uniform1f(p.uPulseAmp, pulseAmp);
    gl10.uniform1f(p.uShock, shock);
    gl10.uniform2f(p.uShockOrigin, shockOriginX, shockOriginY);
    gl10.drawArrays(gl10.TRIANGLE_STRIP, 0, 4);
    return;
  }
  if (!ctx2d) return;
  const g = ctx2d.createLinearGradient(0, 0, w, h);
  g.addColorStop(0, '#fae0ee');
  g.addColorStop(0.5, '#e2d6fa');
  g.addColorStop(1, '#cdecf9');
  ctx2d.fillStyle = g;
  ctx2d.fillRect(0, 0, w, h);
}

/* ============================================================================
   ID 8 — React Bits LetterGlitch
   ============================================================================ */
function pickLGRGB(preferBright) {
  if (preferBright) return Math.random() < 0.52 ? LG_PALETTE[1] : LG_PALETTE[2];
  const r = Math.random();
  if (r < 0.44) return LG_PALETTE[0];
  if (r < 0.74) return LG_PALETTE[1];
  return LG_PALETTE[2];
}

function rebuildLGGrid() {
  const cols = Math.max(1, Math.ceil(w / lgState.charW));
  const rows = Math.max(1, Math.ceil(h / lgState.charH));
  if (lgState.cols === cols && lgState.rows === rows && lgState.cells) return;
  lgState.cols = cols;
  lgState.rows = rows;
  lgState.cells = Array.from({ length: cols * rows }, () => {
    const c = pickLGRGB(false);
    return {
      ch: LG_CHARS[Math.floor(Math.random() * LG_CHARS.length)],
      r: c[0], g: c[1], b: c[2],
      sr: c[0], sg: c[1], sb: c[2],
      tr: c[0], tg: c[1], tb: c[2],
      prog: 1.0
    };
  });
}

function stepLG(dt) {
  rebuildLGGrid();
  lgState.switchFlash = Math.max(0, lgState.switchFlash - dt * 3.4);
  const tickInterval = Math.max(0.022, 0.055 - energy * 0.024);
  lgState.lastTick += dt;
  const cells = lgState.cells;
  if (lgState.lastTick >= tickInterval && cells) {
    lgState.lastTick = 0;
    const updateCount = Math.max(2, Math.floor(cells.length * (0.05 + energy * 0.08)));
    for (let i = 0; i < updateCount; i++) {
      const cell = cells[Math.floor(Math.random() * cells.length)];
      cell.ch = LG_CHARS[Math.floor(Math.random() * LG_CHARS.length)];
      cell.sr = cell.r; cell.sg = cell.g; cell.sb = cell.b;
      const nt = pickLGRGB(false);
      cell.tr = nt[0]; cell.tg = nt[1]; cell.tb = nt[2];
      cell.prog = 0;
    }
  }
  if (cells) {
    const stepP = dt * 3.8;
    for (let i = 0; i < cells.length; i++) {
      const c = cells[i];
      if (c.prog < 1) {
        c.prog = Math.min(1, c.prog + stepP);
        c.r = c.sr + (c.tr - c.sr) * c.prog;
        c.g = c.sg + (c.tg - c.sg) * c.prog;
        c.b = c.sb + (c.tb - c.sb) * c.prog;
      }
    }
  }
}

function drawLetterGlitch() {
  if (!ctx2d) return;
  rebuildLGGrid();
  const ctx = ctx2d;
  ctx.clearRect(0, 0, w, h);
  ctx.fillStyle = '#050709';
  ctx.fillRect(0, 0, w, h);

  const { cols, rows, charW, charH, cells } = lgState;
  if (!cells) return;
  const cx = px + pw * 0.5, cy = py + ph * 0.5;
  const shockR = (1 - shock) * Math.max(w, h) * 1.1;

  ctx.font = '700 10.5px "Cascadia Mono","JetBrains Mono",Consolas,monospace';
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';

  for (let r = 0; r < rows; r++) {
    const y = r * charH + charH * 0.5;
    for (let c = 0; c < cols; c++) {
      const x = c * charW + charW * 0.5;
      const cell = cells[r * cols + c];
      const distP = Math.hypot(x - cx, y - cy);
      const nearP = Math.exp(-(distP * distP) / (56 * 56));
      let wave = 0;
      if (pulseAmp > 0.01) wave = Math.exp(-Math.pow((x - pulsePos) / 36, 2)) * pulseAmp;
      let ring = 0;
      if (shock > 0.01) ring = Math.exp(-Math.pow((Math.hypot(x - shockOriginX, y - shockOriginY) - shockR) / 16, 2)) * shock;
      const alpha = Math.min(0.98, 0.62 + nearP * 0.24 + wave * 0.36 + ring * 0.42);
      const rr = Math.min(255, Math.round(cell.r + (wave * 75 + ring * 110)));
      const gg = Math.min(255, Math.round(cell.g + (wave * 65 + ring * 95)));
      const bb = Math.min(255, Math.round(cell.b + (wave * 65 + ring * 95)));
      ctx.fillStyle = `rgba(${rr},${gg},${bb},${alpha.toFixed(3)})`;
      ctx.fillText(cell.ch, x, y);
    }
  }

  const cVig = ctx.createRadialGradient(w * 0.5, h * 0.5, 4, w * 0.5, h * 0.5, Math.max(w * 0.52, h * 0.85));
  cVig.addColorStop(0, 'rgba(5,7,9,0.34)');
  cVig.addColorStop(0.65, 'rgba(5,7,9,0.18)');
  cVig.addColorStop(1, 'rgba(5,7,9,0)');
  ctx.fillStyle = cVig;
  ctx.fillRect(0, 0, w, h);

  const oVig = ctx.createRadialGradient(w * 0.5, h * 0.5, Math.min(w, h) * 0.42, w * 0.5, h * 0.5, Math.max(w, h) * 0.72);
  oVig.addColorStop(0, 'rgba(0,0,0,0)');
  oVig.addColorStop(1, 'rgba(3,5,7,0.56)');
  ctx.fillStyle = oVig;
  ctx.fillRect(0, 0, w, h);

  const aGlow = ctx.createRadialGradient(cx, cy, 4, cx, cy, Math.max(46, pw * 0.85));
  aGlow.addColorStop(0, `rgba(97,220,163,${(0.20 + lgState.switchFlash * 0.16).toFixed(3)})`);
  aGlow.addColorStop(0.6, 'rgba(97,179,220,0.08)');
  aGlow.addColorStop(1, 'rgba(5,7,9,0)');
  ctx.fillStyle = aGlow;
  ctx.fillRect(0, 0, w, h);
}

/* ============================================================================
   ID 18 — Andy Warhol Silkscreen Pop (Option B)
   ============================================================================ */
function drawPopSilk() {
  if (!ctx2d) return;
  const ctx = ctx2d;
  ctx.clearRect(0, 0, w, h);
  const col = popState.swatches[popState.swatchIdx % 3];

  ctx.fillStyle = 'rgba(17,17,17,0.035)';
  for (let y = 4; y < h; y += 6) {
    for (let x = 4; x < w; x += 6) {
      if ((x + y) % 12 === 0) ctx.fillRect(x, y, 1.2, 1.2);
    }
  }

  if (popState.typePass > 0.02) {
    const a = popState.typePass;
    ctx.fillStyle = `rgba(255,36,120,${(a * 0.22).toFixed(3)})`;
    for (let x = 6; x < w; x += 9) {
      for (let y = 5; y < h; y += 9) {
        if (Math.sin(x * 0.08 - y * 0.08 + (1 - a) * 6) > 0.25) {
          ctx.beginPath(); ctx.arc(x, y, 1.6 * a, 0, Math.PI * 2); ctx.fill();
        }
      }
    }
  }

  // Offset print shadow + cream paper base so black text stays 100% readable mid-squeegee!
  const x = px, y = py, bw = pw, bh = ph;
  ctx.fillStyle = '#111111';
  ctx.fillRect(x + 2.5, y + 2.5, bw, bh);
  ctx.fillStyle = '#faf6eb';
  ctx.fillRect(x, y, bw, bh);

  ctx.save();
  ctx.beginPath();
  ctx.rect(x, y, bw, bh);
  ctx.clip();

  const prog = 1 - popState.wipe;
  const wipeX = x - 14 + prog * (bw + 28);
  ctx.fillStyle = col;
  ctx.beginPath();
  ctx.moveTo(x - 10, y);
  ctx.lineTo(wipeX + 10, y);
  ctx.lineTo(wipeX - 6, y + bh);
  ctx.lineTo(x - 10, y + bh);
  ctx.closePath();
  ctx.fill();

  if (popState.wipe > 0.04) {
    ctx.strokeStyle = '#111111';
    ctx.lineWidth = 2.4;
    ctx.beginPath();
    ctx.moveTo(wipeX + 10, y - 2);
    ctx.lineTo(wipeX - 6, y + bh + 2);
    ctx.stroke();
  }
  ctx.restore();

  ctx.strokeStyle = '#111111';
  ctx.lineWidth = 1.8;
  ctx.strokeRect(x + 0.5, y + 0.5, bw - 1, bh - 1);

  if (shock > 0.02) {
    const sx = (1 - shock) * (w + 120) - 60;
    ctx.save();
    ctx.fillStyle = `rgba(0,208,255,${(shock * 0.28).toFixed(3)})`;
    ctx.beginPath();
    ctx.moveTo(sx, 0); ctx.lineTo(sx + 42, 0); ctx.lineTo(sx + 18, h); ctx.lineTo(sx - 24, h);
    ctx.closePath(); ctx.fill();
    ctx.fillStyle = `rgba(255,36,120,${(shock * 0.24).toFixed(3)})`;
    ctx.beginPath();
    ctx.moveTo(sx + 16, 0); ctx.lineTo(sx + 48, 0); ctx.lineTo(sx + 24, h); ctx.lineTo(sx - 8, h);
    ctx.closePath(); ctx.fill();
    ctx.restore();
  }
}

/* ============================================================================
   ID 19 — Synthwave Hyperspeed Stars + 3D Grid-Line Pulses (Option A)
   ============================================================================ */
function drawSynthHyper() {
  if (!ctx2d) return;
  const ctx = ctx2d;
  ctx.clearRect(0, 0, w, h);
  const cx = px + pw * 0.5, cy = py + ph * 0.5;
  const horizon = isClip ? Math.max(38, Math.min(h - 42, cy)) : h * 0.40;

  const sky = ctx.createLinearGradient(0, 0, 0, horizon + 4);
  sky.addColorStop(0, '#0b031d');
  sky.addColorStop(0.65, '#1d083d');
  sky.addColorStop(1, '#3b0f5e');
  ctx.fillStyle = sky;
  ctx.fillRect(0, 0, w, horizon + 4);

  const floor = ctx.createLinearGradient(0, horizon, 0, h);
  floor.addColorStop(0, '#16062c');
  floor.addColorStop(1, '#090214');
  ctx.fillStyle = floor;
  ctx.fillRect(0, horizon, w, h - horizon);

  const sunR = isClip ? 24 : 15.5;
  const sunY = horizon - sunR * 0.22;

  const halo = ctx.createRadialGradient(cx, sunY, sunR * 0.5, cx, sunY, sunR * 2.8);
  halo.addColorStop(0, `rgba(255,82,168,${(0.32 + energy * 0.16).toFixed(3)})`);
  halo.addColorStop(1, 'rgba(255,46,196,0)');
  ctx.fillStyle = halo;
  ctx.fillRect(cx - sunR * 3, 0, sunR * 6, horizon + 10);

  const sunGrad = ctx.createLinearGradient(cx, sunY - sunR, cx, sunY + sunR);
  sunGrad.addColorStop(0, '#ffec6e');
  sunGrad.addColorStop(0.52, '#ff7b3a');
  sunGrad.addColorStop(1, '#ff2ec4');
  ctx.save();
  ctx.beginPath(); ctx.arc(cx, sunY, sunR, 0, Math.PI * 2); ctx.clip();
  ctx.fillStyle = sunGrad;
  ctx.fillRect(cx - sunR, sunY - sunR, sunR * 2, sunR * 2);
  ctx.fillStyle = '#1e083b';
  for (let s = 1; s <= 4; s++) {
    const sy = sunY + s * (sunR * 0.21);
    ctx.fillRect(cx - sunR, sy, sunR * 2, 0.7 + s * 0.45);
  }
  ctx.restore();

  const depth = Math.max(12, h - horizon);
  ctx.lineWidth = 0.85;
  for (let i = -12; i <= 12; i++) {
    const distF = Math.exp(-Math.abs(i) * 0.16);
    ctx.strokeStyle = `rgba(46,242,255,${(0.18 + distF * 0.36 + energy * 0.14).toFixed(3)})`;
    ctx.beginPath();
    ctx.moveTo(cx + i * 5, horizon);
    ctx.lineTo(cx + i * 48, h + 6);
    ctx.stroke();
  }
  const rows = isClip ? 11 : 7;
  for (let i = 0; i < rows; i++) {
    const t = (i / rows + synthState.phase) % 1;
    const y = horizon + t * t * depth;
    ctx.strokeStyle = `rgba(255,46,196,${(0.16 + t * 0.56 + energy * 0.18).toFixed(3)})`;
    ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke();
  }

  ctx.strokeStyle = `rgba(255,70,210,${(0.7 + energy * 0.25).toFixed(3)})`;
  ctx.lineWidth = 1.2;
  ctx.beginPath(); ctx.moveTo(0, horizon); ctx.lineTo(w, horizon); ctx.stroke();

  // Hyperspeed starlight streaks in the twilight sky
  ctx.save();
  ctx.beginPath(); ctx.rect(0, 0, w, horizon); ctx.clip();
  const streakBoost = 0.04 + energy * 0.28 + shock * 0.35;
  for (const s of synthState.stars) {
    const r0 = s.d * Math.max(w * 0.5, 160);
    const r1 = Math.max(2, r0 * (1 - streakBoost));
    const x0 = cx + Math.cos(s.ang) * r0, y0 = horizon - Math.abs(Math.sin(s.ang)) * r0 * 0.45;
    const x1 = cx + Math.cos(s.ang) * r1, y1 = horizon - Math.abs(Math.sin(s.ang)) * r1 * 0.45;
    ctx.strokeStyle = `rgba(210,248,255,${Math.min(0.95, 0.28 + energy * 0.55).toFixed(3)})`;
    ctx.lineWidth = energy > 0.25 ? 1.4 : 1.0;
    ctx.beginPath(); ctx.moveTo(x1, y1); ctx.lineTo(x0, y0); ctx.stroke();
  }
  ctx.restore();

  // Glowing energy pulses racing strictly along 3D perspective floor rays
  for (const p of synthState.gridPulses) {
    const tHead = Math.min(1, p.t);
    const tTail = Math.max(0, p.t - 0.28);
    const yH = horizon + tHead * tHead * depth;
    const yT = horizon + tTail * tTail * depth;
    const xH = cx + p.lane * (5 + tHead * tHead * 43);
    const xT = cx + p.lane * (5 + tTail * tTail * 43);
    const g = ctx.createLinearGradient(xT, yT, xH, yH);
    g.addColorStop(0, 'rgba(46,242,255,0)');
    g.addColorStop(0.75, p.col);
    g.addColorStop(1, '#ffffff');
    ctx.strokeStyle = g;
    ctx.lineWidth = 1.6 + tHead * 1.4;
    ctx.beginPath(); ctx.moveTo(xT, yT); ctx.lineTo(xH, yH); ctx.stroke();
  }

  if (shock > 0.02) {
    const cr = sunR + (1 - shock) * 44;
    ctx.strokeStyle = `rgba(255,220,100,${(shock * 0.9).toFixed(3)})`;
    ctx.lineWidth = 2.0;
    ctx.beginPath(); ctx.arc(cx, sunY, cr, 0, Math.PI * 2); ctx.stroke();

    const span = (1 - shock) * w;
    ctx.strokeStyle = `rgba(46,242,255,${(shock * 0.95).toFixed(3)})`;
    ctx.lineWidth = 2.6;
    ctx.beginPath(); ctx.moveTo(cx - span, horizon); ctx.lineTo(cx + span, horizon); ctx.stroke();
  }
}

/* ============================================================================
   ID 28 — reMarkable Paper Pro Electrophoretic E-Ink (Option A)
   ============================================================================ */
function drawEinkRM() {
  if (!ctx2d) return;
  const ctx = ctx2d;
  ctx.clearRect(0, 0, w, h);

  ctx.fillStyle = 'rgba(28,25,20,0.032)';
  for (let y = 2; y < h; y += 4) {
    for (let x = (y % 8 === 2 ? 2 : 0); x < w; x += 6) {
      ctx.fillRect(x, y, 1, 1);
    }
  }

  const ruleY = h - 2.5;
  ctx.fillStyle = 'rgba(200,75,49,0.22)';
  ctx.fillRect(8, ruleY, Math.max(0, w - 16), 1.5);
  ctx.fillStyle = '#c84b31';
  ctx.fillRect(px + 2, ruleY - 0.5, Math.max(8, pw - 4), 2.2);

  if (pulseAmp > 0.02) {
    for (let x = 8; x < w - 8; x += 3) {
      const d = Math.exp(-Math.pow((x - pulsePos) / 30, 2)) * pulseAmp;
      if (d > 0.22) {
        ctx.fillStyle = d > 0.55 ? '#181816' : '#c84b31';
        ctx.fillRect(x, ruleY - 2.5 * d, 2, 2 + 2.5 * d);
      }
    }
  }

  const pf = einkState.partFlash;
  const x0 = Math.round(px), y0 = Math.round(py), bw = Math.round(pw), bh = Math.round(ph);
  if (pf > 0.68) {
    ctx.fillStyle = '#ffffff';
    ctx.fillRect(x0, y0, bw, bh);
    ctx.strokeStyle = '#141412';
    ctx.lineWidth = 1.5;
    ctx.strokeRect(x0 + 0.5, y0 + 0.5, bw - 1, bh - 1);
  } else if (pf > 0.02) {
    const prog = 1 - pf / 0.68;
    const thresh = prog * 16;
    const cell = 2;
    ctx.fillStyle = '#181816';
    for (let dy = 0; dy < bh; dy += cell) {
      const by = (dy >> 1) & 3;
      for (let dx = 0; dx < bw; dx += cell) {
        const bx = (dx >> 1) & 3;
        if (BAYER4[by * 4 + bx] <= thresh) ctx.fillRect(x0 + dx, y0 + dy, cell, cell);
      }
    }
  } else {
    ctx.fillStyle = '#181816';
    ctx.fillRect(x0, y0, bw, bh);
  }

  const ff = einkState.fullFlash;
  if (ff > 0.55) {
    ctx.fillStyle = 'rgba(20,20,18,0.82)';
    ctx.fillRect(0, 0, w, h);
  } else if (ff > 0.12) {
    const clr = (ff - 0.12) / 0.43;
    ctx.fillStyle = 'rgba(24,24,22,0.55)';
    for (let y = 0; y < h; y += 3) {
      const by = (y % 12) >> 2;
      for (let x = 0; x < w; x += 3) {
        const bx = (x % 12) >> 2;
        if (BAYER4[(by & 3) * 4 + (bx & 3)] < clr * 16) ctx.fillRect(x, y, 2, 2);
      }
    }
  }
}

/* ============================================================================
   ID 29 — Swiss Kinetic Grid
   ============================================================================ */
function drawSwissGrid() {
  if (!ctx2d) return;
  const ctx = ctx2d;
  ctx.clearRect(0, 0, w, h);
  const mod = 12;
  const cx = px + pw * 0.5;

  ctx.strokeStyle = 'rgba(17,17,17,0.075)';
  ctx.lineWidth = 0.75;
  for (let x = mod; x < w; x += mod) {
    ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, h); ctx.stroke();
  }
  for (let y = mod; y < h; y += mod) {
    ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke();
  }

  const scanX = ((time * 95) % (w + 80)) - 40;
  for (let x = mod; x < w; x += mod * 2) {
    const nearScan = Math.exp(-Math.pow((x - scanX) / 28, 2));
    const nearPulse = pulseAmp > 0.01 ? Math.exp(-Math.pow((x - pulsePos) / 34, 2)) * pulseAmp : 0;
    const act = Math.min(1, nearScan * 0.55 + nearPulse * 1.0);
    if (act > 0.12) {
      ctx.strokeStyle = `rgba(227,6,19,${(0.2 + act * 0.72).toFixed(3)})`;
      ctx.lineWidth = 1;
      for (let y = mod; y < h; y += mod) {
        ctx.beginPath();
        ctx.moveTo(x - 2.5, y); ctx.lineTo(x + 2.5, y);
        ctx.moveTo(x, y - 2.5); ctx.lineTo(x, y + 2.5);
        ctx.stroke();
      }
    }
  }

  ctx.fillStyle = '#e30613';
  ctx.fillRect(px, 0, pw, 2.5);
  ctx.fillRect(px, h - 2.5, pw, 2.5);
  ctx.fillRect(px - 1, 0, 1.5, 6);
  ctx.fillRect(px + pw - 0.5, 0, 1.5, 6);
  if (Math.abs(cx - trailX) > 4) {
    const x0 = Math.min(cx, trailX), x1 = Math.max(cx, trailX);
    ctx.fillStyle = 'rgba(227,6,19,0.22)';
    ctx.fillRect(x0, py, x1 - x0, ph);
  }

  if (shock > 0.01) {
    const span = (1 - shock) * Math.max(w, h) * 1.1;
    const snapSpan = Math.round(span / mod) * mod;
    ctx.strokeStyle = `rgba(227,6,19,${(shock * 0.95).toFixed(3)})`;
    ctx.lineWidth = 2;
    ctx.strokeRect(shockOriginX - snapSpan, 1, snapSpan * 2, h - 2);
    ctx.fillStyle = `rgba(227,6,19,${(shock * 0.16).toFixed(3)})`;
    ctx.fillRect(shockOriginX - snapSpan, 1, 8, h - 2);
    ctx.fillRect(shockOriginX + snapSpan - 8, 1, 8, h - 2);
  }
}

/* ============================================================================
   Main Frame Step, Render Dispatch & Interactive Events
   ============================================================================ */
function stepPhysics(dt) {
  dt = Math.min(0.032, Math.max(0, dt));
  targetEnergy *= Math.max(0, 1 - 2.3 * dt);
  if (targetEnergy < 0.004) targetEnergy = 0;
  if (energy < targetEnergy) energy += (targetEnergy - energy) * Math.min(1, 16 * dt);
  else { energy *= Math.max(0, 1 - 2.1 * dt); if (energy < 0.003) energy = 0; }

  if (pulseAmp > 0.003) {
    pulsePos += Math.max(w, 340) * 1.95 * dt;
    pulseAmp *= Math.max(0, 1 - 1.7 * dt);
  } else pulseAmp = 0;

  if (shock > 0) shock = Math.max(0, shock - dt * 1.85);
  time += dt * (1 + energy * 1.15);

  const k = 1 - Math.exp(-20 * dt);
  const ox = px, oy = py;
  px += (tx - px) * k;
  py += (ty - py) * k;
  pw += (tw - pw) * k;
  ph += (th - ph) * k;
  const rvx = dt > 0 ? (px - ox) / dt : 0;
  const rvy = dt > 0 ? (py - oy) / dt : 0;
  vx += (rvx - vx) * Math.min(1, 16 * dt);
  vy += (rvy - vy) * Math.min(1, 16 * dt);

  const kt = 1 - Math.exp(-5.8 * dt);
  trailX += ((px + pw * 0.5) - trailX) * kt;
  trailY += ((py + ph * 0.5) - trailY) * kt;

  if (activeLook === 'lr-letterglitch') {
    stepLG(dt);
  } else if (activeLook === 'lr-pop-silk') {
    popState.wipe = Math.max(0, popState.wipe - dt * 3.9);
    popState.typePass = Math.max(0, popState.typePass - dt * 3.0);
  } else if (activeLook === 'lr-synth-hyper') {
    synthState.phase = (synthState.phase + dt * (0.28 + energy * 0.55)) % 1;
    synthState.gridPulses = synthState.gridPulses.filter(p => {
      p.t += dt * (1.25 + energy * 1.1);
      return p.t < 1.15;
    });
    for (const s of synthState.stars) {
      s.d += dt * s.sp * (0.14 + energy * 1.45);
      if (s.d > 1.25) s.d = 0.08 + Math.random() * 0.15;
    }
  } else if (activeLook === 'lr-eink-rm') {
    einkState.partFlash = Math.max(0, einkState.partFlash - dt * 5.0);
    einkState.fullFlash = Math.max(0, einkState.fullFlash - dt * 5.8);
  } else if (activeLook === 'lr-ios27-glass') {
    if (iosState.ripple.a > 0.004) {
      iosState.ripple.r += dt * 190;
      iosState.ripple.a *= Math.max(0, 1 - 2.6 * dt);
    } else iosState.ripple.a = 0;
  }
}

function paint() {
  if (pill) {
    pill.style.transform = `translate3d(${px.toFixed(2)}px,${py.toFixed(2)}px,0)`;
    pill.style.width = pw.toFixed(2) + 'px';
    pill.style.height = ph.toFixed(2) + 'px';
  }
  if (activeLook === 'lr-letterglitch') drawLetterGlitch();
  else if (activeLook === 'lr-fractal-light') drawFractalLight();
  else if (activeLook === 'lr-ios27-glass') drawIOS27Glass();
  else if (activeLook === 'lr-pop-silk') drawPopSilk();
  else if (activeLook === 'lr-synth-hyper') drawSynthHyper();
  else if (activeLook === 'lr-eink-rm') drawEinkRM();
  else if (activeLook === 'lr-swiss-grid') drawSwissGrid();
}

function tick(now) {
  frame = 0;
  if (!enabled || !hostVisible || document.hidden) return;
  const dt = lastNow ? Math.min(0.032, (now - lastNow) / 1000) : 0.016;
  lastNow = now;
  stepPhysics(dt);
  paint();
  frame = requestAnimationFrame(tick);
}

function cancel() {
  if (frame) cancelAnimationFrame(frame);
  frame = 0;
  lastNow = 0;
}

function onSelect(idx) {
  if (!LR_LOOKS.has(activeLook)) return;
  if (typeof idx === 'number') activeIndex = idx;
  if (activeLook === 'lr-letterglitch') {
    lgState.switchFlash = 1.0;
    if (lgState.cells) {
      const cx = tx + tw * 0.5, cy = ty + th * 0.5;
      const { cols, rows, charW, charH, cells } = lgState;
      for (let r = 0; r < rows; r++) {
        const y = r * charH + charH * 0.5;
        for (let c = 0; c < cols; c++) {
          const x = c * charW + charW * 0.5;
          if (Math.hypot(x - cx, y - cy) < Math.max(tw * 0.85, 52) && Math.random() < 0.72) {
            const cell = cells[r * cols + c];
            cell.ch = LG_CHARS[Math.floor(Math.random() * LG_CHARS.length)];
            cell.sr = cell.r; cell.sg = cell.g; cell.sb = cell.b;
            const nt = pickLGRGB(true);
            cell.tr = nt[0]; cell.tg = nt[1]; cell.tb = nt[2];
            cell.prog = 0;
          }
        }
      }
    }
  } else if (activeLook === 'lr-pop-silk') {
    popState.swatchIdx = activeIndex % 3;
    if (enabled) popState.wipe = 1.0;
  } else if (activeLook === 'lr-eink-rm') {
    if (enabled) einkState.partFlash = 1.0;
  } else if (activeLook === 'lr-ios27-glass') {
    if (enabled) iosState.ripple = { x: IOS_PAD + tx + tw * 0.5, y: IOS_PAD + ty + th * 0.5, r: 4, a: 0.75 };
  }
}

function impulse(strength = 0.95) {
  if (!LR_LOOKS.has(activeLook)) return;
  targetEnergy = Math.min(2.0, targetEnergy + strength);
  pulsePos = -24;
  pulseAmp = Math.min(1.5, pulseAmp * 0.35 + strength);

  if (activeLook === 'lr-letterglitch' && lgState.cells) {
    const cells = lgState.cells;
    const count = Math.max(6, Math.floor(cells.length * 0.14));
    for (let k = 0; k < count; k++) {
      const cell = cells[Math.floor(Math.random() * cells.length)];
      cell.ch = LG_CHARS[Math.floor(Math.random() * LG_CHARS.length)];
      cell.sr = cell.r; cell.sg = cell.g; cell.sb = cell.b;
      const nt = pickLGRGB(true);
      cell.tr = nt[0]; cell.tg = nt[1]; cell.tb = nt[2];
      cell.prog = 0;
    }
  } else if (activeLook === 'lr-pop-silk') {
    if (enabled) popState.typePass = 1.0;
  } else if (activeLook === 'lr-synth-hyper') {
    [-4, -2, 0, 2, 4].forEach((lane, idx) => {
      synthState.gridPulses.push({
        lane: lane + (Math.random() - 0.5) * 0.6,
        t: 0.02 + idx * 0.03,
        col: idx % 2 === 0 ? '#2ef2ff' : '#ff40d0'
      });
    });
    if (synthState.gridPulses.length > 18) synthState.gridPulses.splice(0, 5);
  } else if (activeLook === 'lr-ios27-glass') {
    if (enabled) iosState.ripple = { x: IOS_PAD + px + pw * 0.5, y: IOS_PAD + py + ph * 0.5, r: 4, a: Math.min(1.3, strength) };
  }
}

function commit() {
  if (!LR_LOOKS.has(activeLook) || !enabled) return;
  shock = 1.0;
  shockOriginX = px + pw * 0.5;
  shockOriginY = py + ph * 0.5;
  if (activeLook === 'lr-letterglitch' && lgState.cells) {
    for (const cell of lgState.cells) {
      if (Math.random() < 0.55) {
        cell.ch = LG_CHARS[Math.floor(Math.random() * LG_CHARS.length)];
        cell.sr = cell.r; cell.sg = cell.g; cell.sb = cell.b;
        const nt = pickLGRGB(true);
        cell.tr = nt[0]; cell.tg = nt[1]; cell.tb = nt[2];
        cell.prog = 0;
      }
    }
  } else if (activeLook === 'lr-eink-rm') {
    einkState.fullFlash = 1.0;
  } else if (activeLook === 'lr-ios27-glass') {
    iosState.ripple = { x: IOS_PAD + px + pw * 0.5, y: IOS_PAD + py + ph * 0.5, r: 4, a: 1.4 };
  }
  impulse(1.1);
}

function hideAllCanvases() {
  if (canvas2d) canvas2d.hidden = true;
  if (canvasGL10) canvasGL10.hidden = true;
  if (canvasIOS) canvasIOS.hidden = true;
}

function sync(el, state, motion) {
  if (!LR_LOOKS.has(state.look) || !state.candidates.length) {
    activeLook = '';
    enabled = false;
    initialized = false;
    lastPage = null;
    cancel();
    hideAllCanvases();
    syncIOS27Capture();
    return;
  }

  const lookChanged = activeLook !== state.look;
  const pageChanged = lastPage !== null && lastPage !== state.page && !lookChanged;
  activeLook = state.look;
  activeIndex = state.activeIndex || 0;
  lastPage = state.page;
  card = el;
  wrapper = card.parentElement;
  list = card.querySelector('.cand-list');
  pill = card.querySelector('.lab-pill');
  const prevIsClip = isClip;
  isClip = card.classList.contains('clip-panel') || card.classList.contains('narrow-vertical');
  const clipChanged = prevIsClip !== isClip;

  const wantGL10 = activeLook === 'lr-fractal-light' && ensureGL10();
  const wantIOS = activeLook === 'lr-ios27-glass' && ensureIOS27GL();
  const want2D = !wantGL10 && !wantIOS;
  if (want2D) ensure2D();

  if (canvas2d) canvas2d.hidden = !want2D;
  if (canvasGL10) canvasGL10.hidden = !wantGL10;
  if (canvasIOS) canvasIOS.hidden = !wantIOS;

  if (activeLook === 'lr-ios27-glass') {
    card.classList.toggle('ios27-on-light', iosState.darkText);
    card.classList.toggle('ios27-on-dark', !iosState.darkText);
  }
  if (activeLook === 'lr-pop-silk') {
    popState.swatchIdx = activeIndex % 3;
  }

  const prevH = h;
  const nw = Math.max(1, card.clientWidth);
  const nh = Math.max(1, card.clientHeight);
  const ndpr = Math.min(2, window.devicePixelRatio || 1);

  if (w !== nw || h !== nh || dpr !== ndpr ||
      (want2D && canvas2d && (canvas2d.width !== Math.round(nw * ndpr) || canvas2d.height !== Math.round(nh * ndpr))) ||
      (wantGL10 && canvasGL10 && (canvasGL10.width !== Math.round(nw * ndpr) || canvasGL10.height !== Math.round(nh * ndpr)))) {
    w = nw; h = nh; dpr = ndpr;
    if (want2D && canvas2d) {
      canvas2d.width = Math.round(w * dpr);
      canvas2d.height = Math.round(h * dpr);
      canvas2d.style.width = w + 'px';
      canvas2d.style.height = h + 'px';
      if (ctx2d) ctx2d.setTransform(dpr, 0, 0, dpr, 0, 0);
    }
    if (wantGL10 && canvasGL10) {
      canvasGL10.width = Math.round(w * dpr);
      canvasGL10.height = Math.round(h * dpr);
      canvasGL10.style.width = w + 'px';
      canvasGL10.style.height = h + 'px';
    }
  }

  const active = list?.querySelector('.active');
  if (!active) return;
  let ax = active.offsetLeft, ay = active.offsetTop, ap = active.offsetParent;
  while (ap && ap !== card) { ax += ap.offsetLeft; ay += ap.offsetTop; ap = ap.offsetParent; }
  tx = ax; ty = ay; tw = active.offsetWidth; th = active.offsetHeight;

  const canRun = !!motion && !reduced.matches && hostVisible && !document.hidden;
  const snap = !initialized || lookChanged || clipChanged || !canRun || Math.abs(nh - prevH) > 30;
  if (snap) {
    px = tx; py = ty; pw = tw; ph = th;
    trailX = px + pw * 0.5; trailY = py + ph * 0.5;
    vx = 0; vy = 0;
    if (!canRun || lookChanged || clipChanged) {
      popState.wipe = 0;
      popState.typePass = 0;
      einkState.partFlash = 0;
      einkState.fullFlash = 0;
      iosState.ripple.a = 0;
    }
    initialized = true;
  }

  if (pageChanged && motion && !reduced.matches && activeLook === 'lr-eink-rm') {
    einkState.fullFlash = 1.0;
  }

  if (pill) pill.hidden = false;
  syncIOS27Capture();
  paint();

  enabled = !!motion && !reduced.matches;
  if (enabled && hostVisible && !frame && !document.hidden) frame = requestAnimationFrame(tick);
  else if (!enabled || !hostVisible || document.hidden) cancel();
}

window.IMELegacyRedesign = {
  sync, onSelect, impulse, commit,
  setBackdropLuma: applyIOS27Luma,
  setBatteryMode: v => {
    iosState.batteryMode = !!v;
    if (iosState.batteryMode) {
      iosState.hasLiveDesktop = false;
      if (iosGL) iosGL.studioDirty = true;
    }
    syncIOS27Capture();
    if (activeLook === 'lr-ios27-glass') paint();
  },
  wantsGlassCapture: wantsIOS27Capture,
  diagnostics: () => ({
    look: activeLook,
    running: !!frame,
    useGL: (activeLook === 'lr-fractal-light' && !!gl10Pack) || (activeLook === 'lr-ios27-glass' && !!iosGL),
    ios27: {
      glOk: !!iosGL,
      capture: iosState.capture && !iosState.batteryMode,
      batteryMode: iosState.batteryMode,
      liveDesktop: iosState.hasLiveDesktop,
      darkText: iosState.darkText
    },
    w, h,
    probe: { x: Math.round(px), y: Math.round(py), w: Math.round(pw), h: Math.round(ph) }
  })
};

document.addEventListener('visibilitychange', () => {
  if (document.hidden) { cancel(); syncIOS27Capture(); }
  else { syncIOS27Capture(); if (enabled && hostVisible && !frame) frame = requestAnimationFrame(tick); }
});
window.addEventListener('ime-host-visibility', e => {
  hostVisible = typeof e.detail === 'boolean' ? e.detail : e.detail?.visible !== false;
  syncIOS27Capture();
  if (!hostVisible) cancel();
  else if (enabled && !frame && !document.hidden) frame = requestAnimationFrame(tick);
});
window.addEventListener('pagehide', () => { hostVisible = false; cancel(); syncIOS27Capture(); });
})();

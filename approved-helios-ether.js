// 2026-12-21 审定默认皮肤「赫利孔极光液（ID 35 / ds-ether）」正式运行时引擎
// WebGL2 多频域扭曲极光流体 + 速度尾迹 + 双泉轨道微光 + 1px 旋流描边；隐藏/停用时自动停帧 0 CPU。
(() => {
'use strict';

const reduced = matchMedia('(prefers-reduced-motion: reduce)');
const VERT = `#version 300 es
in vec2 a_pos;
out vec2 v_uv;
void main(){ v_uv = a_pos * 0.5 + 0.5; gl_Position = vec4(a_pos, 0.0, 1.0); }`;

const FRAG = `#version 300 es
precision highp float;
in vec2 v_uv;
out vec4 outColor;
uniform vec2 u_res;
uniform float u_time;
uniform vec2 u_probe;
uniform vec2 u_probeSize;
uniform vec2 u_vel;
uniform float u_shock;
uniform vec2 u_shockOrigin;
uniform float u_energy;
uniform float u_vertical;

vec2 warp(vec2 p, float t) {
  vec2 q = vec2(
    sin(p.y * 1.9 + t * 0.72) + cos(p.x * 1.4 - t * 0.48),
    cos(p.x * 1.7 + t * 0.63) - sin(p.y * 1.5 - t * 0.52)
  );
  vec2 r = vec2(
    sin((p.y + q.y * 0.55) * 2.4 - t * 0.58),
    cos((p.x + q.x * 0.55) * 2.2 + t * 0.66)
  );
  return p + q * 0.42 + r * 0.24;
}

void main() {
  vec2 px = vec2(v_uv.x * u_res.x, (1.0 - v_uv.y) * u_res.y);
  float scale = mix(42.0, 92.0, u_vertical);
  vec2 p = (px - u_res * 0.5) / scale;

  vec2 rel = px - u_probe;
  float focusR = max(36.0, length(u_probeSize) * 0.55 + 28.0);
  float focus = exp(-dot(rel, rel) / (focusR * focusR * 1.55));
  vec2 velShift = clamp(u_vel * 0.08, vec2(-1.4), vec2(1.4));
  p -= (rel / max(18.0, focusR)) * focus * 0.28 + velShift * focus * 0.45;

  float shockWave = 0.0;
  if (u_shock > 0.001) {
    float sd = length(px - u_shockOrigin);
    float rad = (1.0 - u_shock) * max(u_res.x, u_res.y) * 1.08;
    shockWave = exp(-pow((sd - rad) / 20.0, 2.0)) * u_shock;
    p += normalize(px - u_shockOrigin + 0.001) * shockWave * 0.22;
  }

  float t = u_time * 0.72;
  vec2 w = warp(p, t);
  vec2 w2 = warp(w * 0.78 + vec2(1.6, -1.1), -t * 0.64);

  float bandA = smoothstep(-0.55, 0.85, sin(w.x * 1.35 + w2.y * 0.9 + t * 0.25));
  float bandB = smoothstep(-0.45, 0.92, cos(w2.x * 1.2 - w.y * 1.15 - t * 0.22));
  float silkSpec = pow(clamp(0.5 + 0.5 * sin((w.x + w2.y) * 2.2), 0.0, 1.0), 4.0);

  vec3 base = vec3(0.047, 0.043, 0.094);
  vec3 indigo = vec3(0.388, 0.400, 0.945);
  vec3 violet = vec3(0.545, 0.361, 0.965);
  vec3 lav = vec3(0.655, 0.545, 0.980);
  vec3 sky = vec3(0.220, 0.741, 0.973);

  vec3 col = base;
  col += mix(indigo, violet, bandA) * (0.17 + bandB * 0.16);
  col += mix(lav, sky, bandB) * bandA * (0.11 + focus * 0.26 + u_energy * 0.08);
  col += mix(violet, sky, 0.65) * silkSpec * (0.06 + focus * 0.24);

  float orbDist = abs(length(rel / max(vec2(26.0, 14.0), u_probeSize * 0.58)) - 1.05);
  float orbRing = exp(-orbDist * orbDist * 18.0);
  float ang = atan(rel.y, rel.x) - u_time * 1.35;
  float arcA = smoothstep(-0.2, 0.9, cos(ang));
  float arcB = smoothstep(-0.2, 0.9, -cos(ang));
  col += (violet * arcA + sky * arcB) * orbRing * (0.24 + u_energy * 0.16);

  vec2 trailCenter = u_probe - velShift * 34.0;
  vec2 td = (px - trailCenter) / max(vec2(26.0, 16.0), u_probeSize * 0.55 + vec2(12.0));
  float speedAmt = clamp(length(u_vel) * 0.12, 0.0, 1.0);
  col += sky * exp(-dot(td, td) * 1.3) * speedAmt * 0.26;
  col += mix(lav, sky, 0.55) * shockWave * 0.22;

  float grain = fract(sin(dot(px, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
  col += grain * 0.010;
  outColor = vec4(col, 1.0);
}`;

let card = null, canvas = null, gl = null, prog = null, u = null, ctx2d = null;
let raf = 0, lastTs = 0, simTime = 0, activeRun = false, useGL = false, hostVisible = true, lastCanAnimate = false;
let width = 320, height = 36, dpr = 1, vertical = 0;
let px = 40, py = 18, pw = 64, ph = 26;
let tx = 40, ty = 18, tw = 64, th = 26;
let vx = 0, vy = 0, energy = 0.25, shock = 0, sx = 40, sy = 18, etherAng = 14;

function compile(g, type, src) {
  const s = g.createShader(type);
  g.shaderSource(s, src);
  g.compileShader(s);
  if (!g.getShaderParameter(s, g.COMPILE_STATUS)) { g.deleteShader(s); return null; }
  return s;
}

function ensureCanvas(target) {
  card = target;
  canvas = card.querySelector('.he-field-canvas');
  if (!canvas) {
    canvas = document.createElement('canvas');
    canvas.className = 'he-field-canvas';
    canvas.setAttribute('aria-hidden', 'true');
    card.insertBefore(canvas, card.firstChild);
  }
  if (canvas && !canvas.dataset.heEventsBound) {
    canvas.dataset.heEventsBound = '1';
    canvas.addEventListener('webglcontextlost', e => {
      e.preventDefault();
      stopLoop();
      gl = null; prog = null; u = null; useGL = false;
    });
    canvas.addEventListener('webglcontextrestored', () => {
      if (!card) return;
      ensureCanvas(card);
      resizeCanvas();
      drawFrame();
      resumeIfActive();
    });
  }
  if (!gl && !ctx2d) {
    const g = canvas.getContext('webgl2', { alpha: false, antialias: true, powerPreference: 'low-power', preserveDrawingBuffer: true });
    if (g) {
      const vs = compile(g, g.VERTEX_SHADER, VERT);
      const fs = compile(g, g.FRAGMENT_SHADER, FRAG);
      if (vs && fs) {
        prog = g.createProgram();
        g.attachShader(prog, vs); g.attachShader(prog, fs); g.linkProgram(prog);
        g.deleteShader(vs); g.deleteShader(fs);
        if (g.getProgramParameter(prog, g.LINK_STATUS)) {
          const buf = g.createBuffer();
          g.bindBuffer(g.ARRAY_BUFFER, buf);
          g.bufferData(g.ARRAY_BUFFER, new Float32Array([-1, -1, 1, -1, -1, 1, 1, 1]), g.STATIC_DRAW);
          const loc = g.getAttribLocation(prog, 'a_pos');
          g.enableVertexAttribArray(loc);
          g.vertexAttribPointer(loc, 2, g.FLOAT, false, 0, 0);
          gl = g; useGL = true;
          u = {
            res: gl.getUniformLocation(prog, 'u_res'),
            time: gl.getUniformLocation(prog, 'u_time'),
            probe: gl.getUniformLocation(prog, 'u_probe'),
            probeSize: gl.getUniformLocation(prog, 'u_probeSize'),
            vel: gl.getUniformLocation(prog, 'u_vel'),
            shock: gl.getUniformLocation(prog, 'u_shock'),
            shockOrigin: gl.getUniformLocation(prog, 'u_shockOrigin'),
            energy: gl.getUniformLocation(prog, 'u_energy'),
            vertical: gl.getUniformLocation(prog, 'u_vertical'),
          };
        }
      }
    }
    if (!useGL) ctx2d = canvas.getContext('2d');
  }
}

function measureProbe() {
  if (!card) return;
  const act = card.querySelector('.cand-item.active');
  if (!act) return;
  const cr = card.getBoundingClientRect();
  const ar = act.getBoundingClientRect();
  const scaleX = cr.width > 0 ? (card.offsetWidth / cr.width) : 1;
  const scaleY = cr.height > 0 ? (card.offsetHeight / cr.height) : 1;
  const nx = (ar.left - cr.left) * scaleX - card.clientLeft + ar.width * scaleX * 0.5;
  const ny = (ar.top - cr.top) * scaleY - card.clientTop + ar.height * scaleY * 0.5;
  tx = nx; ty = ny; tw = ar.width * scaleX; th = ar.height * scaleY;
}

function resizeCanvas() {
  if (!card || !canvas) return;
  const w = Math.max(40, card.clientWidth);
  const h = Math.max(28, card.clientHeight);
  dpr = Math.min(2, window.devicePixelRatio || 1);
  const bw = Math.round(w * dpr), bh = Math.round(h * dpr);
  if (width !== w || height !== h || canvas.width !== bw || canvas.height !== bh) {
    width = w; height = h; canvas.width = bw; canvas.height = bh;
    if (gl) gl.viewport(0, 0, bw, bh);
  }
  vertical = (card.classList.contains('clip-panel') || card.classList.contains('narrow-vertical')) ? 1 : 0;
}

function drawFrame() {
  if (!card || !canvas) return;
  if (useGL && gl) {
    gl.useProgram(prog);
    gl.uniform2f(u.res, width, height);
    gl.uniform1f(u.time, simTime);
    gl.uniform2f(u.probe, px, py);
    gl.uniform2f(u.probeSize, pw, ph);
    gl.uniform2f(u.vel, vx, vy);
    gl.uniform1f(u.shock, shock);
    gl.uniform2f(u.shockOrigin, sx, sy);
    gl.uniform1f(u.energy, energy);
    gl.uniform1f(u.vertical, vertical);
    gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
  } else if (ctx2d) {
    ctx2d.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx2d.fillStyle = '#0c0b18';
    ctx2d.fillRect(0, 0, width, height);
    const g = ctx2d.createRadialGradient(px, py, 4, px, py, Math.max(96, pw * 1.6));
    g.addColorStop(0, 'rgba(139,92,246,0.42)');
    g.addColorStop(0.55, 'rgba(56,189,248,0.18)');
    g.addColorStop(1, 'rgba(12,11,24,0)');
    ctx2d.fillStyle = g;
    ctx2d.fillRect(0, 0, width, height);
  }
}

function tick(ts) {
  if (!activeRun || !hostVisible || document.hidden || !card || card.dataset.look !== 'ds-ether' || card.hidden) {
    raf = 0; lastTs = 0; return;
  }
  const dt = lastTs ? Math.min(0.05, Math.max(0.001, (ts - lastTs) * 0.001)) : 0.016;
  lastTs = ts;
  simTime += dt;
  const oldX = px, oldY = py;
  const ease = 1 - Math.exp(-dt * 20);
  px += (tx - px) * ease; py += (ty - py) * ease;
  pw += (tw - pw) * ease; ph += (th - ph) * ease;
  vx = vx * 0.72 + ((px - oldX) / dt) * 0.015;
  vy = vy * 0.72 + ((py - oldY) / dt) * 0.015;
  energy = Math.max(0.2, energy * Math.exp(-dt * 2.2));
  shock = Math.max(0, shock - dt * 1.65);
  etherAng = (etherAng + dt * 42) % 360;
  card.style.setProperty('--ether-ang', `${etherAng.toFixed(1)}deg`);
  drawFrame();
  raf = requestAnimationFrame(tick);
}

function stopLoop() {
  activeRun = false;
  if (raf) { cancelAnimationFrame(raf); raf = 0; }
  lastTs = 0;
}

function resumeIfActive() {
  if (!card || card.dataset.look !== 'ds-ether' || card.hidden || !hostVisible || document.hidden || !lastCanAnimate || reduced.matches) {
    stopLoop();
    return;
  }
  ensureCanvas(card);
  resizeCanvas();
  activeRun = true;
  drawFrame();
  if (!raf) raf = requestAnimationFrame(tick);
}

window.addEventListener('ime-host-visibility', e => {
  hostVisible = typeof e.detail === 'boolean' ? e.detail : e.detail?.visible !== false;
  if (hostVisible) resumeIfActive(); else stopLoop();
});
document.addEventListener('visibilitychange', () => {
  if (document.hidden) stopLoop(); else resumeIfActive();
});
window.addEventListener('pagehide', () => {
  hostVisible = false;
  stopLoop();
});
reduced.addEventListener('change', () => {
  if (reduced.matches) stopLoop(); else resumeIfActive();
});

window.IMEHeliosEther = {
  sync(target, state, canAnimate) {
    lastCanAnimate = !!canAnimate;
    if (!target || target.dataset.look !== 'ds-ether') {
      stopLoop();
      const stale = target?.querySelector('.he-field-canvas');
      if (stale) stale.style.display = 'none';
      return;
    }
    ensureCanvas(target);
    canvas.style.display = 'block';
    resizeCanvas();
    measureProbe();
    if (!canAnimate || !hostVisible || document.hidden || reduced.matches || target.hidden) {
      stopLoop();
      px = tx; py = ty; pw = tw; ph = th; vx = 0; vy = 0;
      drawFrame();
      return;
    }
    activeRun = true;
    drawFrame();
    if (!raf) raf = requestAnimationFrame(tick);
  },
  impulse(strength = 0.85) {
    energy = Math.min(1.0, energy + 0.55 * strength);
    shock = Math.max(shock, Math.min(1.0, strength));
    sx = tx; sy = ty;
  },
  commit() {
    this.impulse(1.0);
  },
  diagnostics() {
    return { useGL, activeRun, running: !!raf, hostVisible, width, height, vertical };
  },
};
})();

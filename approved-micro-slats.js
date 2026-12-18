/* User-approved WebGL2 pipeline, fixed brightness 50 / 100 / 100 / 70. */
(()=>{
const { Renderer, Program, Mesh, Triangle, RenderTarget, Texture } = window.OGL;

    const FLUID_SIZE = 96;
    const PRESSURE_STEPS = 16;
    const SPLAT_FORCE = 6900;
    const SPLASH_JETS = 3;

    const clamp = (v, min, max) => Math.min(Math.max(v, min), max);

    // Shaders
    const passVertex = `#version 300 es
    in vec2 position;
    void main() {
      gl_Position = vec4(position, 0.0, 1.0);
    }
    `;

    const fluidVertex = `#version 300 es
    in vec2 position;
    uniform vec2 uTexel;
    out vec2 vUv;
    out vec2 vL;
    out vec2 vR;
    out vec2 vT;
    out vec2 vB;
    void main() {
      vUv = position * 0.5 + 0.5;
      vL = vUv - vec2(uTexel.x, 0.0);
      vR = vUv + vec2(uTexel.x, 0.0);
      vT = vUv + vec2(0.0, uTexel.y);
      vB = vUv - vec2(0.0, uTexel.y);
      gl_Position = vec4(position, 0.0, 1.0);
    }
    `;

    const fluidHead = `#version 300 es
    precision highp float;
    in vec2 vUv;
    in vec2 vL;
    in vec2 vR;
    in vec2 vT;
    in vec2 vB;
    out vec4 fragColor;
    `;

    const splatFragment = `${fluidHead}
    uniform sampler2D uTarget;
    uniform float uAspect;
    uniform vec2 uPoint;
    uniform vec3 uValue;
    uniform float uRadius;
    void main() {
      vec2 offset = vUv - uPoint;
      offset.x *= uAspect;
      float falloff = exp(-dot(offset, offset) / uRadius);
      fragColor = vec4(texture(uTarget, vUv).xyz + uValue * falloff, 1.0);
    }
    `;

    const curlFragment = `${fluidHead}
    uniform sampler2D uVelocity;
    void main() {
      float left = texture(uVelocity, vL).y;
      float right = texture(uVelocity, vR).y;
      float top = texture(uVelocity, vT).x;
      float bottom = texture(uVelocity, vB).x;
      fragColor = vec4(0.5 * (right - left - top + bottom), 0.0, 0.0, 1.0);
    }
    `;

    const vorticityFragment = `${fluidHead}
    uniform sampler2D uVelocity;
    uniform sampler2D uCurl;
    uniform float uSwirl;
    uniform float uDt;
    void main() {
      float left = texture(uCurl, vL).x;
      float right = texture(uCurl, vR).x;
      float top = texture(uCurl, vT).x;
      float bottom = texture(uCurl, vB).x;
      float middle = texture(uCurl, vUv).x;
      vec2 force = 0.5 * vec2(abs(top) - abs(bottom), abs(right) - abs(left));
      force = force / (length(force) + 0.0001) * uSwirl * middle;
      force.y = -force.y;
      vec2 velocity = texture(uVelocity, vUv).xy + force * uDt;
      fragColor = vec4(clamp(velocity, -1000.0, 1000.0), 0.0, 1.0);
    }
    `;

    const divergenceFragment = `${fluidHead}
    uniform sampler2D uVelocity;
    void main() {
      vec2 middle = texture(uVelocity, vUv).xy;
      float left = vL.x < 0.0 ? -middle.x : texture(uVelocity, vL).x;
      float right = vR.x > 1.0 ? -middle.x : texture(uVelocity, vR).x;
      float top = vT.y > 1.0 ? -middle.y : texture(uVelocity, vT).y;
      float bottom = vB.y < 0.0 ? -middle.y : texture(uVelocity, vB).y;
      fragColor = vec4(0.5 * (right - left + top - bottom), 0.0, 0.0, 1.0);
    }
    `;

    const pressureFragment = `${fluidHead}
    uniform sampler2D uPressure;
    uniform sampler2D uDivergence;
    void main() {
      float left = texture(uPressure, vL).x;
      float right = texture(uPressure, vR).x;
      float top = texture(uPressure, vT).x;
      float bottom = texture(uPressure, vB).x;
      float divergence = texture(uDivergence, vUv).x;
      fragColor = vec4((left + right + top + bottom - divergence) * 0.25, 0.0, 0.0, 1.0);
    }
    `;

    const projectFragment = `${fluidHead}
    uniform sampler2D uPressure;
    uniform sampler2D uVelocity;
    void main() {
      float left = texture(uPressure, vL).x;
      float right = texture(uPressure, vR).x;
      float top = texture(uPressure, vT).x;
      float bottom = texture(uPressure, vB).x;
      vec2 velocity = texture(uVelocity, vUv).xy - vec2(right - left, top - bottom);
      fragColor = vec4(velocity, 0.0, 1.0);
    }
    `;

    const advectFragment = `${fluidHead}
    uniform sampler2D uVelocity;
    uniform sampler2D uSource;
    uniform vec2 uTexel;
    uniform float uDt;
    uniform float uFade;
    void main() {
      vec2 from = vUv - uDt * texture(uVelocity, vUv).xy * uTexel;
      fragColor = texture(uSource, from) / (1.0 + uFade * uDt);
    }
    `;

    const scaleFragment = `${fluidHead}
    uniform sampler2D uSource;
    uniform float uValue;
    void main() {
      fragColor = texture(uSource, vUv) * uValue;
    }
    `;

    const fieldFragment = `#version 300 es
    precision highp float;
    uniform vec2 uSize;
    uniform vec4 uGrid;
    uniform vec2 uOrigin;
    uniform vec2 uSlat;
    uniform float uTime;
    uniform float uScale;
    uniform float uDirection;
    uniform float uChop;
    uniform float uStretch;
    uniform float uGlint;
    uniform float uContrast;
    uniform float uPerspective;
    uniform float uFog;
    uniform float uIntro;
    uniform sampler2D tVelocity;
    uniform sampler2D tInk;
    uniform vec2 uFluidTexel;
    uniform float uFluid;
    uniform float uInk;
    uniform vec4 uBrightness;
    uniform float uLean;
    out vec4 fragColor;

    const float TURN[4] = float[4](0.0, -0.95, 0.78, 1.62);
    const float LENGTH[4] = float[4](2.6, 1.7, 1.12, 0.76);
    const float HEIGHT[4] = float[4](1.0, 0.75, 0.5, 0.3);
    const float SHIFT[4] = float[4](0.0, 2.3, 4.1, 1.1);

    void main() {
      vec2 cell = floor(gl_FragCoord.xy);
      float row = uGrid.y - 1.0 - cell.y;
      vec2 center = uOrigin + vec2(cell.x, row) * uGrid.zw + uSlat * 0.5;
      float v = clamp(center.y / uSize.y, 0.0, 1.0);

      vec2 flow = vec2(0.0);
      float ink = 0.0;
      if (uFluid > 0.5) {
        vec2 fluidUv = clamp(vec2(center.x / uSize.x, 1.0 - center.y / uSize.y), 0.0, 1.0);
        flow = texture(tVelocity, fluidUv).xy * uFluidTexel * uSize;
        ink = texture(tInk, fluidUv).x;
      }

      float horizon = mix(8.0, 0.5, uPerspective);
      float depth = (1.0 + horizon) / (v + horizon);
      vec2 world = vec2((center.x - uSize.x * 0.5) / uSize.y * depth, (depth - 1.0) * horizon * 2.2);
      world -= flow * 0.00018 * depth;
      world /= max(uScale, 0.05);

      float meander = 0.55 * sin(dot(world, vec2(0.23, 0.41)) * 0.9 + uTime * 0.13)
        + 0.3 * sin(dot(world, vec2(-0.37, 0.19)) * 1.4 - uTime * 0.09);

      float steep = uChop * 0.45;
      float height = 0.0;
      float total = 0.0;
      for (int i = 0; i < 4; i++) {
        float angle = uDirection + TURN[i];
        vec2 heading = vec2(cos(angle), sin(angle));
        float k = 6.2831853 / LENGTH[i];
        float omega = sqrt(9.81 * k) * 0.35;
        float theta = k * dot(world, heading) - omega * uTime + SHIFT[i] + meander * (0.6 + 0.3 * float(i));
        height += HEIGHT[i] * (cos(theta) + steep * cos(2.0 * theta));
        total += HEIGHT[i] * (1.0 + steep);
      }
      float level = clamp(0.5 + 0.5 * height / (total * 0.85), 0.0, 1.0);
      float crest = smoothstep(0.6, 1.0, level);
      float glint = crest * crest * uGlint;

      float haze = mix(1.0, 1.0 - uFog, pow(1.0 - v, 1.4));
      float light = (pow(level, uContrast) + glint * 0.8) * haze;
      float glow = 1.0 - exp(-max(ink, 0.0) * uInk * 2.3);
      light = min(uBrightness.z, mix(uBrightness.x, uBrightness.y, clamp(light, 0.0, 1.0)));
      light += max(0.0, uBrightness.w - light) * glow;

      float front = uIntro * 1.35;
      float reveal = 1.0 - smoothstep(front - 0.35, front, v);
      float sweep = exp(-pow((v - front + 0.22) / 0.07, 2.0)) * (1.0 - uIntro);
      light = (light + sweep * 0.8) * reveal;
      light = clamp(light, uBrightness.x * reveal, max(uBrightness.z, uBrightness.w) * reveal);
      float span = mix(1.0 - uStretch, 1.0, level) + glow * 0.48;
      span = clamp(span, 0.08, 1.0) * mix(0.1, 1.0, reveal);
      float tint = clamp(max(glint * 1.4, glow * 0.9 * uBrightness.w) + sweep, 0.0, 1.0);
      float lean = clamp(flow.x / 1400.0, -1.0, 1.0) * uLean * reveal;

      fragColor = vec4(clamp(light, 0.0, 1.0), span, tint, 0.5 + 0.5 * lean);
    }
    `;

    const slatFragment = `#version 300 es
    precision highp float;
    uniform sampler2D tField;
    uniform vec2 uSize;
    uniform float uDpr;
    uniform vec4 uGrid;
    uniform vec2 uOrigin;
    uniform vec2 uSlat;
    uniform float uRound;
    uniform float uTilt;
    uniform vec3 uColor;
    uniform vec3 uGlintColor;
    uniform vec4 uBackground;
    out vec4 fragColor;

    float pill(vec2 p, vec2 b, float r) {
      vec2 q = abs(p) - b + r;
      return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
    }

    void main() {
      vec2 p = vec2(gl_FragCoord.x, uSize.y * uDpr - gl_FragCoord.y) / uDpr;
      vec2 local = p - uOrigin;
      vec2 cell = floor(local / uGrid.zw);
      vec4 background = vec4(uBackground.rgb * uBackground.a, uBackground.a);
      vec4 slat = vec4(0.0);
      int reach = uTilt > 0.0 ? 1 : 0;
      for (int dx = -1; dx <= 1; dx++) {
        if (abs(dx) > reach) continue;
        vec2 neighbour = cell + vec2(float(dx), 0.0);
        if (neighbour.x < 0.0 || neighbour.y < 0.0 || neighbour.x >= uGrid.x || neighbour.y >= uGrid.y) continue;
        vec4 field = texelFetch(tField, ivec2(int(neighbour.x), int(uGrid.y - 1.0 - neighbour.y)), 0);
        vec2 offset = local - neighbour * uGrid.zw - uSlat * 0.5;
        float angle = (field.a - 0.5) * 2.0 * uTilt;
        float c = cos(angle);
        float s = sin(angle);
        vec2 turned = vec2(c * offset.x + s * offset.y, c * offset.y - s * offset.x);
        vec2 halfSize = vec2(uSlat.x * 0.5, uSlat.y * 0.5 * field.g);
        float radius = uRound * min(halfSize.x, halfSize.y);
        float alpha = clamp(0.5 - pill(turned, halfSize, radius) * uDpr, 0.0, 1.0) * field.r;
        if (alpha > slat.a) slat = vec4(mix(uColor, uGlintColor, field.b) * alpha, alpha);
      }
      fragColor = slat + background * (1.0 - slat.a);
    }
    `;

    /* =====================================================================
       MICRO SLATS ENGINE CLASS (SIGNAL PRESET WITH 10 ROWS)
       ===================================================================== */
    class MicroSlatsEngine {
      constructor(container, targetRows = 10) {
        this.container = container;

        // Load saved settings if any, otherwise use exact tuned Signal parameters
        const saved = null;

        this.params = saved || {
          targetRows: targetRows,
          scale: 0.85,
          speed: 1.2,
          direction: 180,
          chop: 0.6,
          stretch: 0.85,
          glint: 0.25,
          contrast: 1.2,
          perspective: 0,
          fog: 0,
          color: [0.60, 0.24, 0.92, 1], // #A855F7
          glintColor: [1, 1, 1, 1],
          backgroundColor: [0, 0, 0, 0],
          slatWidth: 6.5,
          gap: 1.8,
          roundness: 0.75,
          interactive: true,
          cursorStrength: 1,
          cursorSize: 40,
          swirl: 0,
          trail: 1.4,
          lean: 0,
          intro: true,
          introDuration: 1.5,
          paused: false
        };

        this.init();
      }

      loadSaved() {
        try {
          const raw = localStorage.getItem('micro-slats-params-v1');
          if (raw) return JSON.parse(raw);
        } catch(e) {}
        return null;
      }

      saveCurrent() {
        try {
          localStorage.setItem('micro-slats-params-v1', JSON.stringify(this.params));
        } catch(e) {}
      }

      init() {
        const container = this.container;
        const renderer = new Renderer({ alpha: true, premultipliedAlpha: true, antialias: false, depth: false });
        this.renderer = renderer;
        const gl = renderer.gl;
        this.gl = gl;

        if (!renderer.isWebgl2) {
          console.error('WebGL2 is required');
          return;
        }

        gl.clearColor(0, 0, 0, 0);
        const canvas = gl.canvas;
        canvas.style.display = 'block';
        canvas.style.width = '100%';
        canvas.style.height = '100%';
        container.appendChild(canvas);

        const geometry = new Triangle(gl);
        const blank = new Texture(gl);
        this.blank = blank;
        this.floatTargets = !!(gl.getExtension('EXT_color_buffer_float') || gl.getExtension('EXT_color_buffer_half_float'));

        this.fieldTarget = new RenderTarget(gl, {
          width: 1, height: 1, depth: false,
          minFilter: gl.NEAREST, magFilter: gl.NEAREST
        });

        this.fieldUniforms = {
          uSize: { value: [1, 1] },
          uGrid: { value: [1, 1, 1, 1] },
          uOrigin: { value: [0, 0] },
          uSlat: { value: [1, 1] },
          uTime: { value: 0 },
          uScale: { value: this.params.scale },
          uDirection: { value: (this.params.direction * Math.PI) / 180 },
          uChop: { value: this.params.chop },
          uStretch: { value: this.params.stretch },
          uGlint: { value: this.params.glint },
          uContrast: { value: this.params.contrast },
          uPerspective: { value: 0 },
          uFog: { value: 0 },
          uIntro: { value: 1 },
          tVelocity: { value: blank },
          tInk: { value: blank },
          uFluidTexel: { value: [1, 1] },
          uFluid: { value: 0 },
          uInk: { value: 1 },
          uBrightness: { value: [0.5, 1, 1, 0.7] },
          uLean: { value: 0 }
        };

        this.fieldMesh = new Mesh(gl, {
          geometry,
          program: new Program(gl, {
            vertex: passVertex, fragment: fieldFragment, uniforms: this.fieldUniforms,
            depthTest: false, depthWrite: false
          })
        });

        this.slatUniforms = {
          tField: { value: this.fieldTarget.texture },
          uSize: { value: [1, 1] },
          uDpr: { value: 1 },
          uGrid: { value: [1, 1, 1, 1] },
          uOrigin: { value: [0, 0] },
          uSlat: { value: [1, 1] },
          uRound: { value: 0.75 },
          uTilt: { value: 0 },
          uColor: { value: this.params.color.slice(0, 3) },
          uGlintColor: { value: this.params.glintColor.slice(0, 3) },
          uBackground: { value: this.params.backgroundColor }
        };

        this.slatMesh = new Mesh(gl, {
          geometry,
          program: new Program(gl, {
            vertex: passVertex, fragment: slatFragment, uniforms: this.slatUniforms,
            depthTest: false, depthWrite: false
          })
        });

        // Fluid passes
        this.fluidTexel = { value: [1, 1] };
        const fluidPass = (fragment, uniforms) => new Mesh(gl, {
          geometry,
          program: new Program(gl, {
            vertex: fluidVertex, fragment, uniforms: { uTexel: this.fluidTexel, ...uniforms },
            depthTest: false, depthWrite: false
          })
        });

        this.splatPass = fluidPass(splatFragment, {
          uTarget: { value: blank }, uAspect: { value: 1 },
          uPoint: { value: [0, 0] }, uValue: { value: [0, 0, 0] }, uRadius: { value: 0.01 }
        });
        this.curlPass = fluidPass(curlFragment, { uVelocity: { value: blank } });
        this.vorticityPass = fluidPass(vorticityFragment, {
          uVelocity: { value: blank }, uCurl: { value: blank }, uSwirl: { value: 0 }, uDt: { value: 0.016 }
        });
        this.divergencePass = fluidPass(divergenceFragment, { uVelocity: { value: blank } });
        this.pressurePass = fluidPass(pressureFragment, { uPressure: { value: blank }, uDivergence: { value: blank } });
        this.projectPass = fluidPass(projectFragment, { uPressure: { value: blank }, uVelocity: { value: blank } });
        this.advectPass = fluidPass(advectFragment, {
          uVelocity: { value: blank }, uSource: { value: blank }, uDt: { value: 0.016 }, uFade: { value: 1 }
        });
        this.scalePass = fluidPass(scaleFragment, { uSource: { value: blank }, uValue: { value: 0 } });

        this.time = 0;
        this.introClock = 0;
        this.fluid = null;
        this.fluidUntil = 0;
        this.fluidDirty = false;
        this.splashTurn = 0;
        this.splats = [];
        this.pointer = { x: 0, y: 0, tracked: false };
        this.last = performance.now();

        this.resize();
        
      }

      run(mesh, target) {
        this.renderer.render({ scene: mesh, target, clear: false });
      }

      floatTarget(w, h) {
        return new RenderTarget(this.gl, {
          width: w, height: h, depth: false,
          type: this.gl.HALF_FLOAT, format: this.gl.RGBA, internalFormat: this.gl.RGBA16F,
          minFilter: this.gl.LINEAR, magFilter: this.gl.LINEAR
        });
      }

      swapPair(w, h) {
        return {
          read: this.floatTarget(w, h),
          write: this.floatTarget(w, h),
          swap() {
            const next = this.read;
            this.read = this.write;
            this.write = next;
          }
        };
      }

      buildFluid() {
        if (!this.floatTargets) return;
        const aspect = this.width / this.height;
        const w = Math.max(8, Math.round(aspect >= 1 ? FLUID_SIZE * aspect : FLUID_SIZE));
        const h = Math.max(8, Math.round(aspect >= 1 ? FLUID_SIZE : FLUID_SIZE / aspect));
        if (this.fluid && this.fluid.width === w && this.fluid.height === h) return;
        if(this.fluid){const targets=Object.values(this.fluid).flatMap(v=>v?.read?[v.read,v.write]:v?.texture?[v]:[]);for(const t of targets){this.gl.deleteFramebuffer(t.buffer);this.gl.deleteTexture(t.texture.texture)}}
        this.fluid = {
          width: w, height: h,
          velocity: this.swapPair(w, h),
          ink: this.swapPair(w, h),
          pressure: this.swapPair(w, h),
          divergence: this.floatTarget(w, h),
          curl: this.floatTarget(w, h)
        };
        this.fluidTexel.value = [1 / w, 1 / h];
      }

      resize() {
        this.width = Math.max(1, this.container.clientWidth);
        this.height = Math.max(1, this.container.clientHeight);
        this.renderer.dpr = Math.min(window.devicePixelRatio || 1, 2);
        this.renderer.setSize(this.width, this.height);
        this.buildFluid();
      }

      layout() {
        const s = this.params;
        const gapSize = clamp(s.gap, 0.5, 32);
        
        let rows = s.targetRows || 10;
        let pitchY = (this.height + gapSize) / rows;
        let slatH = Math.max(1, pitchY - gapSize);

        const slatW = clamp(s.slatWidth, 1, 64);
        const pitchX = slatW + gapSize;
        const cols = Math.min(2048, Math.ceil((this.width + gapSize) / pitchX) + 1);

        const originX = (this.width - (cols * pitchX - gapSize)) / 2;
        const originY = (this.height - (rows * pitchY - gapSize)) / 2;

        if (this.fieldTarget.width !== cols || this.fieldTarget.height !== rows) {
          this.gl.deleteFramebuffer(this.fieldTarget.buffer);
          this.gl.deleteTexture(this.fieldTarget.texture.texture);
          this.fieldTarget = new RenderTarget(this.gl, {
            width: cols, height: rows, depth: false,
            minFilter: this.gl.NEAREST, magFilter: this.gl.NEAREST
          });
          this.slatUniforms.tField.value = this.fieldTarget.texture;
        }
        const tilt = Math.min(0.42, Math.asin(clamp((pitchX * 1.5 - slatW * 0.5) / (slatH * 0.5), 0, 1)));
        return { slatW, slatH, tilt, grid: [cols, rows, pitchX, pitchY], origin: [originX, originY] };
      }

      splat(pair, point, value, radius) {
        const u = this.splatPass.program.uniforms;
        u.uTarget.value = pair.read.texture;
        u.uAspect.value = this.width / this.height;
        u.uPoint.value = point;
        u.uValue.value = value;
        u.uRadius.value = radius;
        this.run(this.splatPass, pair.write);
        pair.swap();
      }

      stepFluid(f, dt) {
        const s = this.params;
        if (s.swirl > 0) {
          this.curlPass.program.uniforms.uVelocity.value = f.velocity.read.texture;
          this.run(this.curlPass, f.curl);

          const vorticity = this.vorticityPass.program.uniforms;
          vorticity.uVelocity.value = f.velocity.read.texture;
          vorticity.uCurl.value = f.curl.texture;
          vorticity.uSwirl.value = clamp(s.swirl, 0, 2) * 40;
          vorticity.uDt.value = dt;
          this.run(this.vorticityPass, f.velocity.write);
          f.velocity.swap();
        }

        this.divergencePass.program.uniforms.uVelocity.value = f.velocity.read.texture;
        this.run(this.divergencePass, f.divergence);

        this.scalePass.program.uniforms.uSource.value = f.pressure.read.texture;
        this.scalePass.program.uniforms.uValue.value = 0.8;
        this.run(this.scalePass, f.pressure.write);
        f.pressure.swap();

        this.pressurePass.program.uniforms.uDivergence.value = f.divergence.texture;
        for (let i = 0; i < PRESSURE_STEPS; i++) {
          this.pressurePass.program.uniforms.uPressure.value = f.pressure.read.texture;
          this.run(this.pressurePass, f.pressure.write);
          f.pressure.swap();
        }

        this.projectPass.program.uniforms.uPressure.value = f.pressure.read.texture;
        this.projectPass.program.uniforms.uVelocity.value = f.velocity.read.texture;
        this.run(this.projectPass, f.velocity.write);
        f.velocity.swap();

        const fade = 1 / clamp(s.trail, 0.1, 10);
        const advect = this.advectPass.program.uniforms;
        advect.uDt.value = dt;
        advect.uVelocity.value = f.velocity.read.texture;
        advect.uSource.value = f.velocity.read.texture;
        advect.uFade.value = fade * 1.4;
        this.run(this.advectPass, f.velocity.write);
        f.velocity.swap();

        advect.uVelocity.value = f.velocity.read.texture;
        advect.uSource.value = f.ink.read.texture;
        advect.uFade.value = fade;
        this.run(this.advectPass, f.ink.write);
        f.ink.swap();
      }

      queueSplat(u, v, du, dv, turn) {
        if (this.splats.length > 32) this.splats.shift();
        this.splats.push([u, v, du, dv, turn]);
        this.fluidUntil = performance.now() + Math.max(1.5, this.params.trail * 5) * 1000;
      }

      update(now) {
        const dt = Math.min(0.05, Math.max(0, (now - this.last) / 1000));
        this.last = now;
        const s = this.params;

        if (!s.paused) this.time += dt * s.speed;
        this.introClock = s.intro ? this.introClock + dt / Math.max(0.2, s.introDuration) : 1;
        const introLinear = Math.min(this.introClock, 1);
        const introEase = introLinear < 0.5 ? 4 * introLinear * introLinear * introLinear : 1 - Math.pow(-2 * introLinear + 2, 3) / 2;

        if (this.fluid && this.splats.length) {
          const radius = Math.pow(clamp(s.cursorSize, 4, 600) / this.height, 2) * 0.35;
          const aspect = this.width / this.height;
          for (const [u, v, du, dv, turn] of this.splats) {
            if (turn === null) {
              this.splat(this.fluid.velocity, [u, v], [du * SPLAT_FORCE, dv * SPLAT_FORCE, 0], radius);
              this.splat(this.fluid.ink, [u, v], [0.13, 0, 0], radius);
              continue;
            }
            const jet = radius * 0.55;
            const reach = Math.sqrt(jet * 0.5) * 1.9;
            const push = SPLAT_FORCE * 0.08;
            for (let i = 0; i < SPLASH_JETS; i++) {
              const angle = turn + (i / SPLASH_JETS) * Math.PI * 2;
              const dx = Math.cos(angle);
              const dy = Math.sin(angle);
              const point = [u + (dx * reach) / aspect, v + dy * reach];
              const spin = [(dx - dy) * Math.SQRT1_2 * push, (dy + dx) * Math.SQRT1_2 * push, 0];
              this.splat(this.fluid.velocity, point, spin, jet);
              this.splat(this.fluid.ink, point, [0.75, 0, 0], jet);
            }
            this.splat(this.fluid.ink, [u, v], [0.45, 0, 0], radius);
          }
          this.splats.length = 0;
          this.fluidDirty = true;
        }

        const fluidActive = this.fluid !== null && now < this.fluidUntil;
        if (this.fluid) {
          if (fluidActive) this.stepFluid(this.fluid, Math.min(Math.max(dt, 1 / 240), 1 / 30));
        }

        const grid = this.layout();

        this.fieldUniforms.uSize.value = [this.width, this.height];
        this.fieldUniforms.uGrid.value = grid.grid;
        this.fieldUniforms.uOrigin.value = grid.origin;
        this.fieldUniforms.uSlat.value = [grid.slatW, grid.slatH];
        this.fieldUniforms.uTime.value = this.time;
        this.fieldUniforms.uScale.value = s.scale;
        this.fieldUniforms.uDirection.value = (s.direction * Math.PI) / 180;
        this.fieldUniforms.uChop.value = clamp(s.chop, 0, 1.5);
        this.fieldUniforms.uStretch.value = clamp(s.stretch, 0, 0.95);
        this.fieldUniforms.uGlint.value = Math.max(0, s.glint);
        this.fieldUniforms.uContrast.value = clamp(s.contrast, 0.2, 4);
        this.fieldUniforms.uPerspective.value = clamp(s.perspective, 0, 1);
        this.fieldUniforms.uFog.value = clamp(s.fog, 0, 1);
        this.fieldUniforms.uIntro.value = introEase;
        this.fieldUniforms.uFluid.value = fluidActive ? 1 : 0;
        this.fieldUniforms.tVelocity.value = this.fluid ? this.fluid.velocity.read.texture : this.blank;
        this.fieldUniforms.tInk.value = this.fluid ? this.fluid.ink.read.texture : this.blank;
        this.fieldUniforms.uFluidTexel.value = this.fluidTexel.value;
        this.fieldUniforms.uInk.value = clamp(s.cursorStrength, 0, 3);
        this.fieldUniforms.uBrightness.value = [0.5, 1, 1, 0.7];
        this.fieldUniforms.uLean.value = clamp(s.lean, 0, 1);
        this.renderer.render({ scene: this.fieldMesh, target: this.fieldTarget });

        this.slatUniforms.uSize.value = [this.width, this.height];
        this.slatUniforms.uDpr.value = this.renderer.dpr;
        this.slatUniforms.uGrid.value = grid.grid;
        this.slatUniforms.uOrigin.value = grid.origin;
        this.slatUniforms.uSlat.value = [grid.slatW, grid.slatH];
        this.slatUniforms.uRound.value = clamp(s.roundness, 0, 1);
        this.slatUniforms.uTilt.value = fluidActive && s.lean > 0 ? grid.tilt : 0;
        this.slatUniforms.uColor.value = s.color.slice(0, 3);
        this.slatUniforms.uGlintColor.value = s.glintColor.slice(0, 3);
        this.slatUniforms.uBackground.value = s.backgroundColor;
        this.renderer.render({ scene: this.slatMesh });
      }
    }


let engine=null,layer=null,card=null,active=false,hostVisible=true,motion=true,raf=0,frames=0,error='',lost=false,impulses=0;
// 空闲节流（2026-12-16 用户留用建议 p26）：静止 2 秒后降到约 10 帧/秒，任何输入/悬停立即恢复满帧
let lastActive=performance.now(),idleTimer=0,idleFrames=0;const kIdleMs=2000,kIdleFrameMs=100;
const config={targetRows:10,slatWidth:6.5,gap:1.8,brightness:{min:50,base:100,max:100,press:70}};
function stop(){cancelAnimationFrame(raf);raf=0;clearTimeout(idleTimer);idleTimer=0}
function wake(){lastActive=performance.now();if(idleTimer){clearTimeout(idleTimer);idleTimer=0;if(visible()&&engine)raf=requestAnimationFrame(tick)}}
function visible(){return active&&hostVisible&&!document.hidden&&motion&&!lost&&!error}
function tick(now){raf=0;if(!visible())return;try{engine.update(now);frames++}catch(e){error=String(e);fallback();return}if(now-lastActive>kIdleMs){idleFrames++;idleTimer=setTimeout(()=>{idleTimer=0;if(visible())raf=requestAnimationFrame(tick)},kIdleFrameMs)}else raf=requestAnimationFrame(tick)}
function resume(){stop();if(visible()&&engine){engine.last=performance.now();raf=requestAnimationFrame(tick)}}
function fallback(){stop();layer?.replaceChildren();if(layer){layer.style.backgroundImage='repeating-linear-gradient(to bottom,#a855f7 0 55%,transparent 55% 100%)';layer.style.backgroundSize='8.3px 10%';layer.style.opacity='.5'}}
function init(){try{layer.replaceChildren();engine=new MicroSlatsEngine(layer,10);if(!engine.renderer.isWebgl2)throw Error('WebGL2 unavailable');engine.params.intro=false;engine.gl.canvas.addEventListener('webglcontextlost',e=>{e.preventDefault();lost=true;stop()});engine.gl.canvas.addEventListener('webglcontextrestored',()=>{lost=false;error='';init();resume()});error='';engine.update(performance.now())}catch(e){error=String(e);engine=null;fallback()}}
function pulse(commit=false){wake();if(!active||!engine||!visible())return;const item=card.querySelector('.cand-item.active');const r=card.getBoundingClientRect(),t=item?.getBoundingClientRect();const u=t?Math.max(0,Math.min(1,(t.left+t.width/2-r.left)/Math.max(1,r.width))):.5;const v=t?Math.max(0,Math.min(1,1-(t.top+t.height/2-r.top)/Math.max(1,r.height))):.5;engine.splats.length=0;engine.splashTurn+=2.4;engine.queueSplat(u,v,commit?.4:.25,0,commit?engine.splashTurn:null);impulses++}
window.IMEMicroSlats={sync(c,s,m){wake();card=c;active=s.look==='micro-slats'&&s.candidates.length>0;motion=m!==false;if(!active){if(layer)layer.hidden=true;stop();return}if(!layer){layer=document.createElement('div');layer.className='micro-slats-canvas';c.prepend(layer);init();c.addEventListener('pointermove',e=>{wake();if(!visible()||!engine)return;const r=c.getBoundingClientRect(),x=(e.clientX-r.left)/r.width,y=1-(e.clientY-r.top)/r.height,p=engine.pointer;if(p.tracked)engine.queueSplat(x,y,x-p.x,y-p.y,null);p.x=x;p.y=y;p.tracked=true});c.addEventListener('pointerleave',()=>{if(engine)engine.pointer.tracked=false})}layer.hidden=false;if(engine&&!lost&&!error){if(engine.width!==c.clientWidth||engine.height!==c.clientHeight)engine.resize();engine.update(performance.now())}resume()},impulse:()=>pulse(false),commit:()=>pulse(true),diagnostics:()=>({config,ready:!!engine?.renderer.isWebgl2&&!lost,error,running:!!raf||!!idleTimer,idle:!!idleTimer||performance.now()-lastActive>kIdleMs,idleFrames,active,frames,impulses,lost,rows:engine?.layout().grid[1],fluid:!!engine?.fluid,width:engine?.width,height:engine?.height,pitchY:engine?(engine.height+1.8)/10:0,slatH:engine?Math.max(1,(engine.height+1.8)/10-1.8):0})};
document.addEventListener('visibilitychange',resume);window.addEventListener('ime-host-visibility',e=>{hostVisible=typeof e.detail==='boolean'?e.detail:e.detail?.visible!==false;if(!hostVisible&&engine)engine.splats.length=0;resume()});window.addEventListener('pagehide',stop);window.addEventListener('pageshow',resume);

})();
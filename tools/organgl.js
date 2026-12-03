// node tools/organgl.js [presets] (the page served at http://127.0.0.1:8765/): VS_ORGAN, the
// page's GLSL evaluator, against VerdantCore.evalOrgan, every vertex read back by
// transform feedback (headless Chromium, SwiftShader). docs/parametric-organs.md
const { chromium } = require('playwright');
(async () => {
  const names = (process.argv[2] || 'lettuce,grass,tulip,cabbage').split(',');
  const b = await chromium.launch({ args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
  const p = await b.newPage();
  const errs = []; p.on('pageerror', e => errs.push(e.message));
  await p.goto(process.env.VERDANT_URL || 'http://127.0.0.1:8765/index.html');
  await p.waitForFunction(() => typeof VS_ORGAN === 'string' && typeof VerdantCore === 'object');
  for (const n of names) {
    const r = await p.evaluate((n) => {
      const C = VerdantCore, flat = { ...C.DEFAULTS, ...PRESETS[n] };
      const res = C.generatePlant(flat);
      const { plant } = VerdantOutput.packPlant(C, res, {}, new Set(), flat);
      const cv = document.createElement('canvas'), g = cv.getContext('webgl2');
      const sh = (t, src) => { const s = g.createShader(t); g.shaderSource(s, src); g.compileShader(s); if (!g.getShaderParameter(s, g.COMPILE_STATUS)) throw new Error(g.getShaderInfoLog(s)); return s; };
      const pr = g.createProgram();
      g.attachShader(pr, sh(g.VERTEX_SHADER, VS_ORGAN));
      g.attachShader(pr, sh(g.FRAGMENT_SHADER, '#version 300 es\nprecision highp float; out vec4 o; void main(){ o = vec4(1.0); }'));
      g.transformFeedbackVaryings(pr, ['vP', 'vN', 'vC'], g.SEPARATE_ATTRIBS);
      g.linkProgram(pr); if (!g.getProgramParameter(pr, g.LINK_STATUS)) throw new Error(g.getProgramInfoLog(pr));
      g.useProgram(pr);
      const out = [];
      for (const x of [0.08, 0.3, 0.55, 0.8, 1]) {
        let maxP = 0, maxN = 0, maxC = 0, nv = 0, maxLen = 0;
        for (let si = 0; si < plant.organSets.length; si++) {
          const os = plant.organSets[si], cos = res.organSets[si], B = os.blade, nO = os.organCount;
          if (os.kind === 'linear') continue;   // (VS_MAIN: position + (x - 1) rate)
          if (os.kind === 'frond') {
            // the page's own upload, on this context; hidden vertices (pinnae too small
            // yet) dropped, the rest in order against the JS evaluator
            const keepGl = gl; gl = g;
            let fo;
            try {
              const fp = (globalThis.__fp = globalThis.__fp || (() => {
                const sh2 = (t, src) => { const q = g.createShader(t); g.shaderSource(q, src); g.compileShader(q); if (!g.getShaderParameter(q, g.COMPILE_STATUS)) throw new Error(g.getShaderInfoLog(q)); return q; };
                const q = g.createProgram(); g.attachShader(q, sh2(g.VERTEX_SHADER, VS_FROND));
                g.attachShader(q, sh2(g.FRAGMENT_SHADER, '#version 300 es\nprecision highp float; out vec4 o; void main(){ o = vec4(1.0); }'));
                g.transformFeedbackVaryings(q, ['vP', 'vN', 'vC', 'vAO'], g.SEPARATE_ATTRIBS); g.linkProgram(q);
                if (!g.getProgramParameter(q, g.LINK_STATUS)) throw new Error(g.getProgramInfoLog(q)); return q; })());
              g.useProgram(fp);
              fo = uploadFronds([os])[0];
              bladeUniforms(fp, B); frondUniforms(fp, os.frond);
              const u2 = (k) => g.getUniformLocation(fp, k);
              g.uniform1i(u2('uEntries'), fo.entries); g.uniform1i(u2('uOrg'), 0); g.uniform1i(u2('uLay'), 1);
              g.activeTexture(g.TEXTURE0); g.bindTexture(g.TEXTURE_2D, fo.tex); g.activeTexture(g.TEXTURE1); g.bindTexture(g.TEXTURE_2D, fo.lay);
              g.uniform1f(u2('uX'), x); g.uniform1f(u2('uKeys'), 1); g.uniform1f(u2('uSeason'), 0.3); g.uniform1f(u2('uWind'), 0); g.uniform1f(u2('uTime'), 0);
              g.uniformMatrix4fv(u2('uVP'), false, [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]);
            } finally { gl = keepGl; }
            const vpo = fo.verts, N = vpo * nO;
            const bufs = [3, 3, 3, 1].map((k) => { const bb = g.createBuffer(); g.bindBuffer(g.TRANSFORM_FEEDBACK_BUFFER, bb); g.bufferData(g.TRANSFORM_FEEDBACK_BUFFER, N * 4 * k, g.STREAM_READ); return bb; });
            const tf = g.createTransformFeedback(); g.bindTransformFeedback(g.TRANSFORM_FEEDBACK, tf);
            bufs.forEach((bb, i) => g.bindBufferBase(g.TRANSFORM_FEEDBACK_BUFFER, i, bb));
            g.bindVertexArray(g.createVertexArray());
            g.enable(g.RASTERIZER_DISCARD); g.beginTransformFeedback(g.POINTS); g.drawArraysInstanced(g.POINTS, 0, vpo, nO); g.endTransformFeedback(); g.disable(g.RASTERIZER_DISCARD);
            g.bindTransformFeedback(g.TRANSFORM_FEEDBACK, null);
            const rd = bufs.map((bb, i) => { const a = new Float32Array(N * (i === 3 ? 1 : 3)); g.bindBuffer(g.TRANSFORM_FEEDBACK_BUFFER, bb); g.getBufferSubData(g.TRANSFORM_FEEDBACK_BUFFER, 0, a); return a; });
            for (let oi = 0; oi < nO; oi++) {
              const m = new MeshBuf(); C.evalOrgan(cos, cos.organs[oi], x, m);
              const L = cos.organs[oi].len[0] + cos.organs[oi].len[1] * x; maxLen = Math.max(maxLen, L);
              let v = 0;
              for (let q = 0; q < vpo; q++) {
                const k = (oi * vpo + q) * 3;
                if (rd[3][oi * vpo + q] === 0 && rd[1][k] === 0 && rd[1][k + 1] === 0 && rd[1][k + 2] === 0) continue;   // (hidden)
                if (v >= m.count) { v++; continue; }
                for (let a2 = 0; a2 < 3; a2++) {
                  maxP = Math.max(maxP, Math.abs(rd[0][k + a2] - m.pos[v * 3 + a2]));
                  maxN = Math.max(maxN, Math.abs(rd[1][k + a2] - m.norm[v * 3 + a2]));
                  maxC = Math.max(maxC, Math.abs(rd[2][k + a2] - m.col[v * 3 + a2]));
                }
                v++;
              }
              if (v !== m.count) throw new Error('frond ' + oi + ': ' + v + ' shown, JS ' + m.count);
              nv += v;
            }
            continue;
          }
          const W = ORGAN_TEX_ROW * ORGAN_TEXELS, H = Math.ceil(nO / ORGAN_TEX_ROW), data = new Float32Array(W * H * 4); data.set(os.organs);
          const tex = g.createTexture(); g.bindTexture(g.TEXTURE_2D, tex);
          g.texParameteri(g.TEXTURE_2D, g.TEXTURE_MIN_FILTER, g.NEAREST); g.texParameteri(g.TEXTURE_2D, g.TEXTURE_MAG_FILTER, g.NEAREST);
          g.texImage2D(g.TEXTURE_2D, 0, g.RGBA32F, W, H, 0, g.RGBA, g.FLOAT, data);
          const u = (k) => g.getUniformLocation(pr, k);
          g.uniform1i(u('uOrg'), 0); g.uniform1i(u('uRows'), os.rows); g.uniform1i(u('uCols'), os.cols); g.uniform1f(u('uX'), x);
          g.uniform1f(u('uPeakPow'), B.peakPow); g.uniform1f(u('uVFold'), B.vFoldRad); g.uniform1f(u('uNBias'), B.normalBias);
          g.uniform1f(u('uSag'), B.sag); g.uniform1f(u('uApex'), B.apexShape); g.uniform1f(u('uBase'), B.baseShape);
          g.uniform1f(u('uLobes'), B.lobes); g.uniform1f(u('uLobeDepth'), B.lobeDepth); g.uniform1f(u('uSerr'), B.serration);
          g.uniform1f(u('uTeeth'), B.teeth); g.uniform1f(u('uBendDeg'), B.bendDeg); g.uniform1f(u('uVarieg'), B.variegation);
          g.uniform1f(u('uCoil'), B.coil); g.uniform1f(u('uGrav'), B.gravity); g.uniform1f(u('uFloor'), B.floor);
          g.uniform3fv(u('uVarCol'), B.variegationColor); g.uniform3fv(u('uGravDir'), B.gravityDir); g.uniform3fv(u('uUp'), B.up);
          g.uniform1f(u('uThick'), B.thickness); g.uniform3fv(u('uAbax'), B.abaxialColor); g.uniform1f(u('uKeys'), 1); g.uniform1f(u('uSeason'), 0.3); g.uniform1f(u('uWind'), 0); g.uniform1f(u('uTime'), 0);
          g.uniformMatrix4fv(u('uVP'), false, [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]);
          const vpo = (os.rows + 1) * os.cols * (B.thickness > 0 ? 2 : 1), N = vpo * nO;
          const bufs = [0, 1, 2].map(() => { const bb = g.createBuffer(); g.bindBuffer(g.TRANSFORM_FEEDBACK_BUFFER, bb); g.bufferData(g.TRANSFORM_FEEDBACK_BUFFER, N * 12, g.STREAM_READ); return bb; });
          const tf = g.createTransformFeedback(); g.bindTransformFeedback(g.TRANSFORM_FEEDBACK, tf);
          bufs.forEach((bb, i) => g.bindBufferBase(g.TRANSFORM_FEEDBACK_BUFFER, i, bb));
          const vao = g.createVertexArray(); g.bindVertexArray(vao);
          g.enable(g.RASTERIZER_DISCARD); g.beginTransformFeedback(g.POINTS);
          g.drawArraysInstanced(g.POINTS, 0, vpo, nO);
          g.endTransformFeedback(); g.disable(g.RASTERIZER_DISCARD);
          g.bindTransformFeedback(g.TRANSFORM_FEEDBACK, null);
          const rd = bufs.map(bb => { const a = new Float32Array(N * 3); g.bindBuffer(g.TRANSFORM_FEEDBACK_BUFFER, bb); g.getBufferSubData(g.TRANSFORM_FEEDBACK_BUFFER, 0, a); return a; });
          // the JS evaluator, organ by organ
          for (let oi = 0; oi < nO; oi++) {
            const m = new MeshBuf();
            C.evalOrgan(cos, cos.organs[oi], x, m);
            if (m.count !== vpo) throw new Error('vertex count ' + m.count + ' vs ' + vpo);
            const L = cos.organs[oi].len[0] + cos.organs[oi].len[1] * x; maxLen = Math.max(maxLen, L);
            for (let v = 0; v < vpo; v++) {
              const k = (oi * vpo + v) * 3;
              for (let a = 0; a < 3; a++) {
                maxP = Math.max(maxP, Math.abs(rd[0][k + a] - m.pos[v * 3 + a]));
                maxN = Math.max(maxN, Math.abs(rd[1][k + a] - m.norm[v * 3 + a]));
                maxC = Math.max(maxC, Math.abs(rd[2][k + a] - m.col[v * 3 + a]));
              }
            }
            nv += vpo;
          }
        }
        out.push({ x, nv, maxP, maxN, maxC, maxLen });
      }
      return out;
    }, n).catch(e => ({ err: e.message }));
    if (r.err) console.log(n, 'ERROR', r.err);
    else for (const q of r) console.log(n.padEnd(8), 'x', q.x, 'verts', q.nv, 'max |dpos| m', q.maxP.toExponential(2), '(leaf', q.maxLen.toFixed(3), 'm)', 'max |dn|', q.maxN.toExponential(2), 'max |dcol|', q.maxC.toExponential(2));
  }
  if (errs.length) console.log('page errors', errs.join(' | '));
  await b.close();
})();

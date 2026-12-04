// Checks the C++ core (build/verdant-test.wasm) against the JavaScript core, bit for bit.
//   cpp/build.sh && node cpp/test/parity.mjs
// Each check runs the same inputs through both and compares the doubles' bits.
import fs from 'node:fs';
import vm from 'node:vm';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const wasm = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(path.join(here, '..', 'build', 'verdant-test.wasm'))), { env: { vd_on_pass() {}, vd_on_cluster_pool() {} } });
const W = wasm.exports;
W._initialize();

// The JavaScript core, loaded as a script so its top-level names (PRNG, hash32, ...) are reachable.
const ctx = vm.createContext({ console, Math, performance: { now: () => 0 } });
for (const f of ['verdant-core.js', 'verdant-params.js', 'verdant-presets.js']) {
  vm.runInContext(fs.readFileSync(path.join(root, 'src', f), 'utf8'), ctx, { filename: f });
}
vm.runInContext(fs.readFileSync(path.join(here, '..', 'js', 'params-pack.js'), 'utf8'), ctx, { filename: 'params-pack.js' });
const J = (expr) => vm.runInContext(expr, ctx);
const PRNG = J('PRNG'), hash32 = J('hash32'), transport = J('transport'), initNormal = J('initNormal'),
  V3 = J('V3'), hexRgb = J('hexRgb'), srgbLin = J('srgbLin'), deg2rad = J('deg2rad'), clamp = J('clamp');

// Scratch memory in the module for array arguments.
const scratch = W.vd_alloc(1 << 16);
const F64 = () => new Float64Array(W.memory.buffer, scratch, 4096);
const U8 = () => new Uint8Array(W.memory.buffer, scratch + 32768, 1024);

let fails = 0, checks = 0;
const bits = new Float64Array(1), bitsU = new BigUint64Array(bits.buffer);
const same = (a, b) => { if (Number.isNaN(a) && Number.isNaN(b)) return true; bits[0] = a; const x = bitsU[0]; bits[0] = b; return x === bitsU[0]; };
function check(name, n, f) {
  let bad = 0, first = null;
  for (let i = 0; i < n; i++) {
    const r = f(i);
    if (!r) continue;
    const [js, cpp, args] = r;
    checks++;
    if (!same(js, cpp)) { bad++; if (!first) first = { args, js, cpp }; }
  }
  if (bad) { fails += bad; console.log(`FAIL ${name}: ${bad} of ${n}`, first); } else console.log(`ok   ${name} (${n})`);
}

// A deterministic input stream (not the PRNG under test).
let st = 0x9e3779b9;
const u = () => { st ^= st << 13; st >>>= 0; st ^= st >>> 17; st ^= st << 5; st >>>= 0; return st / 4294967296; };
const wide = () => { const k = u(); return k < 0.6 ? (u() * 2 - 1) * 10 : k < 0.8 ? (u() * 2 - 1) * 1e3 : k < 0.95 ? (u() * 2 - 1) * Math.pow(10, u() * 40 - 20) : [0, -0, 1, -1, 0.5, Math.PI, Infinity, -Infinity, NaN, 1e308, 5e-324][Math.floor(u() * 11)]; };

// --- math: every function the core calls, hot (optimised) and cold
const M1 = ['sin', 'cos', 'tan', 'exp', 'log', 'log2', 'log10', 'atan', 'acos', 'asin', 'tanh', 'sinh', 'cosh', 'expm1', 'log1p', 'cbrt', 'round', 'sign', 'atanh', 'asinh', 'acosh'];
const N = 200000;
M1.forEach((name, id) => {
  const f = Math[name];
  const inp = (i) => (name.startsWith('a') && name !== 'atan' && name !== 'asinh' ? (u() * 2.2 - 1.1) * (name === 'acosh' ? 50 : 1) : i % 4 === 0 ? Math.round(wide() * 2) / 2 : wide());
  check(`Math.${name}`, N, () => { const x = inp(0); return [f(x), W.math1(id, x), x]; });
});
const M2 = ['pow', 'atan2', 'hypot', 'max', 'min'];
M2.forEach((name, id) => {
  const f = Math[name];
  check(`Math.${name}`, N, (i) => {
    let x = wide(), y = wide();
    if (name === 'pow' && i % 2) { x = u() * 3; y = (u() * 2 - 1) * 8; }
    if (name === 'pow' && i % 7 === 0) y = [0.5, 2, 3, -1, 2.4, 1 / 2.2, Infinity, NaN][i % 8];
    if (name === 'pow' && i % 11 === 0) x = [1, -1, 0, -0, NaN][i % 5];
    if ((name === 'max' || name === 'min') && i % 5 === 0) { x = [0, -0][i % 2]; y = [0, -0, NaN][i % 3]; }
    return [f(x, y), W.math2(id, x, y), [x, y]];
  });
});
check('Math.hypot(3)', N, () => { const x = wide(), y = wide(), z = wide(); return [Math.hypot(x, y, z), W.math3(0, x, y, z), [x, y, z]]; });

// --- PRNG and hash32
check('PRNG', 2000, (i) => {
  const seed = i < 1000 ? Math.floor(u() * 4294967296) : [0, 1, -1, 4294967295, 4294967296, 2.7, -3.5, 1e12][i % 8];
  const r = new PRNG(seed); const skip = i % 50; for (let k = 0; k < skip; k++) r.next();
  W.t_prng(seed, skip, 1, scratch); return [r.next(), F64()[0], seed];
});
{ // a long stream, past the point the state stops being an exact integer would take too long;
  // check a few thousand draws of one stream instead
  const r = new PRNG(40921); W.t_prng(40921, 0, 4000, scratch); const out = F64().slice(0, 4000);
  check('PRNG stream', 4000, (i) => [r.next(), out[i], i]);
}
check('PRNG.range', 2000, () => { const s = Math.floor(u() * 1e9), a = wide(), b = wide(); return [new PRNG(s).range(a, b), W.t_prng_range(s, a, b), [s, a, b]]; });
check('hash32', 20000, (i) => {
  const n = 1 + (i % 6), xs = [];
  for (let k = 0; k < n; k++) xs.push(k % 3 === 0 ? Math.floor(u() * 1e6) : k % 3 === 1 ? wide() : Math.floor(u() * 4294967296));
  F64().set(xs); return [hash32(...xs), W.t_hash32(scratch, n) >>> 0, xs];
});
check('hash32(a,b,c)', 5000, () => { const a = Math.floor(u() * 1e9), b = u() * 100 - 50, c = Math.floor(u() * 1e4); return [hash32(a, b, c), W.t_hash32_3(a, b, c) >>> 0, [a, b, c]]; });

// --- vectors and frames (each component compared)
const unit = () => { const v = [u() * 2 - 1, u() * 2 - 1, u() * 2 - 1]; const l = Math.hypot(...v); return v.map(x => x / l); };
function check3(name, n, f) {
  const rs = [];
  for (let i = 0; i < n; i++) rs.push(f());
  check(name, n * 3, (i) => { const [js, cpp, a] = rs[Math.floor(i / 3)]; return [js[i % 3], cpp[i % 3], a]; });
}
const out3 = () => Array.from(F64().subarray(16, 19));
check3('transport', 20000, () => {
  const d0 = unit(), n0 = V3.norm(V3.perp(unit(), d0)), d1 = u() < 0.2 ? d0.map(x => x + (u() - 0.5) * 1e-6) : unit();
  F64().set([...d0, ...n0, ...d1]); W.t_transport(scratch, scratch + 128);
  return [transport(d0, n0, d1), out3(), [d0, n0, d1]];
});
check3('initNormal', 5000, () => { const d = unit(); F64().set(d); W.t_init_normal(scratch, scratch + 128); return [initNormal(d), out3(), d]; });
check3('V3.rotAxis', 20000, () => { const v = unit(), a = unit(), g = wide(); F64().set([...v, ...a, g]); W.t_rot_axis(scratch, scratch + 128); return [V3.rotAxis(v, a, g), out3(), [v, a, g]]; });

// --- colours
const hexes = ['#808080', '#000000', '#ffffff', '#3a5f2b', 'A1b2C3', '#12345', '', '#zz0011', '##123456', '#1234567', '#0g0000'];
for (let i = 0; i < 300; i++) hexes.push('#' + Math.floor(u() * 16777216).toString(16).padStart(6, '0'));
check3('hexRgb', hexes.length, (() => { let k = 0; return () => {
  const h = hexes[k++]; const b = new TextEncoder().encode(h); U8().set(b);
  W.t_hex_rgb(scratch + 32768, b.length, scratch + 128); return [hexRgb(h), out3(), h];
}; })());
check('srgbLin', 20000, () => { const c = u() < 0.9 ? u() : wide(); return [srgbLin(c), W.t_srgb_lin(c), c]; });
check('deg2rad', 20000, () => { const d = wide(); return [deg2rad(d), W.t_deg2rad(d), d]; });
check('clamp', 20000, () => { const v = wide(), a = wide(), b = wide(); return [clamp(v, a, b), W.t_clamp(v, a, b), [v, a, b]]; });

// --- parameters: every preset packed, decoded, and each order's settings read back
{
  const VC = J('VerdantCore'), packParams = J('packParams');
  const n = W.t_params_count();
  // the packed field order: decode a probe cfg and read the names from the packer's table
  const FIELDS = vm.runInContext(fs.readFileSync(path.join(here, '..', 'js', 'params-pack.js'), 'utf8').match(/const FIELDS = (\[.*\]);/)[1], ctx);
  if (FIELDS.length !== n) { fails++; console.log('FAIL params: field count', FIELDS.length, n); }
  const expect = (kind, en, v) => {
    if (kind === 'num' || kind === 'numN') return v === null || v === undefined ? NaN : v;
    if (kind === 'bool') return v ? 1 : 0;
    if (kind === 'boolN') return v === null || v === undefined ? -1 : v ? 1 : 0;
    if (kind === 'enum') return en.indexOf(v);
    return v;
  };
  const cfgs = [];
  for (const [name, preset] of Object.entries(VC.PRESET_PARAMS)) {
    cfgs.push([name, { ...VC.DEFAULTS, ...VC.paramsToFlat(VC.mergeParams(VC.DEFAULT_PARAMS, preset)) }]);
  }
  // overrides the presets may not exercise: strings, enums, nulls, gravTrop set per order
  cfgs.push(['overrides', { ...VC.DEFAULTS, perOrder: [null, { phyllo: 'distichous', gravTrop: 0.2, petalColor: '#123456' }, null, { bearsLeaves: false, nutationDegPerM: -3, leafSize: 0.1 }] }]);
  let checked = 0, bad = 0, first = null;
  const sb = W.vd_alloc(64), lb = W.vd_alloc(4);
  for (const [name, cfg] of cfgs) {
    const packed = packParams(cfg);
    const p = W.vd_alloc(packed.byteLength);
    new Float64Array(W.memory.buffer, p, packed.length).set(packed);
    const err = W.t_params_decode(p, packed.length);
    W.vd_free(p);
    if (err) { bad++; first = first || { name, err }; continue; }
    for (let k = 0; k <= cfg.orders + 1; k++) {
      const js = J('orderSettings')(cfg, k);
      W.t_params_order(k);
      for (let i = 0; i < n; i++) {
        const [key, kind, en] = FIELDS[i];
        const got = W.t_params_get(i, sb, lb), len = new Int32Array(W.memory.buffer, lb, 1)[0];
        let ok;
        if (kind === 'str') {
          const want = js[key];
          const s = len < 0 ? null : new TextDecoder().decode(new Uint8Array(W.memory.buffer, sb, len));
          ok = (want ?? null) === s;
          if (!ok && !first) first = { name, k, key, want, got: s };
        } else {
          const want = expect(kind, en, js[key]);
          ok = same(want, got);
          if (!ok && !first) first = { name, k, key, want, got };
        }
        checked++; checks++;
        if (!ok) bad++;
      }
    }
  }
  fails += bad;
  console.log(bad ? `FAIL params: ${bad} of ${checked}` : `ok   params (${cfgs.length} parameter sets, every order: ${checked})`, first || '');
}

// --- MeshBuf: the same random script of calls on both sides, every array compared
{
  const MeshBuf = J('MeshBuf');
  function jsMesh(seed, steps) {
    const r = new PRNG(seed), m = new MeshBuf();
    const signed3 = () => { const a = r.signed(), b = r.signed(), c = r.signed(); return [a, b, c]; };
    const K = r.next() < 0.5 ? 1 : 2 + Math.floor(r.next() * 3);
    for (let s = 0; s < steps; s++) {
      const a = r.next();
      if (a < 0.55) {
        let p = signed3();
        if (m.count > 0 && r.next() < 0.05) { const i = Math.floor(r.next() * m.count); p = m.pos.slice(i * 3, i * 3 + 3); }
        const n = signed3();
        const u = r.next(), v = r.next();
        let c;
        if (K > 1 && r.next() < 0.3) { c = []; for (let i = 0; i < 3 * K; i++) c.push(r.range(-0.2, 1.2)); }
        else { const x = r.range(-0.2, 1.2), y = r.range(-0.2, 1.2), z = r.range(-0.2, 1.2); c = [x, y, z]; }
        const w0 = r.next(), w1 = r.next(), w2 = r.next();
        const ord = Math.floor(r.next() * 4), ao = r.next();
        m.vert(p, n, u, v, c, [w0, w1, w2], ord, ao);
      } else if (a < 0.75) {
        if (m.count >= 3) { const i = Math.floor(r.next() * m.count), j = Math.floor(r.next() * m.count), k = Math.floor(r.next() * m.count); m.tri(i, j, k); }
      } else if (a < 0.85) {
        if (m.count >= 4) { const i = Math.floor(r.next() * m.count), j = Math.floor(r.next() * m.count), k = Math.floor(r.next() * m.count), l = Math.floor(r.next() * m.count); m.quad(i, j, k, l); }
      } else if (a < 0.9) {
        if (r.next() < 0.5) m.anchor = null;
        else { const p = signed3(); const w0 = r.next(), w1 = r.next(), w2 = r.next(), k = r.next(); m.anchor = { p, w: [w0, w1, w2], k }; }
      } else if (a < 0.95) {
        if (r.next() < 0.4) m.tlNow = null;
        else { const t0 = r.range(-1, 2), t1 = r.range(-1, 2), t2 = r.range(-1, 2), t3 = r.range(-1, 2); m.tlNow = [t0, t1, t2, t3]; }
      } else {
        if (r.next() < 0.4) m.orgNow = null; else m.orgNow = signed3();
      }
    }
    return m;
  }
  let bad = 0, checked = 0, first = null;
  const pp = W.vd_alloc(4);
  for (let t = 0; t < 300; t++) {
    const seed = 1000 + t, steps = 50 + (t % 7) * 150;
    const m = jsMesh(seed, steps);
    W.t_mesh_build(seed, steps);
    const arrays = [m.pos, m.norm, m.uv, m.col, m.wind, m.order, m.ao, m.idx, m.tl, m.org, ...(m.colK || [])];
    for (let w = 0; w < arrays.length + 1; w++) {
      const want = arrays[w] || null;
      const len = W.t_mesh_arr(w, pp), ptr = new Uint32Array(W.memory.buffer, pp, 1)[0];
      if ((want === null) !== (len < 0) || (want && want.length !== len)) { bad++; first = first || { seed, w, want: want && want.length, len }; continue; }
      if (!want) continue;
      const got = w === 7 ? new Uint32Array(W.memory.buffer, ptr, len) : new Float64Array(W.memory.buffer, ptr, len);
      for (let i = 0; i < len; i++) { checked++; checks++; if (!same(want[i], got[i])) { bad++; first = first || { seed, w, i, want: want[i], got: got[i] }; } }
    }
  }
  fails += bad;
  console.log(bad ? `FAIL MeshBuf: ${bad}` : `ok   MeshBuf (300 meshes, ${checked} values)`, first || '');
}

// --- section 2: light fields, supports, the plant's year
{
  const VC = J('VerdantCore'), packParams = J('packParams');
  const LightField3D = J('LightField3D'), FoliageLight = J('FoliageLight'), buildSupport = J('buildSupport'),
    querySurface = J('querySurface'), supportMesh = J('supportMesh'), plantYear = J('plantYear');
  const np = W.vd_alloc(4);
  const out = () => { const p = W.t_out(np), n = new Int32Array(W.memory.buffer, np, 1)[0]; return new Float64Array(W.memory.buffer, p, n); };
  const cmpArr = (name, want, got) => {
    if (want.length !== got.length) { fails++; console.log(`FAIL ${name}: length ${want.length} vs ${got.length}`); return false; }
    for (let i = 0; i < want.length; i++) { checks++; if (!same(want[i], got[i])) { fails++; console.log(`FAIL ${name} at ${i}:`, want[i], got[i]); return false; } }
    return true;
  };
  // fields
  let ok = true, nv = 0;
  for (let t = 0; t < 40; t++) {
    const seed = 500 + t, steps = 200 + t * 50, ext = 0.5 + (t % 5) * 3.1, res = 16 + (t % 3) * 12;
    const r = new PRNG(seed), lf = new LightField3D(ext, 24), fl = new FoliageLight(ext, res), want = [];
    for (let s = 0; s < steps; s++) {
      const a = r.next();
      const px = r.signed() * ext * 1.2, py = r.range(-0.3, 2.2) * ext, pz = r.signed() * ext * 1.2, p = [px, py, pz];
      if (a < 0.4) lf.add(p, r.next());
      else if (a < 0.7) fl.add(p, r.next() * 0.05);
      else if (a < 0.85) want.push(...lf.avoidGrad(p));
      else { const dx = r.signed(), dy = r.signed(), dz = r.signed(); want.push(fl.depth(p, V3.norm([dx, dy, dz]))); }
    }
    want.push(...lf.grid, ...fl.lad);
    W.t_fields(seed, steps, ext, res);
    ok = cmpArr('fields ' + seed, want, out()) && ok; nv += want.length;
  }
  if (ok) console.log(`ok   LightField3D, FoliageLight (40 scripts, ${nv} values)`);

  // supports and the year, over random support and date settings
  const decode = (cfg) => {
    const packed = packParams(cfg), p = W.vd_alloc(packed.byteLength);
    new Float64Array(W.memory.buffer, p, packed.length).set(packed);
    const e = W.t_params_decode(p, packed.length); W.vd_free(p);
    if (e) throw new Error('decode ' + e);
  };
  const pp = W.vd_alloc(4);
  const meshArrays = (m) => [m.pos, m.norm, m.uv, m.col, m.wind, m.order, m.ao, m.idx, m.tl, m.org, ...(m.colK || [])];
  const cmpMesh = (name, m) => {
    const arrays = meshArrays(m);
    for (let w = 0; w < arrays.length; w++) {
      const want = arrays[w] || null, len = W.t_mesh_arr(w, pp), ptr = new Uint32Array(W.memory.buffer, pp, 1)[0];
      if ((want === null) !== (len < 0)) { fails++; console.log(`FAIL ${name} array ${w} presence`); return false; }
      if (!want) continue;
      if (!cmpArr(`${name} array ${w}`, want, w === 7 ? new Uint32Array(W.memory.buffer, ptr, len) : new Float64Array(W.memory.buffer, ptr, len))) return false;
    }
    return true;
  };
  const modes = ['none', 'stake', 'trellis', 'mesh', 'pergola', 'pillar', 'wall', 'pod'];
  let sOk = true, yOk = true, sv = 0;
  const r = new PRNG(77);
  for (let t = 0; t < 160; t++) {
    const cfg = { ...VC.DEFAULTS, supportMode: modes[t % modes.length], supportHeight: r.range(0, 3), supportOffset: r.signed() * 0.8,
      supportSpan: r.range(0, 3), supportWireSpacing: r.range(0, 0.5), supportRadius: r.range(0, 0.05), supportWireStart: r.range(0, 1.5),
      substrateTilt: t % 3 === 0 ? r.range(0, 80) : 0, supportColor: t % 4 === 0 ? '#5a4632' : VC.DEFAULTS.supportColor,
      bloomTime: r.range(0, 1), ripeTime: r.range(0, 1.5), floweringTime: r.range(0, 0.5) };
    decode(cfg);
    const S = buildSupport(cfg), want = [], q = new PRNG(900 + t);
    for (let i = 0; i < 400; i++) {
      const x = q.signed() * 3, y = q.range(-1, 6), z = q.signed() * 3, s = querySurface([x, y, z], S);
      if (!s) { for (let k = 0; k < 11; k++) want.push(NaN); continue; }
      const ax = s.axis || [NaN, NaN, NaN];
      want.push(s.dist, ...s.normal, ...s.closest, ...ax, s.r === undefined ? NaN : s.r);
    }
    const caps = W.t_support(900 + t, 400);
    if ((S ? S.caps.length : -1) !== caps) { fails++; sOk = false; console.log('FAIL support caps', t, S && S.caps.length, caps); }
    sOk = cmpArr('querySurface ' + t, want, out()) && sOk; sv += want.length;
    sOk = cmpMesh('supportMesh ' + t, supportMesh(S, cfg)) && sOk;
    const Y = plantYear(cfg), yq = new PRNG(300 + t), yw = [];
    for (let i = 0; i < 200; i++) { const st = yq.range(-0.2, 1.1), tt = yq.range(-1, 2), d = yq.signed(); yw.push(Y.yr(st), Y.stageAt(tt), Y.spread(d)); }
    W.t_year(300 + t, 200);
    yOk = cmpArr('plantYear ' + t, yw, out()) && yOk;
  }
  if (sOk) console.log(`ok   buildSupport, querySurface, supportMesh (160 settings, ${sv} query values)`);
  if (yOk) console.log('ok   plantYear (160 settings)');

  // organ meshes: random leaf settings (preset values, the numbers jittered) and arguments
  const fns = Object.fromEntries(['bladeMesh', 'frondMesh', 'peltateMesh', 'polyTube', 'leafTube', 'sleeveMesh', 'sheathMesh', 'tendrilMesh', 'bendMesh', 'buildSupport', 'BLADE_KEYS', 'FROND_KEYS'].map(k => [k, J(k)]));
  const presetCfgs = Object.values(VC.PRESET_PARAMS).map(p => ({ ...VC.DEFAULTS, ...VC.paramsToFlat(VC.mergeParams(VC.DEFAULT_PARAMS, p)) }));
  const leafKeys = [...fns.BLADE_KEYS, ...fns.FROND_KEYS, 'supportMode', 'supportHeight', 'supportOffset', 'supportSpan', 'supportRadius', 'substrateTilt'];
  const kindNames = ['blade', 'frond', 'peltate', 'polyTube', 'leafTube', 'sleeve', 'sheath', 'tendril', 'bend'];
  const orR = new PRNG(4242);
  const kindOk = kindNames.map(() => true), kindN = kindNames.map(() => 0);
  for (let t = 0; t < 1800; t++) {
    const kind = t % 9, r = orR;
    const L = { ...presetCfgs[t % presetCfgs.length] };
    for (const k of leafKeys) {
      const v = presetCfgs[Math.floor(r.next() * presetCfgs.length)][k];
      L[k] = (typeof v === 'number' && !Number.isInteger(v) && r.next() < 0.5) ? v * r.range(0.6, 1.4) : v;
    }
    decode(L);
    const a = [];
    const n3 = (s = 1) => { const v = [r.signed() * s, r.signed() * s, r.signed() * s]; a.push(...v); return v; };
    const u3 = () => { const v = V3.norm([r.signed(), r.signed(), r.signed()]); a.push(...v); return v; };
    const num = (x) => { a.push(x); return x; };
    const col = (keyed) => {
      const K = keyed ? 4 : 1, c = [];
      for (let i = 0; i < 3 * K; i++) c.push(r.range(-0.1, 1.1));
      a.push(c.length, ...c); return c;
    };
    const seed = num(1000 + t);
    const up = t % 5 === 0 ? V3.norm([r.signed() * 0.4, 1, r.signed() * 0.4]) : [0, 1, 0];
    const X = { L, LEAF_FLOOR: num(r.range(-0.1, 0.05)), bladeLod: num(t % 7 < 5 ? t % 5 : 0) };
    X.gravDir = V3.norm([r.signed() * 0.2, -1, r.signed() * 0.2]); a.push(...X.gravDir);
    X.upAxis = up; a.push(...up);
    X.peakPow = num(r.range(0.5, 2)); X.s_g = num(r.range(0, 1.5)); X.vFoldRad = num(r.range(0, 0.5));
    X.vernCoil = num(r.next() < 0.3 ? r.range(0, 1) : 0); X.waterY = num(r.next() < 0.2 ? r.range(-0.2, 0.3) : -1e9);
    X.leafAgeNow = num(r.range(0, 1));
    const furl = num(r.next() < 0.2 ? r.next() : 0), wilt = num(r.next() < 0.2 ? r.next() : 0), coil = num(r.next() < 0.2 ? r.next() : 0);
    if (furl) X.furl = furl; if (wilt) X.wilt = wilt; if (coil) X.coilRows = coil;
    const lA = num(r.range(0.2, 0.6)), lB = num(r.range(0, 0.4));
    X.baseLeafCol = col(r.next() < 0.4); X.abaxCol = col(false); X.varCol = col(r.next() < 0.3);
    const rec = [];
    X.leafRNG = new PRNG(seed); X.leaves = new (J('MeshBuf'))();
    X.heightOf = (p) => V3.dot(p, up);
    X.liftTo = (p, f) => V3.addS(p, up, f - V3.dot(p, up));
    X.alongSubstrate = (d, lift) => V3.norm(V3.addS(d, up, lift - V3.dot(d, up)));
    X.lightAt = (p) => lA + lB * Math.sin(p[0] * 3 + p[2] * 2);
    X.onBlade = (ph, rr, cc) => rec.push(1, ph, rr, cc);
    X.onPinna = (p, s, k, q) => rec.push(2, p, s, k, q);
    X.counted = () => rec.push(3);
    J('bladeLenMax = { v: 0 }');
    const buf = X.leaves;
    if (kind === 0 || kind === 8) {
      const b = n3(0.5), d = u3(), s = u3(), len = num(r.range(0.01, 0.4)), hw = num(len * r.range(0.05, 0.6));
      fns.bladeMesh(X, b, d, s, len, hw, num(r.range(-1, 1.2)), num(r.range(-0.5, 0.8)), num(r.next() < 0.5 ? r.range(0, 0.5) : 0),
        num(r.range(0, 0.6)), n3(), num(1 + (t % 3)), num(r.range(0.6, 1.3)));
      if (kind === 8) {
        const n = 3 * 6, bd = []; for (let i = 0; i < n; i++) bd.push(r.signed() * 0.05);
        a.push(n, ...bd); const b0 = num(Math.floor(r.next() * Math.min(buf.count, 10)));
        fns.bendMesh(buf, b0, bd, up);
      }
    } else if (kind === 1) {
      fns.frondMesh(X, n3(0.5), u3(), u3(), num(r.range(0.05, 0.8)), n3(), num(1 + (t % 3)), num(r.range(-0.5, 1.2)), num(r.range(0.6, 1.3)));
    } else if (kind === 2) {
      fns.peltateMesh(X, n3(0.5), u3(), num(r.range(0.02, 0.4)), num(r.range(0, 0.05)), n3(), num(1 + (t % 3)), num(r.range(0.6, 1.3)));
    } else if (kind === 3) {
      const n = num(2 + Math.floor(r.next() * 8)), pts = [];
      let p = [0, 0, 0]; for (let i = 0; i < n; i++) { p = V3.add(p, [r.signed() * 0.05, r.range(0, 0.1), r.signed() * 0.05]); pts.push(p); a.push(...p); }
      const fade = r.next() < 0.5;
      fns.polyTube(buf, pts, num(r.range(0.001, 0.02)), num(r.range(0, 0.02)), col(r.next() < 0.3), n3(), num(t % 4), num(r.range(0, 1)), (num(fade ? 1 : 0), fade));
    } else if (kind === 4) {
      fns.leafTube(buf, n3(), n3(), num(r.range(0, 0.02)), num(r.range(0, 0.02)), col(r.next() < 0.3), n3(), num(t % 4), num(r.range(0, 1)));
    } else if (kind === 5) {
      const args = [n3(), u3(), u3(), num(r.range(0.001, 0.03)), num(r.range(0.001, 0.03)), num(r.range(0.005, 0.1)), num(r.range(-3, 3)), num(r.range(0.5, 6.3)),
        col(r.next() < 0.3), n3(), num(t % 4), num(r.range(0, 1))];
      const g0 = num(r.range(0.8, 1)), g1 = num(r.range(1, 1.2));
      fns.sleeveMesh(buf, ...args, [g0, g1]);
    } else if (kind === 6) {
      const n = num(2 + Math.floor(r.next() * 6)), N = [];
      for (let i = 0; i < n; i++) N.push({ pos: n3(), dir: u3(), normal: u3(), radius: num(r.range(0.002, 0.03)), wind: n3(), ao: num(r.range(0, 1)) });
      fns.sheathMesh(buf, N, num(r.range(0.01, 0.2)), num(r.range(0, 1)), num(r.range(-3, 3)), col(r.next() < 0.3));
    } else {
      const sc = { S: fns.buildSupport(L), s_g: X.s_g, gravDir: X.gravDir, upAxis: up };
      const p0 = [r.signed() * 0.5, r.range(-0.05, 1.5), r.signed() * 0.5]; a.push(...p0);
      fns.tendrilMesh(buf, sc, p0, u3(), u3(), num(r.range(0.02, 0.4)), num(r.range(0, 4)), num(r.range(0.001, 0.01)), col(r.next() < 0.3), n3(), num(t % 4), num(r.range(0, 1)));
    }
    rec.push(4, J('bladeLenMax').v); J('bladeLenMax = null');
    const ap = W.vd_alloc(a.length * 8);
    new Float64Array(W.memory.buffer, ap, a.length).set(a);
    W.t_organ(kind, ap); W.vd_free(ap);
    const nm = `${kindNames[kind]} ${t}`;
    let good = cmpArr(nm + ' hooks', rec, out()) && cmpMesh(nm, buf);
    if (good && kind === 8) {
      const len = W.t_mesh_lo(pp), ptr = new Uint32Array(W.memory.buffer, pp, 1)[0];
      if (!buf.lo !== (len < 0)) { fails++; good = false; console.log(`FAIL ${nm} lo presence`); }
      else if (buf.lo) good = cmpArr(nm + ' lo', buf.lo, new Float64Array(W.memory.buffer, ptr, len));
    }
    kindOk[kind] = kindOk[kind] && good; kindN[kind] += buf.count;
  }
  kindNames.forEach((k, i) => { if (kindOk[i]) console.log(`ok   ${k} (200 organs, ${kindN[i]} vertices)`); });

  // organ sets from real plants (the presets that have them), each at several ages
  const { setPresets } = await import('./organ-presets.mjs');
  const kindCode = { blade: 0, frond: 1, linear: 2, tendril: 3 };
  const packSet = (os) => {
    const a = [], num = (v) => a.push(v === undefined || v === null ? NaN : +v), v3 = (v) => { for (let k = 0; k < 3; k++) num(v ? v[k] : NaN); };
    const flag = (c) => { a.push(c ? 1 : 0); return c; }, col = (c) => { if (!c) { a.push(0); return; } a.push(c.length, ...c); };
    const vec = (v) => a.push(v.length, ...v);
    num(kindCode[os.kind]); num(os.years); num(os.x); flag(os.gpu); flag(os.axis); num(os.rows || 0); num(os.cols || 0);
    num(os.coilK || 0); num(os.coilRows || 0);
    const d = os.derived || {};
    num(d.peakPow ?? 1); num(d.vFoldRad ?? 0); col(d.varCol); col(d.abaxCol); col(d.stipeCol);
    const sc = os.scene || {};
    num(sc.s_g ?? 1); v3(sc.gravDir || [0, -1, 0]); v3(sc.upAxis || [0, 1, 0]); num(sc.waterY ?? 0); num(sc.floor ?? 0);
    flag(sc.S);
    if (flag(os.anchor)) {
      const an = os.anchor; num(an.t.length);
      for (let i = 0; i < an.t.length; i++) { num(an.t[i]); v3(an.pos[i]); v3(an.dir[i]); v3(an.normal[i]); v3(an.wind[i]); num(an.radius[i]); num(an.ao[i]); }
      num(an.r); num(an.upTo);
    }
    if (flag(os.light)) {
      const L = os.light; num(L.ext); num(L.res); num(L.k); v3(L.dir); num(L.sky.length); for (const sd of L.sky) v3(sd);
      num(L.skyF); num(L.end);
      const snaps = [], idx = (arr) => { let i = snaps.indexOf(arr); if (i < 0) { i = snaps.length; snaps.push(arr); } return i; };
      const ivs = L.iv.map(q => [q.t0, q.t1, idx(q.a), idx(q.b)]), last = idx(L.last);
      num(snaps.length); num(L.last.length); for (const sn of snaps) for (const c of sn) a.push(c);
      num(last); num(ivs.length); for (const q of ivs) a.push(...q);
    }
    if (flag(os.lightK)) vec(os.lightK);
    if (os.kind === 'linear') {
      const m = os.mesh; num(m.count);
      for (const k of ['pos', 'norm', 'uv', 'col', 'wind', 'order', 'ao']) for (const v of m[k]) a.push(v);
      vec(m.idx); num(m.colK ? m.colK.length : 0); for (const c of m.colK || []) for (const v of c) a.push(v);
      for (const v of os.rate) a.push(v);
    }
    const organs = os.organs || [];
    num(organs.length);
    for (const o of organs) {
      const b = o.base || [[0, 0, 0], [0, 0, 0]];
      v3(b[0]); v3(b[1]); v3(o.dir || [0, 0, 0]); v3(o.side || [0, 0, 0]); num(o.len[0]); num(o.len[1]);
      num(o.aspect); num(o.arch); num(o.camber); num(o.ruffle); num(o.pet); v3(o.wind); num(o.ord); num(o.tint);
      col(o.col); num(o.light); num(o.phase);
      if (flag(o.tl)) for (let k = 0; k < 4; k++) num(o.tl[k]);
      if (flag(o.draws)) vec(o.draws);
      if (flag(o.crown)) { num(o.crown.az); num(o.crown.pitch); }
      if (flag(o.sheath)) { num(o.sheath.sl[0]); num(o.sheath.sl[1]); num(o.sheath.f); col(o.sheath.col); }
      if (flag(o.life)) { num(o.life[0]); num(o.life[1]); }
      v3(o.rv || [0, 0, 0]);
      if (flag(o.rk)) vec(o.rk);
      if (flag(o.lk)) vec(o.lk);
      if (flag(o.bend)) vec(o.bend);
      num(o.furl || 0); num(o.wilt || 0); num(o.ageF || 0);
      v3(o.pos || [0, 0, 0]); v3(o.rad || [0, 0, 0]); num(o.coils); num(o.r); num(o.ao);
    }
    return a;
  };
  const evalOrgan = J('evalOrgan'), evalOrganSet = J('evalOrganSet'), organSetBounds = J('organSetBounds'), organLight = J('organLight'),
    crownTip = J('crownTip'), crownTrunk = J('crownTrunk'), MeshBufJ = J('MeshBuf');
  let setOk = true, setN = 0, setV = 0;
  for (const pname of setPresets) {
    const cfg = { ...VC.DEFAULTS, ...VC.paramsToFlat(VC.mergeParams(VC.DEFAULT_PARAMS, VC.PRESET_PARAMS[pname])) };
    const res = VC.generatePlant(cfg);
    for (const [si, os] of (res.organSets || []).entries()) {
      decode(os.kind === 'tendril' ? cfg : { ...VC.DEFAULTS, ...os.blade });
      const a = packSet(os), ap = W.vd_alloc(a.length * 8);
      new Float64Array(W.memory.buffer, ap, a.length).set(a);
      W.t_set_load(ap); W.vd_free(ap);
      const xr = new PRNG(hash32(si, pname.length));
      const xs = [os.x, 0.08, 1, ...Array.from({ length: 5 }, () => xr.range(0.08, 1))];
      for (const x of xs) {
        const nm = `${pname} set ${si} (${os.kind}) x=${x.toFixed(4)}`;
        const m = new MeshBufJ(); evalOrganSet(os, x, m); W.t_set_eval(0, x);
        let good = cmpMesh(nm, m);
        if (good && m.lo) {
          const len = W.t_mesh_lo(pp), ptr = new Uint32Array(W.memory.buffer, pp, 1)[0];
          good = cmpArr(nm + ' lo', m.lo, new Float64Array(W.memory.buffer, ptr, len));
        }
        setV += m.count;
        if (os.organs && os.kind !== 'tendril') {
          const m1 = new MeshBufJ(), rec = [];
          const hooks = { onPinna: (p, s, k, q) => rec.push(2, p, s, k, q), onBlade: (ph, r, c) => rec.push(1, ph, r, c) };
          for (const o of os.organs) evalOrgan(os, o, x, m1, hooks, 0);
          W.t_set_eval(1, x);
          good = good && cmpMesh(nm + ' evalOrgan', m1) && cmpArr(nm + ' hooks', rec, out());
          W.t_set_eval(3, x);
          good = good && cmpArr(nm + ' organLight', os.organs.map(o => organLight(os, o, x)), out());
        }
        const lo = [1e9, 1e9, 1e9], hi = [-1e9, -1e9, -1e9];
        organSetBounds(os, x, lo, hi); W.t_set_eval(2, x);
        good = good && cmpArr(nm + ' bounds', [...lo, ...hi], out());
        if (os.anchor) {
          const tp = crownTip(os.anchor, x), w = [...tp.pos, ...tp.dir, ...tp.normal, ...tp.wind];
          for (const n of crownTrunk(os.anchor, x)) w.push(...n.pos, ...n.dir, n.radius, n.ao);
          W.t_set_eval(4, x);
          good = good && cmpArr(nm + ' crownTip', w, out());
        }
        setOk = setOk && good;
        if (!good) break;
      }
      setN++;
    }
  }
  if (setOk) console.log(`ok   organ sets (${setN} sets of ${setPresets.length} presets, 8 ages each, ${setV} vertices)`);
}

console.log(fails ? `${fails} mismatches in ${checks} checks` : `all ${checks} checks match bit for bit`);
process.exit(fails ? 1 : 0);

// Checks the C++ core (build/verdant-test.wasm) against the JavaScript core, bit for bit.
//   cpp/build.sh && node cpp/test/parity.mjs
// Each check runs the same inputs through both and compares the doubles' bits.
import fs from 'node:fs';
import vm from 'node:vm';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const wasm = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(path.join(here, '..', 'build', 'verdant-test.wasm'))), {});
const W = wasm.exports;

// The JavaScript core, loaded as a script so its top-level names (PRNG, hash32, ...) are reachable.
const ctx = vm.createContext({ console, Math });
vm.runInContext(fs.readFileSync(path.join(root, 'src', 'verdant-core.js'), 'utf8'), ctx, { filename: 'verdant-core.js' });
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

console.log(fails ? `${fails} mismatches in ${checks} checks` : `all ${checks} checks match bit for bit`);
process.exit(fails ? 1 : 0);

// A recorded organ set's form as the module hands it out (its bytes) and evaluates it back
// (src/verdant-wasm.js form) against the JavaScript's form object and evaluator: the mesh
// at several ages (evalOrganSet), and what the page draws by shader: leaves on axes (the
// BladeOrganSet and its rows at x: organBase, organLight) and crown fronds (the
// FrondOrganSets by layout and their rows at x: crownPlace, organLight). Also the
// materials (plantMaterials). Bit for bit.
//   cpp/build.sh && node cpp/test/form-parity.mjs [preset ...]
import fs from 'node:fs';
import vm from 'node:vm';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const ctx = vm.createContext({ console, Math, performance: { now: () => 0 }, WebAssembly, TextEncoder, Date });
for (const f of ['src/verdant-core.js', 'src/verdant-params.js', 'src/verdant-presets.js', 'src/verdant-output.js', 'cpp/js/params-pack.js', 'src/verdant-wasm.js'])
  vm.runInContext(fs.readFileSync(path.join(root, f), 'utf8'), ctx, { filename: f });
const J = (e) => vm.runInContext(e, ctx);
const VC = J('VerdantCore'), VO = J('VerdantOutput'), VP = J('VerdantParams');
const gen = J('VerdantWasm').loadSync(fs.readFileSync(path.join(here, '..', 'build', 'verdant-core.wasm')));

const bits = new Float64Array(1), bitsU = new BigUint64Array(bits.buffer);
const sameNum = (a, b) => { if (Number.isNaN(a) && Number.isNaN(b)) return true; bits[0] = a; const x = bitsU[0]; bits[0] = b; return x === bitsU[0]; };
const tag = (v) => Object.prototype.toString.call(v);
function diff(a, b, at) {
  if (typeof a === 'number' && typeof b === 'number') return sameNum(a, b) ? null : `${at}: ${a} / ${b}`;
  if (typeof a !== typeof b || (a === null) !== (b === null)) return `${at}: ${tag(a)} / ${tag(b)}`;
  if (a === null || typeof a !== 'object') return a === b ? null : `${at}: ${a} / ${b}`;
  if (ArrayBuffer.isView(a) || ArrayBuffer.isView(b)) {
    if (tag(a) !== tag(b)) return `${at}: ${tag(a)} / ${tag(b)}`;
    if (a.length !== b.length) return `${at}: length ${a.length} / ${b.length}`;
    const x = new Uint8Array(a.buffer, a.byteOffset, a.byteLength), y = new Uint8Array(b.buffer, b.byteOffset, b.byteLength);
    for (let i = 0; i < x.length; i++) if (x[i] !== y[i]) { const e = Math.floor(i / a.BYTES_PER_ELEMENT); return `${at}[${e}]: ${a[e]} / ${b[e]}`; }
    return null;
  }
  if (Array.isArray(a)) {
    if (!Array.isArray(b) || a.length !== b.length) return `${at}: array length`;
    for (let i = 0; i < a.length; i++) { const d = diff(a[i], b[i], `${at}[${i}]`); if (d) return d; }
    return null;
  }
  const ka = Object.keys(a).filter((k) => a[k] !== undefined), kb = Object.keys(b).filter((k) => b[k] !== undefined);
  if (ka.join() !== kb.join()) return `${at}: keys js [${ka}] wasm [${kb}]`;
  for (const k of ka) { const d = diff(a[k], b[k], `${at}.${k}`); if (d) return d; }
  return null;
}

// the page's shader paths over the JavaScript form (page/viewer.js before the module did them)
function jsAxis(f) {
  if (f.kind !== 'blade' || !f.axis || f.gpu === false || f.anchor || !f.organs.length) return null;
  if (f.organs.some(o => o.bend || o.draws || o.wilt || o.furl || o.sheath)) return null;
  return VO.packBlade(f, f.organs, new Set());
}
function jsAxisPlace(f, full, x) {
  const t = x * f.years, B = new Float32Array(full.length);
  let m = 0;
  f.organs.forEach((o, i) => {
    if (o.life && !(o.life[0] <= t && t < o.life[1])) return;
    const b = m * 44;
    B.set(full.subarray(i * 44, i * 44 + 44), b);
    if (o.rk) { B.set(VC.organBase(f, o, x), b); B.fill(0, b + 3, b + 6); }
    B[b + 23] = VC.organLight(f, o, x);
    m++;
  });
  return B.subarray(0, m * 44);
}
function jsCrown(f) {
  if (f.kind !== 'frond' || !f.anchor || !f.organs.length) return null;
  if (f.organs.some(o => o.wilt || o.furl || o.sheath || o.life || o.rk || o.lk)) return null;
  const groups = new Map();
  for (const o of f.organs) {
    const k = JSON.stringify(o.layout) + '|' + o.draws.length;
    if (!groups.has(k)) groups.set(k, []);
    groups.get(k).push(o);
  }
  return [...groups.values()].map(g => ({ g, set: VO.packFrond(f, g, g[0].layout, new Set()) }));
}
function jsCrownPlace(f, g, set, x) {
  const r = new Float32Array(g.length * 20);
  for (let i = 0; i < g.length; i++) r.set(set.organs.subarray(i * 40, i * 40 + 20), i * 20);
  g.forEach((o, i) => {
    const cp = VC.crownPlace(f, o, x), b = i * 20;
    r.set(cp.base, b); r.fill(0, b + 3, b + 6); r.set(cp.dir, b + 6); r.set(cp.side, b + 9);
    r.set(cp.wind, b + 16); r[b + 19] = VC.organLight(f, o, x);
  });
  return r;
}

const XS = [0.08, 0.2, 0.35, 0.5, 0.65, 0.8, 0.93, 1];
const names = process.argv.slice(2).length ? process.argv.slice(2) : Object.keys(VP.PRESET_PARAMS);
let fails = 0;
for (const name of names) {
  const flat = () => ({ ...VP.DEFAULTS, ...VP.paramsToFlat(VP.mergeParams(VP.DEFAULT_PARAMS, VP.PRESET_PARAMS[name])) });
  let d = diff(VC.plantMaterials(flat()), gen.materials(flat()), '.materials');
  const want = VO.packPlant(VC, VC.generatePlant(flat()), {}, new Set(), flat()).plant.organSets.filter(s => s.kind === 'recorded');
  const got = gen.generate(flat(), new Set()).plant.organSets.filter(s => s.kind === 'recorded');
  if (!d && want.length !== got.length) d = ` recorded sets: js ${want.length} wasm ${got.length}`;
  let verts = 0, axes = 0, crowns = 0;
  for (let i = 0; !d && i < want.length; i++) {
    const f = want[i].form, h = gen.form(got[i].form), at = `.organSets[${i}]`;
    if (!h) { d = `${at}: form not loaded`; break; }
    if (want[i].years !== got[i].years) d = `${at}.years`;
    for (const x of XS) {
      if (d) break;
      const b = VC.newMesh();
      VC.evalOrganSet(f, x, b);
      const s = VO.stream(b);
      d = diff(s, h.evaluate(x), `${at} eval(${x})`);
      verts += s.position.length / 3;
    }
    const ja = jsAxis(f), wa = h.axis();
    if (!d) d = diff(ja, wa, `${at} axis`);
    if (!d && ja) {
      axes++;
      for (const x of XS) if (!d) d = diff(jsAxisPlace(f, ja.organs, x), h.axisPlace(x).slice(), `${at} axisPlace(${x})`);
    }
    const jc = jsCrown(f), wc = h.crown();
    if (!d) d = diff(jc && jc.map(e => e.set), wc, `${at} crown`);
    if (!d && jc) {
      crowns++;
      jc.forEach(({ g, set }, k) => { for (const x of XS) if (!d) d = diff(jsCrownPlace(f, g, set, x), h.crownPlace(k, x, g.length).slice(), `${at} crownPlace(${k}, ${x})`); });
    }
    h.free();
  }
  if (!d) console.log(`ok   ${name} (${want.length} recorded sets, ${axes} on axes, ${crowns} crowns, ${verts} vertices over ${XS.length} ages)`);
  else { fails++; console.log(`FAIL ${name}${d}`); }
}
process.exit(fails ? 1 : 0);

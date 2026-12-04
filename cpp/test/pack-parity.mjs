// The C++ core's output (src/verdant-wasm.js over cpp/build/verdant-core.wasm) against the
// JavaScript's (VerdantOutput.packPlant over VerdantCore.generatePlant), value for value:
// typed arrays byte for byte, numbers bit for bit, objects' keys and their order. Left
// out: stats.ms (the build's time). Also: the passes it reports (onPass) as the
// JavaScript's, and a twig-cluster pool it hands out (onClusterPool) taken by a fresh
// module (adoptPool) grows the same plant there without baking it again.
//   cpp/build.sh && node cpp/test/pack-parity.mjs [preset[:key=value...] ...]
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
const bytes = fs.readFileSync(path.join(here, '..', 'build', 'verdant-core.wasm'));
const gen = J('VerdantWasm').loadSync(bytes);

const bits = new Float64Array(1), bitsU = new BigUint64Array(bits.buffer);
const sameNum = (a, b) => { if (Number.isNaN(a) && Number.isNaN(b)) return true; bits[0] = a; const x = bitsU[0]; bits[0] = b; return x === bitsU[0]; };
const tag = (v) => Object.prototype.toString.call(v);
/** the first difference's path and values, or null */
function diff(a, b, at, skip) {
  if (typeof a === 'number' && typeof b === 'number') return sameNum(a, b) ? null : `${at}: ${a} / ${b}`;
  if (typeof a !== typeof b || (a === null) !== (b === null)) return `${at}: ${tag(a)} ${String(a).slice(0, 40)} / ${tag(b)} ${String(b).slice(0, 40)}`;
  if (a === null || typeof a !== 'object') return a === b ? null : `${at}: ${a} / ${b}`;
  if (ArrayBuffer.isView(a) || ArrayBuffer.isView(b)) {
    if (tag(a) !== tag(b)) return `${at}: ${tag(a)} / ${tag(b)}`;
    if (a.length !== b.length) return `${at}: length ${a.length} / ${b.length}`;
    const x = new Uint8Array(a.buffer, a.byteOffset, a.byteLength), y = new Uint8Array(b.buffer, b.byteOffset, b.byteLength);
    for (let i = 0; i < x.length; i++) if (x[i] !== y[i]) {
      const e = Math.floor(i / a.BYTES_PER_ELEMENT);
      return `${at}[${e}] (byte ${i}): ${a[e]} / ${b[e]}`;
    }
    return null;
  }
  if (Array.isArray(a) !== Array.isArray(b)) return `${at}: array / not`;
  if (Array.isArray(a)) {
    for (let i = 0; i < Math.min(a.length, b.length); i++) { const d = diff(a[i], b[i], `${at}[${i}]`, skip); if (d) return d; }
    return a.length === b.length ? null : `${at}: length ${a.length} / ${b.length}`;
  }
  const ka = Object.keys(a).filter((k) => a[k] !== undefined && !skip(at, k)), kb = Object.keys(b).filter((k) => b[k] !== undefined && !skip(at, k));
  const missing = ka.filter((k) => !(k in b) || b[k] === undefined), extra = kb.filter((k) => !(k in a) || a[k] === undefined);
  if (missing.length || extra.length) return `${at}: keys only in js [${missing}] only in c++ [${extra}]`;
  for (const k of ka) { const d = diff(a[k], b[k], `${at}.${k}`, skip); if (d) return d; }
  if (ka.join() !== kb.join()) return `${at}: key order js [${ka}] c++ [${kb}]`;
  return null;
}
// (a recorded set's form: the JavaScript's object, the module's bytes: test/form-parity.mjs)
const skip = (at, k) => (at === '.plant.stats' && k === 'ms') || (k === 'form' && at.startsWith('.plant.organSets['));

const args = process.argv.slice(2);
const names = args.length ? args : Object.keys(VP.PRESET_PARAMS);
let fails = 0;
for (const name of names) {
  const [base, ...over] = name.split(':');
  const flat = () => {
    const cfg = { ...VP.DEFAULTS, ...VP.paramsToFlat(VP.mergeParams(VP.DEFAULT_PARAMS, VP.PRESET_PARAMS[base])) };
    for (const kv of over) { const [k, v] = kv.split('='); cfg[k] = v !== '' && !isNaN(+v) ? +v : v; }
    return cfg;
  };
  const t0 = performance.now();
  const jsPasses = [], wPasses = [], pools = [];
  const want = VO.packPlant(VC, VC.generatePlant(flat(), { onPass: (n, f) => jsPasses.push(n + ' ' + f) }), {}, new Set(), flat());
  const t1 = performance.now();
  const got = gen.generate(flat(), new Set(), { onPass: (n, f) => wPasses.push(n + ' ' + f), onClusterPool: (k, b) => pools.push([k, b]) });
  const t2 = performance.now();
  const strip = (r) => ({ plant: r.plant, templates: r.templates });
  let d = diff(strip(want), strip(got), '', skip);
  if (!d && jsPasses.join() !== wPasses.join()) d = ` passes: js [${jsPasses}] wasm [${wPasses}]`;
  let poolNote = '';
  if (!d && pools.length) {
    const fresh = J('VerdantWasm').loadSync(bytes), passes = [];
    if (!fresh.adoptPool(pools[0][0], pools[0][1])) d = ' pool not adopted';
    else {
      const again = fresh.generate(flat(), new Set(), { onPass: (n) => passes.push(n) });
      d = diff(strip(want), strip(again), '', skip) || (passes.includes('cluster pool') ? ' adopted pool baked again' : null);
      poolNote = `, pool ${(pools[0][1].byteLength / 1048576).toFixed(1)} MB adopted`;
    }
  }
  const time = `js ${(t1 - t0).toFixed(0)} ms, wasm ${(t2 - t1).toFixed(0)} ms`;
  if (!d) console.log(`ok   ${name} (${got.templates.length} templates, ${got.plant.instanceSets.length} instance sets, ${got.plant.organSets.length} organ sets, ${wPasses.length} passes${poolNote}; ${time})`);
  else { fails++; console.log(`FAIL ${name}${d}`); }
}
process.exit(fails ? 1 : 0);

// Every preset's output against the hashes recorded in golden.json: the plant and its
// templates (all but stats.ms), each recorded organ set's form evaluated at several ages
// (and its leaves on axes and crown fronds placed), the materials; and a twig-cluster
// pool handed out (onClusterPool) grows the same plant in a fresh module (adoptPool)
// without baking it again. The hashes were first recorded when the C++ core matched the
// JavaScript core it replaced bit for bit (cpp/test/pack-parity.mjs and form-parity.mjs,
// in the history before src/verdant-core.js was removed).
//   (cpp/: cmake --preset wasm && cmake --build --preset wasm) node cpp/test/golden.mjs [preset ...]
//   node cpp/test/golden.mjs --write [preset ...]   record the hashes of a deliberate change
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const require = createRequire(import.meta.url);
const { load } = require('../../tools/verdant-node.js');
const V = load(null);
const goldenPath = path.join(here, 'golden.json');

/** a value's bytes, in a canonical walk, into a hash */
function feed(h, v) {
  if (v === undefined) return;
  if (v === null) { h.update('n'); return; }
  if (typeof v === 'number') { const b = Buffer.alloc(9); b[0] = 0x64; b.writeDoubleLE(v, 1); h.update(b); return; }
  if (typeof v === 'string') { h.update('s' + v.length + ':' + v); return; }
  if (typeof v === 'boolean') { h.update(v ? 't' : 'f'); return; }
  if (ArrayBuffer.isView(v)) { h.update(Object.prototype.toString.call(v) + v.length); h.update(new Uint8Array(v.buffer, v.byteOffset, v.byteLength)); return; }
  if (Array.isArray(v)) { h.update('[' + v.length); for (const x of v) feed(h, x); h.update(']'); return; }
  const keys = Object.keys(v).filter((k) => v[k] !== undefined);
  h.update('{' + keys.length);
  for (const k of keys) { h.update(k + '='); feed(h, v[k]); }
  h.update('}');
}
const hash = (v) => { const h = crypto.createHash('sha256'); feed(h, v); return h.digest('hex').slice(0, 32); };
const withoutMs = (plant) => ({ ...plant, stats: { ...plant.stats, ms: undefined } });

const XS = [0.08, 0.2, 0.35, 0.5, 0.65, 0.8, 0.93, 1];
function forms(plant) {
  const out = [];
  for (const os of plant.organSets) {
    if (os.kind !== 'recorded') continue;
    const h = V.core.form(os.form);
    if (!h) throw new Error('a recorded set\'s form not read back');
    const e = { evaluate: XS.map((x) => h.evaluate(x)) };
    const axis = h.axis();
    if (axis) e.axis = { set: axis, rows: XS.map((x) => h.axisPlace(x).slice()) };
    const crown = h.crown();
    if (crown) e.crown = crown.map((set, g) => ({ set, rows: XS.map((x) => h.crownPlace(g, x, set.organCount).slice()) }));
    h.free();
    out.push(e);
  }
  return out;
}

const args = process.argv.slice(2), write = args.includes('--write');
const names = args.filter((a) => a !== '--write');
const golden = fs.existsSync(goldenPath) ? JSON.parse(fs.readFileSync(goldenPath, 'utf8')) : {};
let fails = 0;
for (const name of names.length ? names : V.presets) {
  const t0 = performance.now(), pools = [];
  const { plant, templates } = V.build(V.flat(name), { onClusterPool: (k, b) => pools.push([k, b]) });
  const got = {
    output: hash({ plant: withoutMs(plant), templates: [...templates.values()] }),
    forms: hash(forms(plant)),
    materials: hash(V.core.materials(V.flat(name)))
  };
  const ms = performance.now() - t0;
  let d = null;
  if (pools.length) {
    // (a fresh module: the pool adopted, the plant again, the same, and no pool baked)
    const fresh = load(null), passes = [];
    if (!fresh.core.adoptPool(pools[0][0], pools[0][1])) d = 'pool not adopted';
    else {
      const again = fresh.build(fresh.flat(name), { onPass: (p) => passes.push(p) });
      if (hash({ plant: withoutMs(again.plant), templates: [...again.templates.values()] }) !== got.output) d = 'the adopted pool grows another plant';
      else if (passes.includes('cluster pool')) d = 'the adopted pool baked again';
    }
  }
  const want = golden[name];
  if (!d && !write) {
    if (!want) d = 'no recorded hashes (--write records them)';
    else for (const k of Object.keys(got)) if (got[k] !== want[k]) { d = k + ' differs'; break; }
  }
  const note = `${plant.instanceSets.length} instance sets, ${plant.organSets.length} organ sets${pools.length ? ', pool adopted' : ''}; ${ms.toFixed(0)} ms`;
  if (d) { fails++; console.log(`FAIL ${name}: ${d} (${note})`); }
  else console.log(`${write ? 'wrote' : 'ok  '} ${name} (${note})`);
  if (write && !d) golden[name] = got;
}
if (write) {
  const sorted = Object.fromEntries(Object.keys(golden).sort().map((k) => [k, golden[k]]));
  fs.writeFileSync(goldenPath, JSON.stringify(sorted, null, 1) + '\n');
}
process.exit(fails ? 1 : 0);

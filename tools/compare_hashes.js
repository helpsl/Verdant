// node compare_hashes.js old.html new.html [preset ...]: every preset (the OLD page's
// values) built by both pages' core modules (tools/verdant-node.js) and its output hashed:
// meshes, tubes, instance sets, templates, the materials, each recorded organ set by its
// meshes at a few ages (its form's bytes hold every parameter); not the plant's key (it
// names the build) nor the build's time. The new page gets the new defaults under the
// old values (a parameter added since). Prints the presets that differ, or IDENTICAL. A
// new parameter that is off by default must leave every preset IDENTICAL.
// Keep the old page as one file before changing anything (node tools/build_page.js
// old.html): index.html loads src/ and the module beside it.
'use strict';
const crypto = require('crypto');
const { load } = require('./verdant-node.js');

const [oldPage, newPage, ...only] = process.argv.slice(2);
if (!oldPage || !newPage) { console.error('node compare_hashes.js old.html new.html [preset ...]'); process.exit(2); }
const A = load(oldPage), B = load(newPage);

const feed = (H, v) => {
  if (v == null) { H.update('n'); return; }
  if (ArrayBuffer.isView(v)) { H.update(Object.prototype.toString.call(v)); H.update(new Uint8Array(v.buffer, v.byteOffset, v.byteLength)); return; }
  if (typeof v !== 'object') { H.update(typeof v + String(v)); return; }
  if (Array.isArray(v)) { H.update('[' + v.length); for (const x of v) feed(H, x); return; }
  for (const k of Object.keys(v)) { H.update(k); feed(H, v[k]); }
};
function hash(V, flat) {
  const { plant, templates } = V.build(flat);
  const evals = (os) => {
    if (os.kind !== 'recorded') return os;
    const h = V.core.form(os.form), e = [0.25, 0.5, 1].map((x) => h.evaluate(x));
    h.free();
    return e;
  };
  const H = crypto.createHash('sha1');
  feed(H, { ...plant, key: null, stats: { ...plant.stats, ms: 0 }, organSets: plant.organSets.map(evals) });
  for (const id of [...templates.keys()].sort()) feed(H, templates.get(id));
  return H.digest('hex');
}

let differ = 0;
const names = only.length ? only : A.presets;
for (const name of names) {
  const fa = A.flat(name), fb = { ...B.params.DEFAULTS, ...fa };
  let ha, hb;
  try { ha = hash(A, fa); } catch (e) { ha = 'THROWS ' + e.message; }
  try { hb = hash(B, fb); } catch (e) { hb = 'THROWS ' + e.message; }
  if (ha !== hb) { differ++; console.log('differs:', name, ha.startsWith('THROWS') || hb.startsWith('THROWS') ? '(' + (ha.startsWith('THROWS') ? 'old ' + ha : 'new ' + hb) + ')' : ''); }
}
console.log(names.length + ' presets');
if (!differ) console.log('IDENTICAL');
process.exit(differ ? 1 : 0);

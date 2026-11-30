// node params_roundtrip.js old.html [new.html]: every preset grows from the same values
// through the parameter structs as from the old page's flat preset. For each preset:
// old: {...DEFAULTS, ...PRESETS[p]} of old.html (flat); new: new.html's PRESET_PARAMS[p]
// merged onto DEFAULT_PARAMS and turned flat (paramsToFlat), as the worker does. Equal
// when every flat value the generator reads for the whole plant matches and every order's
// settings (orderSettings, k = 0 .. orders + 1) match, key by key (null is not missing).
// Much faster than hashing and complete: generatePlant reads nothing else.
const fs = require('fs'), path = require('path');
const load = (html) => {
  const page = fs.readFileSync(html, 'utf8');
  const block = (id) => page.includes('<script id="' + id + '">') ? page.split('<script id="' + id + '">')[1].split('</script>')[0] : '';
  const src = page.includes('<script id="verdant-core">') ? block('verdant-core') + '\n;\n' + block('verdant-params') + '\n;\n' + block('verdant-presets')
    : page.split('<script>')[1].split('</script>')[0].split('// 5. PURE WEBGL2 RENDERER')[0];
  const g = {};
  new Function('globalThis', 'performance', src + '\n;globalThis.DEFAULTS = DEFAULTS; globalThis.PRESETS = PRESETS;')(g, { now: () => 0 });
  return { ...(g.VerdantCore || {}), DEFAULTS: g.DEFAULTS, PRESETS: g.PRESETS, source: src };
};
const [oldHtml, newHtml] = [process.argv[2], process.argv[3] || path.join(__dirname, '..', 'index.html')];
const A = load(oldHtml), B = load(newHtml);
if (!B.paramsToFlat) { console.error(newHtml + ' has no parameter structs'); process.exit(2); }
// keys the generator reads off the flat parameters (cfg.key), for the whole plant
const plantRead = new Set([...B.source.matchAll(/\bcfg\.(\w+)/g)].map((m) => m[1]));
const canon = (v) => JSON.stringify(v, (k, x) => (x === undefined ? '__undefined__' : x));
const PAGE = ['camDist', 'camTargetY', 'debugMode', 'showCollider'];
// parameters the old page doesn't have: fine while they hold the new page's default
// (new behaviour is off by default)
const added = (k, v) => !(k in A.DEFAULTS) && k in B.DEFAULTS && canon(v) === canon(B.DEFAULTS[k]);
// besides the presets, cases no preset has (through flatToParams): perOrder[0] setting a
// lateral rule's key alone, with a later order, a lateral's own; nulls; a deep order
const CASES = {
  'case:perOrder0-gravTrop': { perOrder: [{ gravTrop: -0.5 }] },
  'case:perOrder0+1': { perOrder: [{ gravTrop: -0.5 }, { insertionAngle: 30 }] },
  'case:perOrder1-gravTrop': { perOrder: [null, { gravTrop: 0.2 }] },
  'case:perOrder3': { orders: 4, perOrder: [null, null, null, { gravTrop: -0.8, bearsLeaves: false, phyllo: 'decussate' }] },
  'case:flat-nulls': { gravTrop: -0.9, petalLength: null, labellumColor: null, bearsLeaves: true },
};
const presetNames = [...Object.keys(A.PRESETS), ...Object.keys(CASES)];
let bad = 0;
for (const name of presetNames) {
  const isCase = name in CASES;
  const fa = { ...A.DEFAULTS, ...(isCase ? CASES[name] : A.PRESETS[name]) };
  const sp = isCase ? B.flatToParams(CASES[name]) : B.PRESET_PARAMS[name];
  if (!sp) { console.log(name.padEnd(10), 'MISSING in new presets'); bad++; continue; }
  let fb;
  try { fb = { ...B.DEFAULTS, ...B.paramsToFlat(B.mergeParams(B.DEFAULT_PARAMS, sp)) }; }
  catch (e) { console.log(name.padEnd(10), 'THROWS', e.message); bad++; continue; }
  const diffs = [];
  for (const k of new Set([...Object.keys(fa), ...Object.keys(fb)])) {
    if (PAGE.includes(k) || k === 'perOrder') continue;
    if (canon(fa[k]) !== canon(fb[k]) && plantRead.has(k) && !(fa[k] === undefined && added(k, fb[k]))) diffs.push('flat ' + k + ': ' + canon(fa[k]) + ' -> ' + canon(fb[k]));
  }
  const n = Math.max(1, Math.round(fa.orders)) + 2;
  for (let k = 0; k < n; k++) {
    // (the new page's orderSettings for both: a pure function of the flat values, the
    // same rules the old page's generator applied inline)
    const ca = B.orderSettings(fa, k), cb = B.orderSettings(fb, k);
    for (const key of new Set([...Object.keys(ca), ...Object.keys(cb)])) {
      if (key === 'perOrder' || PAGE.includes(key)) continue;
      if (canon(ca[key]) !== canon(cb[key]) && !(ca[key] === undefined && added(key, cb[key]))) diffs.push('order ' + k + ' ' + key + ': ' + canon(ca[key]) + ' -> ' + canon(cb[key]));
    }
  }
  if (diffs.length) { bad++; console.log(name.padEnd(10), diffs.length + ' differ: ' + diffs.slice(0, 6).join('; ')); }
}
console.log(bad ? bad + ' differ' : 'all ' + Object.keys(A.PRESETS).length + ' presets and ' + Object.keys(CASES).length + ' edge cases: the same values through the structs');
process.exitCode = bad ? 1 : 0;

// node ParamsCheck.js: checks the parameters against their types. The structs (what
// hosts send and the worker describes): DEFAULT_PARAMS complete against
// api/PlantParams.d.ts's VerdantPlantParams, every PRESET_PARAMS entry a VerdantPreset.
// The generator's flat form: DEFAULTS complete against src/VerdantFlatParams.d.ts, and
// every preset's flat form. Every key known, every value of its type (enum names,
// colours, numbers or null where auto is allowed). Writes a throwaway TypeScript file of
// the values (in the OS temp folder) and runs tsc on it. Run by typecheck.sh.
// And against their documented ranges: a field's "Range a .. b" holds DEFAULTS and every
// preset's value, each perOrder entry too; the two d.ts files state the same range and the
// same default, DEFAULTS' own; and a page control (page/Viewer.js) spans that range.
const fs = require('fs'), os = require('os'), path = require('path'), { execFileSync } = require('child_process');
const root = path.join(__dirname, '..');
for (const f of ['src/VerdantParams.js', 'cpp/build/generated/js/VerdantPresets.js']) require(path.join(root, f));
const { DEFAULTS, PRESETS, DEFAULT_PARAMS, PRESET_PARAMS, VIEW_ONLY: VIEW } = globalThis.VerdantParams;
const defaults = { ...DEFAULTS };
for (const k of VIEW) delete defaults[k];
// the converter's enum members (src/VerdantParams.js) are the d.ts unions
const dts = fs.readFileSync(path.join(root, 'api/PlantParams.d.ts'), 'utf8');
for (const [name, members] of Object.entries(globalThis.VerdantParams.PARAM_ENUMS)) {
  const m = new RegExp('export type ' + name + ' = ([^;]+);').exec(dts);
  const want = m ? [...m[1].matchAll(/'([^']+)'/g)].map((x) => x[1]) : [];
  if (want.join() !== members.join()) { console.error('src/VerdantParams.js ENUMS.' + name + ' differs from api/PlantParams.d.ts: ' + members.join(', ') + ' / ' + want.join(', ')); process.exitCode = 1; }
}

let rangeFaults = 0;
const rangeFault = (text) => { console.error(text); rangeFaults++; process.exitCode = 1; };
// a d.ts file's fields with their doc comments: { interface: { field: { doc, type } } }
function fieldDocs(file) {
  const interfaces = {};
  let fields = null, doc = '', inDoc = false;
  for (const line of fs.readFileSync(path.join(root, file), 'utf8').split(/\r?\n/)) {
    const opens = /^export interface (\w+) \{/.exec(line), field = /^  (\w+)\??: ([^;]+);/.exec(line), docStarts = /^\s*\/\*\*/.test(line);
    if (opens) { fields = interfaces[opens[1]] = {}; doc = ''; }
    else if (/^\}/.test(line)) fields = null;
    else if (!fields) continue;
    else if (inDoc || docStarts) {
      doc = (docStarts ? '' : doc + ' ') + line.replace(/^\s*(\/\*\*|\*(?!\/))\s?/, '').replace(/\s*\*\/\s*$/, '');
      inDoc = !line.includes('*/');
    } else if (field) { fields[field[1]] = { doc, type: field[2] }; doc = ''; }
  }
  return interfaces;
}
const apiDocs = fieldDocs('api/PlantParams.d.ts'), flatDocs = fieldDocs('src/VerdantFlatParams.d.ts').FlatParams;
// the doc of the struct field a flat key maps to
function apiDocOf(key) {
  let node = globalThis.VerdantParams.flatToParams({ [key]: DEFAULTS[key] }), fields = apiDocs.VerdantPlantParams, field = null;
  while (node !== null && typeof node === 'object' && !Array.isArray(node)) {
    const name = Object.keys(node)[0];
    if (name === 'orders') { node = node.orders[0]; fields = apiDocs.VerdantOrderParams; continue; }
    field = fields && fields[name];
    if (!field) return '';
    node = node[name]; fields = apiDocs[field.type.replace(' | null', '')];
  }
  return field ? field.doc : '';
}
const RANGE = /Range (-?\d+(?:\.\d+)?) \.\. (-?\d+(?:\.\d+)?)/, DEFAULT = /Default (null|-?\d+(?:\.\d+)?)/;
const CONTROL = /\{ type: 'range', k: '(\w+)', .*?\bmin: (-?\d+(?:\.\d+)?), max: (-?\d+(?:\.\d+)?),/g;
const rangeIn = (doc) => { const m = RANGE.exec(doc); return m ? [+m[1], +m[2]] : null; };
const controls = {};
for (const m of fs.readFileSync(path.join(root, 'page/Viewer.js'), 'utf8').matchAll(CONTROL)) controls[m[1]] = [+m[2], +m[3]];
const ROUNDING = 1e-9;
let rangeCount = 0, controlCount = 0;
for (const key of Object.keys(defaults)) {
  if (key === 'perOrder') continue;
  const values = [['DEFAULTS', DEFAULTS[key]]];
  for (const [name, preset] of Object.entries(PRESETS)) {
    values.push([name, preset[key]]);
    (preset.perOrder || []).forEach((order, k) => { if (order) values.push([name + ' perOrder[' + k + ']', order[key]]); });
  }
  const outside = (range) => values.filter(([, v]) => typeof v === 'number' && (v < range[0] - ROUNDING || v > range[1] + ROUNDING)).map(([who, v]) => who + ' ' + v).join(', ');
  const docs = [['api/PlantParams.d.ts', apiDocOf(key)], ['src/VerdantFlatParams.d.ts', flatDocs[key] ? flatDocs[key].doc : '']];
  const ranges = docs.map(([, doc]) => rangeIn(doc));
  docs.forEach(([file, doc], i) => {
    const stated = DEFAULT.exec(doc);
    if (stated && (stated[1] === 'null' ? null : +stated[1]) !== DEFAULTS[key]) rangeFault(key + ': ' + file + ' says Default ' + stated[1] + ', DEFAULTS has ' + DEFAULTS[key]);
    if (!ranges[i]) return;
    rangeCount++;
    if (outside(ranges[i])) rangeFault(key + ': outside ' + file + "'s Range " + ranges[i].join(' .. ') + ': ' + outside(ranges[i]));
  });
  if (ranges[0] && ranges[1] && ranges[0].join() !== ranges[1].join()) rangeFault(key + ': Range ' + ranges[0].join(' .. ') + ' in ' + docs[0][0] + ', ' + ranges[1].join(' .. ') + ' in ' + docs[1][0]);
  const control = controls[key], documented = ranges[0] || ranges[1];
  if (!control) continue;
  controlCount++;
  if (documented && documented.join() !== control.join()) rangeFault(key + ": page/Viewer.js's control spans " + control.join(' .. ') + ', its documented Range is ' + documented.join(' .. '));
  else if (outside(control)) rangeFault(key + ": outside page/Viewer.js's control (" + control.join(' .. ') + '): ' + outside(control));
}
if (!rangeFaults) console.log('ranges OK: the defaults and presets lie within the ' + rangeCount + ' documented ranges and the ' + controlCount + ' page controls, which agree');

const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'verdant-params-'));
const api = path.join(root, 'api/PlantParams').replace(/\\/g, '/');
const flat = path.join(root, 'src/VerdantFlatParams').replace(/\\/g, '/');
const J = (v) => JSON.stringify(v, null, 1);
const src = `import type { VerdantPlantParams, VerdantPreset } from '${api}';
import type { FlatParams, FlatPreset } from '${flat}';
export const defaults: VerdantPlantParams = ${J(DEFAULT_PARAMS)};
export const presets: { [name: string]: VerdantPreset } = ${J(PRESET_PARAMS)};
export const flatDefaults: FlatParams = ${J(defaults)};
export const flatPresets: { [name: string]: FlatPreset } = ${J(PRESETS)};
`;
fs.writeFileSync(path.join(dir, 'values.ts'), src);
const tsc = path.join(__dirname, 'node_modules/.bin/tsc');
try {
  execFileSync(tsc, ['--noEmit', '--strict', '--target', 'es2022', '--module', 'esnext', '--moduleResolution', 'bundler',
    '--types', '', '--lib', 'es2022', path.join(dir, 'values.ts')], { stdio: 'pipe' });
  console.log('parameters OK: the defaults and ' + Object.keys(PRESET_PARAMS).length + ' presets fit api/PlantParams.d.ts (and their flat form, '
    + Object.keys(defaults).length + ' keys, src/VerdantFlatParams.d.ts)');
} catch (e) {
  // map line numbers back to the key they belong to
  const lines = src.split('\n');
  const out = String(e.stdout || '') + String(e.stderr || '');
  for (const l of out.split('\n')) {
    const m = l.match(/values\.ts\((\d+),\d+\): (.*)/);
    if (!m) { if (l.trim()) console.error(l); continue; }
    let i = +m[1] - 1, preset = '';
    for (let j = i; j >= 0; j--) { const p = lines[j].match(/^ "(\w+)": \{/); if (p && !preset) preset = p[1]; const d = lines[j].match(/^export const (\w+)/); if (d) { preset = preset ? d[1] + '.' + preset : d[1]; break; } }
    console.error(preset + ': ' + lines[i].trim() + '  ' + m[2]);
  }
  process.exitCode = 1;
} finally {
  fs.rmSync(dir, { recursive: true, force: true });
}

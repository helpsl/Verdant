// node params_check.js: checks the parameters against their types. The structs (what
// hosts send and the worker describes): DEFAULT_PARAMS complete against
// api/plant-params.d.ts's VerdantPlantParams, every PRESET_PARAMS entry a VerdantPreset.
// The generator's flat form: DEFAULTS complete against src/verdant-core-params.d.ts, and
// every preset's flat form. Every key known, every value of its type (enum names,
// colours, numbers or null where auto is allowed). Writes a throwaway TypeScript file of
// the values (in the OS temp folder) and runs tsc on it. Run by typecheck.sh.
const fs = require('fs'), os = require('os'), path = require('path'), { execFileSync } = require('child_process');
const root = path.join(__dirname, '..');
for (const f of ['verdant-core.js', 'verdant-params.js', 'verdant-presets.js']) require(path.join(root, 'src', f));
const { DEFAULTS, PRESETS, DEFAULT_PARAMS, PRESET_PARAMS } = globalThis.VerdantCore;
// page state, not parameters of the plant
const VIEW = ['camDist', 'camTargetY', 'debugMode', 'showCollider'];
const defaults = { ...DEFAULTS };
for (const k of VIEW) delete defaults[k];
// the converter's enum members (src/verdant-params.js) are the d.ts unions
const dts = fs.readFileSync(path.join(root, 'api/plant-params.d.ts'), 'utf8');
for (const [name, members] of Object.entries(globalThis.VerdantCore.PARAM_ENUMS)) {
  const m = new RegExp('export type ' + name + ' = ([^;]+);').exec(dts);
  const want = m ? [...m[1].matchAll(/'([^']+)'/g)].map((x) => x[1]) : [];
  if (want.join() !== members.join()) { console.error('src/verdant-params.js ENUMS.' + name + ' differs from api/plant-params.d.ts: ' + members.join(', ') + ' / ' + want.join(', ')); process.exitCode = 1; }
}
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'verdant-params-'));
const api = path.join(root, 'api/plant-params').replace(/\\/g, '/');
const flat = path.join(root, 'src/verdant-core-params').replace(/\\/g, '/');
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
  console.log('parameters OK: the defaults and ' + Object.keys(PRESET_PARAMS).length + ' presets fit api/plant-params.d.ts (and their flat form, '
    + Object.keys(defaults).length + ' keys, src/verdant-core-params.d.ts)');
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

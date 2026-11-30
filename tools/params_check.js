// node params_check.js: checks that the generator's DEFAULTS and every PRESET fit the typed
// parameters (../api/plant-params.d.ts): every key known, every value of its type (enum
// values, colours, numbers or null where auto is allowed), and DEFAULTS complete. Writes a
// throwaway TypeScript file of the values (in the OS temp folder) and runs tsc on it.
// Run by typecheck.sh.
const fs = require('fs'), os = require('os'), path = require('path'), { execFileSync } = require('child_process');
const root = path.join(__dirname, '..');
require(path.join(root, 'src/verdant-core.js'));
const { DEFAULTS, PRESETS } = globalThis.VerdantCore;
// page state, not parameters of the plant
const VIEW = ['camDist', 'camTargetY', 'debugMode', 'showCollider'];
const defaults = { ...DEFAULTS };
for (const k of VIEW) delete defaults[k];
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'verdant-params-'));
const api = path.join(root, 'api/plant-params').replace(/\\/g, '/');
const src = `import type { PlantParams, Preset } from '${api}';
export const defaults: PlantParams = ${JSON.stringify(defaults, null, 1)};
export const presets: { [name: string]: Preset } = ${JSON.stringify(PRESETS, null, 1)};
`;
fs.writeFileSync(path.join(dir, 'values.ts'), src);
const tsc = path.join(__dirname, 'node_modules/.bin/tsc');
try {
  execFileSync(tsc, ['--noEmit', '--strict', '--target', 'es2022', '--module', 'esnext', '--moduleResolution', 'bundler',
    '--types', '', '--lib', 'es2022', path.join(dir, 'values.ts')], { stdio: 'pipe' });
  console.log('parameters OK: DEFAULTS (' + Object.keys(defaults).length + ' keys) and ' + Object.keys(PRESETS).length + ' presets fit api/plant-params.d.ts');
} catch (e) {
  // map line numbers back to the key they belong to
  const lines = src.split('\n');
  const out = String(e.stdout || '') + String(e.stderr || '');
  for (const l of out.split('\n')) {
    const m = l.match(/values\.ts\((\d+),\d+\): (.*)/);
    if (!m) { if (l.trim()) console.error(l); continue; }
    let i = +m[1] - 1, preset = '';
    for (let j = i; j >= 0; j--) { const p = lines[j].match(/^ "(\w+)": \{/); if (p) { preset = p[1]; break; } if (/^export const defaults/.test(lines[j])) { preset = 'DEFAULTS'; break; } }
    console.error(preset + ': ' + lines[i].trim() + '  ' + m[2]);
  }
  process.exitCode = 1;
} finally {
  fs.rmSync(dir, { recursive: true, force: true });
}

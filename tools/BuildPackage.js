// node tools/BuildPackage.js <out> <version> : the npm package, in <out>, for `npm pack`.
// Build the module first (in cpp/: cmake --preset wasm && cmake --build --preset wasm).
//
//   VerdantWorker.js     the worker with every script it loads inlined; the module beside it
//   VerdantClient.js     VerdantClient and VerdantCancelled, as globals
//   verdant-core.wasm
//   *.d.ts               the messages, the parameters and the shared constants
//   client.mjs, core.mjs  the worker's client and the generator on the page's own thread, as ES modules
//   params.mjs, output.mjs, mesh.mjs   for a page of controls and a viewer, as ES modules: the
//                        flat parameters and their mapping, the output's readers, the plant as
//                        triangles (each with its .d.ts)
//   presets.json         the example plants (presets/), keyed by struct path, in their order
'use strict';
const fs = require('fs'), path = require('path');

const PACKAGE_NAME = '@helpsl/verdant';
const root = path.join(__dirname, '..');
const [out, version] = process.argv.slice(2);
if (!out || !/^\d+\.\d+\.\d+(-[\w.]+)?$/.test(version || '')) {
  console.error('usage: node tools/BuildPackage.js <out> <version: 1.2.3>');
  process.exit(2);
}

const read = (file) => fs.readFileSync(path.join(root, file), 'utf8').replace(/\r\n/g, '\n');
// In the order the worker would import them; each defines the global the worker checks for.
const WORKER_SCRIPTS = ['cpp/build/generated/js/VerdantConstants.js', 'src/VerdantParams.js',
  'src/VerdantOutput.js', 'src/VerdantWasm.js', 'cpp/build/generated/js/ParamsPack.js', 'src/VerdantWorker.js'];
const worker = [
  `// Verdant ${version}: src/VerdantWorker.js with the scripts it imports.`,
  "self.VERDANT_WASM_URL ??= new URL('verdant-core.wasm', self.location.href).href;",
  ...WORKER_SCRIPTS.map((file) => `// ---- ${file}\n${read(file)}`),
].join('\n');

// An ES module of scripts that each define a global: the scripts, then the global's members
// exported (no global named: the scripts' own declarations).
const moduleOf = (scripts, global, names) => [
  `// Verdant ${version}: ${scripts.join(', ')} as an ES module.`,
  '// (the scripts\' CommonJS ways out, for Node, find nothing here: a bundler must not follow them)',
  'const module = undefined, require = undefined;',
  ...scripts.map((file) => `// ---- ${file}\n${read(file)}`),
  ...(global ? [`const exported = globalThis.${global};`, ...names.map((name) => `export const ${name} = exported.${name};`)] : [`export { ${names.join(', ')} };`]),
].join('\n') + '\n';
const CONSTANTS = 'cpp/build/generated/js/VerdantConstants.js';
const presetOrder = JSON.parse(read('presets/index.json'));
const presets = { order: presetOrder, presets: Object.fromEntries(presetOrder.map((name) => [name, JSON.parse(read(`presets/${name}.json`)).params])) };

const packageJson = {
  name: PACKAGE_NAME,
  version,
  description: 'Procedural plants grown by a botanical model, as tubes, organ sets and instances, in a Web Worker.',
  license: 'MIT',
  repository: { type: 'git', url: 'https://github.com/helpsl/Verdant.git' },
  types: 'Verdant.d.ts',
  exports: {
    '.': { types: './Verdant.d.ts', default: './VerdantClient.js' },
    './worker': './VerdantWorker.js',
    './verdant-core.wasm': './verdant-core.wasm',
    './constants': { types: './VerdantConstants.d.ts' },
    './params': { types: './params.d.ts', default: './params.mjs' },
    './output': { types: './output.d.ts', default: './output.mjs' },
    './mesh': { types: './mesh.d.ts', default: './mesh.mjs' },
    './client': { types: './client.d.ts', default: './client.mjs' },
    './core': { types: './core.d.ts', default: './core.mjs' },
    './presets.json': './presets.json',
  },
  files: ['*.js', '*.mjs', '*.d.ts', '*.wasm', '*.json', 'LICENSE*', 'README.md'],
  publishConfig: { access: 'public' },
};

const README = `# Verdant

Procedural plants from a general botanical growth model: the C++ core, as WebAssembly, in a
Web Worker. Serve \`VerdantWorker.js\` and \`verdant-core.wasm\` from the same folder.

\`\`\`js
// VerdantClient.js loaded by a <script> (it defines the global VerdantClient)
const client = new VerdantClient(() => new Worker('VerdantWorker.js'));
const plant = await client.generate({ params: { orders: [{ leaf: { sizeM: 0.2 } }] } });   // what differs from the defaults
\`\`\`

The messages and the plant's layout: \`Verdant.d.ts\`. The parameters: \`PlantParams.d.ts\`.
`;

const files = {
  'VerdantWorker.js': worker,
  'VerdantClient.js': read('src/VerdantClient.js'),
  'Verdant.d.ts': read('api/Verdant.d.ts'),
  'PlantParams.d.ts': read('api/PlantParams.d.ts'),
  'VerdantConstants.d.ts': read('cpp/build/generated/api/VerdantConstants.d.ts'),
  'VerdantFlatParams.d.ts': read('src/VerdantFlatParams.d.ts'),
  'params.mjs': moduleOf([CONSTANTS, 'src/VerdantParams.js'], 'VerdantParams', ['DEFAULTS', 'DEFAULT_PARAMS', 'VIEW_ONLY', 'PARAM_ENUMS', 'paramsToFlat', 'flatToParams', 'mergeParams', 'orderSettings', 'hexToRgb', 'rgbToHex']),
  'params.d.ts': read('api/params.d.ts'),
  'output.mjs': moduleOf([CONSTANTS, 'src/VerdantOutput.js'], 'VerdantOutput', ['ORGAN_STRIDE', 'FROND_STRIDE', 'cropWeightAt', 'lifeYears', 'decodeInstance', 'decodeTube', 'decodeTubePoint', 'decodeTubeGrowthPoint', 'tubeRadius', 'tubesAt']) + 'export const YEARS_NEVER = globalThis.VerdantConstants.YEARS_NEVER;\n',
  'output.d.ts': read('api/output.d.ts'),
  'mesh.mjs': moduleOf([CONSTANTS, 'src/VerdantOutput.js', 'docs/tubes-to-mesh.js', 'src/VerdantMesh.js'], 'VerdantMesh', ['supportMesh', 'plantGlb']),
  'mesh.d.ts': read('api/mesh.d.ts'),
  'client.mjs': moduleOf(['src/VerdantClient.js'], '', ['VerdantClient', 'VerdantCancelled']),
  'client.d.ts': read('api/client.d.ts'),
  'core.mjs': moduleOf([CONSTANTS, 'src/VerdantParams.js', 'src/VerdantOutput.js', 'cpp/build/generated/js/ParamsPack.js', 'src/VerdantWasm.js'], 'VerdantWasm', ['load', 'loadSync']),
  'core.d.ts': read('api/core.d.ts'),
  'presets.json': JSON.stringify(presets) + '\n',
  'LICENSE': read('LICENSE'),
  'LICENSE.v8': read('cpp/build/wasm/_deps/v8_license-src/LICENSE'),
  'README.md': README,
  'package.json': JSON.stringify(packageJson, null, 2) + '\n',
};
fs.mkdirSync(out, { recursive: true });
for (const [name, text] of Object.entries(files)) fs.writeFileSync(path.join(out, name), text);
fs.copyFileSync(path.join(root, 'cpp/build/verdant-core.wasm'), path.join(out, 'verdant-core.wasm'));
console.log(`${PACKAGE_NAME}@${version} in ${out}`);

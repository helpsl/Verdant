// node tools/BuildPackage.js <out> <version> : the npm package, in <out>, for `npm pack`.
// Build the module first (in cpp/: cmake --preset wasm && cmake --build --preset wasm).
//
//   VerdantWorker.js     the worker with every script it loads inlined; the module beside it
//   VerdantClient.js     VerdantClient and VerdantCancelled, as globals
//   verdant-core.wasm
//   *.d.ts               the messages, the parameters and the shared constants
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
const WORKER_SCRIPTS = ['cpp/build/generated/js/VerdantConstants.js', 'src/VerdantParams.js', 'src/VerdantPresets.js',
  'src/VerdantOutput.js', 'src/VerdantWasm.js', 'cpp/build/generated/js/ParamsPack.js', 'src/VerdantWorker.js'];
const worker = [
  `// Verdant ${version}: src/VerdantWorker.js with the scripts it imports.`,
  "self.VERDANT_WASM_URL ??= new URL('verdant-core.wasm', self.location.href).href;",
  ...WORKER_SCRIPTS.map((file) => `// ---- ${file}\n${read(file)}`),
].join('\n');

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
  },
  files: ['*.js', '*.d.ts', '*.wasm', 'LICENSE*', 'README.md'],
  publishConfig: { access: 'public' },
};

const README = `# Verdant

Procedural plants from a general botanical growth model: the C++ core, as WebAssembly, in a
Web Worker. Serve \`VerdantWorker.js\` and \`verdant-core.wasm\` from the same folder.

\`\`\`js
// VerdantClient.js loaded by a <script> (it defines the global VerdantClient)
const client = new VerdantClient(() => new Worker('VerdantWorker.js'));
const { presets } = await client.describe();
const plant = await client.generate({ params: presets.oak });
\`\`\`

The messages and the plant's layout: \`Verdant.d.ts\`. The parameters: \`PlantParams.d.ts\`.
`;

const files = {
  'VerdantWorker.js': worker,
  'VerdantClient.js': read('src/VerdantClient.js'),
  'Verdant.d.ts': read('api/Verdant.d.ts'),
  'PlantParams.d.ts': read('api/PlantParams.d.ts'),
  'VerdantConstants.d.ts': read('cpp/build/generated/api/VerdantConstants.d.ts'),
  'LICENSE': read('LICENSE'),
  'LICENSE.v8': read('cpp/build/wasm/_deps/v8_license-src/LICENSE'),
  'README.md': README,
  'package.json': JSON.stringify(packageJson, null, 2) + '\n',
};
fs.mkdirSync(out, { recursive: true });
for (const [name, text] of Object.entries(files)) fs.writeFileSync(path.join(out, name), text);
fs.copyFileSync(path.join(root, 'cpp/build/verdant-core.wasm'), path.join(out, 'verdant-core.wasm'));
console.log(`${PACKAGE_NAME}@${version} in ${out}`);

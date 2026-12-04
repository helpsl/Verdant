// node tools/build_page.js out.html : a standalone copy of the page, one file that runs
// opened from disk or sent on its own: index.html with its stylesheet and scripts inlined
// (src/ and page/), and the generator worker's source as a text/plain block, which the
// page runs from a Blob (page/viewer.js, makeVerdantWorker). Also the way to keep a page
// to compare against later (compare_hashes.sh, params_roundtrip.js): the tools read
// either layout (tools/pagejs.js).
//   --wasm  also the C++ core (cpp/build/verdant-core.wasm, from cpp/build.sh) and its glue,
//           so the page's Engine switch can run it (about 1.2 MB more)
const fs = require('fs'), path = require('path');
const root = path.join(__dirname, '..');
const args = process.argv.slice(2), withWasm = args.includes('--wasm'), out = args.filter((a) => a !== '--wasm')[0];
if (!out) { console.error('usage: node tools/build_page.js out.html [--wasm]'); process.exit(2); }
const read = (f) => {
  const s = fs.readFileSync(path.join(root, f), 'utf8');
  if (/<\/(script|style)/i.test(s)) throw new Error(f + ' contains a closing tag');
  return s.endsWith('\n') ? s : s + '\n';
};
let page = fs.readFileSync(path.join(root, 'index.html'), 'utf8');
page = page.replace(/<link rel="stylesheet" href="([^"]+)" \/>/g, (m, f) => '<style>\n' + read(f) + '  </style>');
page = page.replace(/<script src="([^"]+)"><\/script>/g, (m, f) => {
  const id = path.basename(f, '.js');
  // (the worker's own source, not run on the page: before the client)
  let worker = id === 'verdant-client' ? '<script id="verdant-worker" type="text/plain">\n' + read('src/verdant-worker.js') + '</script>\n  ' : '';
  if (id === 'verdant-client' && withWasm) {
    const bin = fs.readFileSync(path.join(root, 'cpp', 'build', 'verdant-core.wasm'));
    worker += '<script id="verdant-wasm" type="text/plain">\n' + read('src/verdant-wasm.js') + '</script>\n  ' +
      '<script id="params-pack" type="text/plain">\n' + read('cpp/js/params-pack.js') + '</script>\n  ' +
      '<script id="verdant-wasm-bin" type="text/plain">\n' + bin.toString('base64') + '\n</script>\n  ';
  }
  return worker + '<script' + (f.startsWith('src/') ? ' id="' + id + '"' : '') + '>\n' + read(f) + '</script>';
});
if (/<script src=|<link rel="stylesheet"/.test(page)) throw new Error('index.html: something left unlinked');
fs.writeFileSync(out, page);
console.log(out + ': ' + (page.length / 1024).toFixed(0) + ' KB, standalone');

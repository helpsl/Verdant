// node tools/BuildPage.js out.html : the page as one standalone file (opens from disk), with
// stylesheet, scripts and the wasm module (base64; build it first) inlined. The worker's
// source is a text/plain block the page runs from a Blob (makeVerdantWorker in page/Viewer.js).
// Also how to keep a page to compare against later (CompareHashes.js).
const fs = require('fs'), path = require('path');
const root = path.join(__dirname, '..');
const out = process.argv[2];
if (!out) { console.error('usage: node tools/BuildPage.js out.html'); process.exit(2); }
const read = (f) => {
  const s = fs.readFileSync(path.join(root, f), 'utf8');
  if (/<\/(script|style)/i.test(s)) throw new Error(f + ' contains a closing tag');
  return s.endsWith('\n') ? s : s + '\n';
};
let page = fs.readFileSync(path.join(root, 'index.html'), 'utf8');
page = page.replace(/<link rel="stylesheet" href="([^"]+)" \/>/g, (m, f) => '<style>\n' + read(f) + '  </style>');
page = page.replace(/<script src="([^"]+)"><\/script>/g, (m, f) => {
  const id = path.basename(f, '.js');
  // the worker's source, not run on the page, placed before the client
  let worker = id === 'VerdantClient' ? '<script id="VerdantWorker" type="text/plain">\n' + read('src/VerdantWorker.js') + '</script>\n  ' : '';
  if (id === 'VerdantClient') {
    const bin = fs.readFileSync(path.join(root, 'cpp', 'build', 'verdant-core.wasm'));
    worker += '<script id="verdant-wasm-bin" type="text/plain">\n' + bin.toString('base64') + '\n</script>\n  ';
  }
  return worker + '<script' + (f.startsWith('page/') ? '' : ' id="' + id + '"') + '>\n' + read(f) + '</script>';
});
if (/<script src=|<link rel="stylesheet"/.test(page)) throw new Error('index.html: something left unlinked');
fs.writeFileSync(out, page);
console.log(out + ': ' + (page.length / 1024).toFixed(0) + ' KB, standalone');

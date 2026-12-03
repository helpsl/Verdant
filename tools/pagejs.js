// The page's scripts, whatever its layout, for the tools that read a page (html):
//   - files beside it (2026-12-02 on): <link rel="stylesheet" href>, <script src>;
//   - its blocks inlined (a standalone copy, tools/build_page.js; pages 2026-11-30 to
//     2026-12-02): <script id="verdant-core"> ... and the worker as a text/plain block;
//   - one script (before 2026-11-30): the generator up to "// 5. PURE WEBGL2 RENDERER".
// scripts(html): [{ name, text, plain }] in order (name: the id, or the file's name
// without .js; plain: a text/plain block, not run). generator(html): the generator's
// source (core, parameter structs, presets) as one script.
const fs = require('fs'), path = require('path');
function scripts(htmlPath) {
  const html = fs.readFileSync(htmlPath, 'utf8'), dir = path.dirname(htmlPath), out = [];
  for (const m of html.matchAll(/<script([^>]*)>([\s\S]*?)<\/script>/g)) {
    const src = /\bsrc="([^"]+)"/.exec(m[1]), id = /\bid="([^"]+)"/.exec(m[1]);
    out.push({
      name: id ? id[1] : src ? path.basename(src[1], '.js') : '',
      text: src ? fs.readFileSync(path.resolve(dir, src[1]), 'utf8') : m[2],
      plain: /text\/plain/.test(m[1]), src: src ? path.resolve(dir, src[1]) : null
    });
  }
  return out;
}
function generator(htmlPath) {
  const S = scripts(htmlPath), by = (n) => { const s = S.find((x) => x.name === n); return s ? s.text : ''; };
  if (by('verdant-core')) return ['verdant-core', 'verdant-params', 'verdant-presets'].map(by).filter(Boolean).join('\n;\n');
  const one = S.find((x) => !x.name && !x.plain);
  if (!one) throw new Error(htmlPath + ': no generator found');
  return one.text.split('// 5. PURE WEBGL2 RENDERER')[0];
}
module.exports = { scripts, generator };

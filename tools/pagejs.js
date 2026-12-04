// The page's scripts, whatever its layout, for the tools that read a page (html):
//   - files beside it (index.html): <link rel="stylesheet" href>, <script src>;
//   - its blocks inlined (a standalone copy, tools/build_page.js): <script id="..."> each,
//     the worker's source and the module's bytes as text/plain blocks.
// scripts(html): [{ name, text, plain, src }] in order (name: the id, or the file's name
// without .js; plain: a text/plain block, not run; src: the file it was loaded from).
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
module.exports = { scripts };

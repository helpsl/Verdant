// A page's scripts, from either layout: <script src> files (index.html), or inlined
// <script id> blocks (tools/BuildPage.js), where the worker source and module bytes are
// text/plain blocks.
// scripts(html): [{ name, text, plain, src }] in order; name is the id or the file's basename
// without .js; plain marks a text/plain block (not run); src is the loaded file's path.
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

// node extract.js <html> <out.js> [--branches]: the prototype's generator as a plain script
// (the tools marked "gen.js" below read this); --branches also exposes the skeleton as
// globalThis.__br (for stake2.js, skel.js, parts.js)
const fs = require('fs');
const [html, out, flag] = process.argv.slice(2);
// the page's generator (core, parameter structs, presets), whatever its layout
let s = require(__dirname + '/pagejs.js').generator(html);
if (flag === '--branches') {
  const a = 'const branches = [];';
  if (s.split(a).length !== 2) throw new Error('anchor not found once: ' + a);
  s = s.replace(a, a + ' globalThis.__br = branches;');
}
fs.writeFileSync(out, s);

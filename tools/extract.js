// node extract.js <html> <out.js> [--branches]: the prototype's generator as a plain script
// (the tools marked "gen.js" below read this); --branches also exposes the skeleton as
// globalThis.__br (for stake2.js, skel.js, parts.js)
const fs = require('fs');
const [html, out, flag] = process.argv.slice(2);
const page = fs.readFileSync(html, 'utf8');
// the page's generator block (src/verdant-core.js inlined), or, in a page from before
// the split (2026-11-30), its one script up to the renderer
// (and its parameter structs, src/verdant-params.js, where the page has them)
const block = (id) => page.includes('<script id="' + id + '">') ? page.split('<script id="' + id + '">')[1].split('</script>')[0] : '';
let s = page.includes('<script id="verdant-core">')
  ? block('verdant-core') + '\n;\n' + block('verdant-params') + '\n;\n' + block('verdant-presets')
  : page.split('<script>')[1].split('</script>')[0].split('// 5. PURE WEBGL2 RENDERER')[0];
if (flag === '--branches') {
  const a = 'const branches = [];';
  if (s.split(a).length !== 2) throw new Error('anchor not found once: ' + a);
  s = s.replace(a, a + ' globalThis.__br = branches;');
}
fs.writeFileSync(out, s);

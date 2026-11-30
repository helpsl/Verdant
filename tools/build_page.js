// node tools/build_page.js [--check]: copies src/ into index.html, so the page stays one
// standalone file. Each block in the page that starts with a line /* @inline src/X.js */
// is replaced, up to its </script>, by that file. --check changes nothing and fails
// (exit 1) if the page differs from src/.
const fs = require('fs'), path = require('path');
const root = path.join(__dirname, '..'), pagePath = path.join(root, 'index.html');
const page = fs.readFileSync(pagePath, 'utf8');
const nl = page.includes('\r\n') ? '\r\n' : '\n';
const re = /(\/\* @inline (src\/[\w.-]+\.js) \*\/\r?\n)([\s\S]*?)(<\/script>)/g;
let n = 0;
const out = page.replace(re, (m, marker, file, body, close) => {
  n++;
  let src = fs.readFileSync(path.join(root, file), 'utf8').replace(/\r?\n/g, nl);
  if (src.includes('</script')) throw new Error(file + ' contains </script');
  if (!src.endsWith(nl)) src += nl;
  return marker + src + close;
});
if (n === 0) throw new Error('no /* @inline src/... */ blocks in index.html');
if (process.argv.includes('--check')) {
  if (out !== page) { console.error('index.html differs from src/: run node tools/build_page.js'); process.exit(1); }
  console.log('index.html matches src/ (' + n + ' blocks)');
} else if (out !== page) { fs.writeFileSync(pagePath, out); console.log('index.html updated (' + n + ' blocks)'); }
else console.log('index.html already matches src/ (' + n + ' blocks)');

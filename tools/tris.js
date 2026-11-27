// node tris.js page.html preset : triangles per mesh; leaves split into baked (mesh) and
// instanced (template triangles x instances), and the instanced leaves' lengths
const fs = require('fs');
const js = fs.readFileSync(process.argv[2], 'utf8').split('<script>')[1].split('</script>')[0].split('// 5. PURE WEBGL2 RENDERER')[0];
const r = new Function('performance', js + ';return generatePlant({...DEFAULTS,...PRESETS["' + process.argv[3] + '"]});')({ now: () => 0 });
const t = m => m && m.idx ? m.idx.length / 3 : 0;
let inst = 0, n = 0, needle = 0; const lens = [];
for (const st of r.leafSets) {
  const k = t(st.tmpl) * st.n;
  if (st.needleW) { needle += k; continue; }
  inst += k; n += st.n;
  for (let j = 0; j < st.n; j++) { const o = j * 22; lens.push(Math.hypot(st.inst[o + 9], st.inst[o + 10], st.inst[o + 11])); }
}
lens.sort((a, b) => a - b);
const q = f => lens.length ? lens[Math.floor(f * (lens.length - 1))].toFixed(3) : '-';
console.log(process.argv[3].padEnd(10), 'wood', t(r.wood), 'baked leaves', t(r.leaves), 'instanced', inst, '(' + n + ' leaves, ' + (n ? (inst / n).toFixed(0) : 0) + '/leaf)',
  'needles', needle, 'repro', t(r.repro), '| leaf length m p10/50/90', q(0.1), q(0.5), q(0.9));

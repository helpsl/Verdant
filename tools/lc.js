const fs=require('fs');const js=fs.readFileSync(process.argv[2],'utf8').split('<script>')[1].split('</script>')[0].split('// 5. PURE WEBGL2 RENDERER')[0];
const M=new Function('performance',js+'; return {generatePlant, DEFAULTS, PRESETS};')({now:()=>0});
for (const o of process.argv.slice(4)) { const r=M.generatePlant({...M.DEFAULTS,...M.PRESETS[process.argv[3]],...JSON.parse(o)}); console.log(o, 'leaves', r.stats.leaves, 'branches', r.stats.branches); }

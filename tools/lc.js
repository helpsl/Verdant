const fs=require('fs');const js=require(__dirname+'/pagejs.js').generator(process.argv[2]);
const M=new Function('performance',js+'; return {generatePlant, DEFAULTS, PRESETS};')({now:()=>0});
for (const o of process.argv.slice(4)) { const r=M.generatePlant({...M.DEFAULTS,...M.PRESETS[process.argv[3]],...JSON.parse(o)}); console.log(o, 'leaves', r.stats.leaves, 'branches', r.stats.branches); }

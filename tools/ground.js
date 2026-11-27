const fs=require('fs');const js=fs.readFileSync(process.argv[2],'utf8').split('<script>')[1].split('</script>')[0].split('// 5. PURE WEBGL2 RENDERER')[0];
const M=new Function('performance',js+'; return {gen:(c)=>{const r=generatePlant(c); r.leaves=expandLeafInstances(r); return r;}, DEFAULTS, PRESETS};')({now:()=>0});
for(const n of Object.keys(M.PRESETS)){const r=M.gen({...M.DEFAULTS,...M.PRESETS[n]});
 const below=(m)=>{let c=0,mn=0;for(let i=1;i<m.pos.length;i+=3){if(m.pos[i]<-0.02){c++;mn=Math.min(mn,m.pos[i]);}}return c?`${c}v min ${mn.toFixed(2)}`:'-';};
 // lowest wood vertex per connected column near the ground: bases of ground-level stems
 const W=r.wood.pos;let low=1e9;for(let i=1;i<W.length;i+=3)low=Math.min(low,W[i]);
 console.log(n.padEnd(8),'wood',below(r.wood).padEnd(16),'leaves',below(r.leaves).padEnd(16),'repro',below(r.repro).padEnd(16),'lowest wood',low.toFixed(3), Object.keys(r).join(','));}

const fs=require('fs');const h=fs.readFileSync(process.argv[2],'utf8');
// the generator: its own script blocks (since the worker split), else the old page script
const blk=(id)=>h.includes('<script id="'+id+'">')?h.split('<script id="'+id+'">')[1].split('</script>')[0]:'';
const js=h.includes('<script id="verdant-core">')?['verdant-core','verdant-params','verdant-presets'].map(blk).join('\n;\n'):h.split('<script>')[1].split('</script>')[0].split('// 5. PURE WEBGL2 RENDERER')[0];
// leaves at the plant's season (conifers fit in memory), and flowers and fruit made as
// instances baked in at it, as the kept mesh has them
const M=new Function('performance',js+'; return {gen:(c)=>{const r=generatePlant(c); const s=r.season; const fitLeaves=(r,max=2e7)=>{const S=r.leafSets||[];const t=(k)=>S.reduce((a,s)=>a+s.n*((s.lods&&s.lods[k])||s.tmpl).idx.length/3,0);const nv=(k)=>S.reduce((a,s)=>a+s.n*((s.lods&&s.lods[k])||s.tmpl).count,0);let k=0;while(k<3&&(t(k)>max||nv(k)>max))k++;if(k){for(const s of S)if(s.lods&&s.lods[k])s.tmpl=s.lods[k];if(typeof console!=='undefined')console.error('(leaves baked at level '+k+': '+Math.round(t(0)/1e6)+'M triangles at full detail)');}return k;}; fitLeaves(r); r.leaves=expandLeafInstances.length>1||s!=null?expandLeafInstances(r,s):expandLeafInstances(r); if(r.reproSets&&r.reproSets.length&&typeof expandReproInstances==="function") r.repro=concatMesh(r.repro,expandReproInstances(r,s)); return r;}, DEFAULTS, PRESETS};')({now:()=>0});
for(const n of Object.keys(M.PRESETS)){const r=M.gen({...M.DEFAULTS,...M.PRESETS[n]});
 const below=(m)=>{let c=0,mn=0;for(let i=1;i<m.pos.length;i+=3){if(m.pos[i]<-0.02){c++;mn=Math.min(mn,m.pos[i]);}}return c?`${c}v min ${mn.toFixed(2)}`:'-';};
 // lowest wood vertex per connected column near the ground: bases of ground-level stems
 const W=r.wood.pos;let low=1e9;for(let i=1;i<W.length;i+=3)low=Math.min(low,W[i]);
 console.log(n.padEnd(8),'wood',below(r.wood).padEnd(16),'leaves',below(r.leaves).padEnd(16),'repro',below(r.repro).padEnd(16),'lowest wood',low.toFixed(3), Object.keys(r).join(','));}

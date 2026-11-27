const fs=require('fs');const js=fs.readFileSync(process.argv[2],'utf8').split('<script>')[1].split('</script>')[0].split('// 5. PURE WEBGL2 RENDERER')[0].replace('        wood, leaves, repro, collider, lightDir, leafSets: sets,','        wood, leaves, repro, collider, lightDir, leafSets: sets, branches,');
const M=new Function('performance',js+'; return {generatePlant, DEFAULTS, PRESETS};')({now:()=>0});
for(const n of process.argv[3].split(',')){const ages=[0.2,0.4,0.6,0.8,1];let prev=null,thin=0,cmp=0,worst=0;const base=[];
for(const a of ages){const r=M.generatePlant({...M.DEFAULTS,...M.PRESETS[n],ontogenyAge:a});const m=new Map();for(const b of r.branches)m.set(b.seed+'_'+b.order,b.nodes.map(x=>x.radius));base.push((r.branches[0]?r.branches[0].nodes[0].radius*100:0).toFixed(1));
if(prev)for(const[k,ra]of prev){const rb=m.get(k);if(!rb)continue;for(let i=0;i<Math.min(ra.length,rb.length)-1;i++){cmp++;if(rb[i]<ra[i]-1e-6){thin++;worst=Math.max(worst,(ra[i]-rb[i])/ra[i]);}}}prev=m;}
console.log(n.padEnd(8),'base cm by age',base.join(' '),'| compared',cmp,'thinner',thin,'worst',(100*worst).toFixed(1)+'%');}

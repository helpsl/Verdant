const fs=require('fs');
const src=fs.readFileSync(process.argv[2],'utf8');
const performance={now:()=>0};
const out=new Function('performance', src+`
const rows=[];
const fitLeaves=(r,max=2e7)=>{const S=r.leafSets||[];const t=(k)=>S.reduce((a,s)=>a+s.n*((s.lods&&s.lods[k])||s.tmpl).idx.length/3,0);const nv=(k)=>S.reduce((a,s)=>a+s.n*((s.lods&&s.lods[k])||s.tmpl).count,0);let k=0;while(k<3&&(t(k)>max||nv(k)>max))k++;if(k){for(const s of S)if(s.lods&&s.lods[k])s.tmpl=s.lods[k];if(typeof console!=='undefined')console.error('(leaves baked at level '+k+': '+Math.round(t(0)/1e6)+'M triangles at full detail)');}return k;};   // (a tree too big to bake whole: its leaves at a coarser level)
for (const [name,p] of Object.entries(PRESETS)) {
  const cfg={...DEFAULTS,...p,ontogenyAge:+process.env.AGE};
  let res; try { res=generatePlant(cfg); if(typeof expandLeafInstances==="function") { fitLeaves(res); res.leaves=expandLeafInstances(res,cfg.season); }   /* at its season: conifers fit in memory */ } catch(e){ rows.push(name+' THROWS '+e.message); continue; }
  const bad=b=>(()=>{let k=0;for(const a of [b.pos,b.norm])for(let i=0;i<a.length;i++)if(!Number.isFinite(a[i]))k++;return k;})();
  const deg=b=>{let d=0;for(let i=0;i<b.idx.length;i+=3){const a=b.idx[i]*3,c=b.idx[i+1]*3,e=b.idx[i+2]*3;const u=[b.pos[c]-b.pos[a],b.pos[c+1]-b.pos[a+1],b.pos[c+2]-b.pos[a+2]],v=[b.pos[e]-b.pos[a],b.pos[e+1]-b.pos[a+1],b.pos[e+2]-b.pos[a+2]];const x=u[1]*v[2]-u[2]*v[1],y=u[2]*v[0]-u[0]*v[2],z=u[0]*v[1]-u[1]*v[0];if(Math.sqrt(x*x+y*y+z*z)<1e-12)d++;}return d;};
  const minY=b=>{let m=1e9;for(let i=1;i<b.pos.length;i+=3)m=Math.min(m,b.pos[i]);return b.pos.length?m.toFixed(2):'-';};
  rows.push([name.padEnd(8), 'br',String(res.stats.branches).padStart(3), 'lf',String(res.stats.leaves).padStart(4), 'tris',String(Math.round(res.stats.tris)).padStart(6),
   'wood/leaf/repro tris', res.wood.idx.length/3, res.leaves.idx.length/3, res.repro.idx.length/3,
   'NaN', bad(res.wood)+bad(res.leaves)+bad(res.repro), 'degen', deg(res.wood)+deg(res.leaves)+deg(res.repro), 'minY', minY(res.wood), minY(res.leaves), minY(res.repro)].join(' '));
}
return rows;`)(performance);
console.log(out.join('\n'));

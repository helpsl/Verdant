// node tools/organcheck.js [presets]: parametric organs (docs/parametric-organs.md) against
// builds at each age: (build at a with organsAsMesh) == (build at a) + expandOrgans(full-age
// build, a x years), vertex for vertex (positions 1e-9 m; normals, colours, uvs 1e-6)
const vm=require('vm'),fs=require('fs');const S=__dirname+'/../src/';
const ctx={performance:{now:()=>Date.now()},console,TextEncoder,Float32Array,Uint8Array,Uint16Array,Int16Array,Uint32Array,DataView};ctx.globalThis=ctx;ctx.self=ctx;vm.createContext(ctx);
for(const f of ['verdant-core.js','verdant-params.js','verdant-presets.js'])vm.runInContext(fs.readFileSync(S+f,'utf8'),ctx,{filename:f});
const C=ctx.VerdantCore,PRE=vm.runInContext('PRESETS',ctx);
const names=(process.argv[2]||'lettuce,grass,tulip').split(',');
const key=(b,i)=>[0,1,2].map(k=>b.pos[3*i+k].toFixed(9)).join(',')+'|'+[0,1,2].map(k=>b.norm[3*i+k].toFixed(6)).join(',')+'|'+[0,1,2].map(k=>b.col[3*i+k].toFixed(6)).join(',')+'|'+b.uv[2*i].toFixed(6)+','+b.uv[2*i+1].toFixed(6);
const ms=(b)=>{const m=new Map();for(let i=0;i<b.count;i++){const k=key(b,i);m.set(k,(m.get(k)||0)+1);}return m;};
for(const n of names){
  const base={...C.DEFAULTS,...PRE[n]}; const Y=base.years||1;
  const full=C.generatePlant({...base,ontogenyAge:1});
  const os=full.organSets||[]; if(!os.length){console.log(n,'no organ sets');continue;}
  console.log(n,'sets',os.length,'organs',os.map(o=>o.kind+':'+(o.organs?o.organs.length:o.mesh.count+'v')).join(' '), 'years', os[0].years);
  for(const a of [0.15,0.35,0.6,0.85,1]){
    const t=a*os[0].years;
    const mesh=C.generatePlant({...base,ontogenyAge:a,organsAsMesh:true}).leaves;
    const sets=C.generatePlant({...base,ontogenyAge:a}).leaves;
    const ev=C.expandOrgans(full,t);
    const M=ms(mesh),R=ms(sets); for(const [k,v] of ms(ev)) R.set(k,(R.get(k)||0)+v);
    let miss=0,extra=0; for(const [k,v] of M){const r=R.get(k)||0; if(r<v)miss+=v-r;} for(const [k,v] of R){const m=M.get(k)||0; if(m<v)extra+=v-m;}
    // max position error by matching in order of organ verts (diagnostic)
    console.log(' a',a,'mesh',mesh.count,'rest',sets.count,'eval',ev.count,'unmatched',miss,extra);
  }
}

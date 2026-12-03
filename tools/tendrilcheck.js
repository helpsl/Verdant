// node tools/tendrilcheck.js [presets] [ages]: tendrils as parametric organs
// (docs/parametric-organs.md) against a build at each age: the tendrils alive at a x years
// in the full-age build's organs and in the build at a's own, matched by key; how many
// each has that the other lacks, and how far the matched ones' meshes are apart
// (positions, ao). The build at a's own organs are its meshed tendrils (organsAsMesh).
const vm=require('vm'),fs=require('fs');const S=__dirname+'/../src/';
const ctx={performance:{now:()=>Date.now()},console,TextEncoder,Float32Array,Uint8Array,Uint16Array,Int16Array,Uint32Array,DataView};ctx.globalThis=ctx;ctx.self=ctx;vm.createContext(ctx);
for(const f of ['verdant-core.js','verdant-params.js','verdant-presets.js'])vm.runInContext(fs.readFileSync(S+f,'utf8'),ctx,{filename:f});
const C=ctx.VerdantCore,PRE=vm.runInContext('PRESETS',ctx);
const names=(process.argv[2]||'pumpkin,grape').split(','), ages=(process.argv[3]||'0.3,0.6,0.9').split(',').map(Number);
const set=(r)=>(r.organSets||[]).find(s=>s.kind==='tendril');
const mesh=(s,o,x)=>{const b=C.newMesh();C.evalOrganSet({...s,organs:[o]},x,b);return b;};
for(const n of names){
  const base={...C.DEFAULTS,...PRE[n]};
  const full=C.generatePlant({...base,ontogenyAge:1}), F=set(full);
  if(!F){console.log(n,'no tendrils');continue;}
  console.log(n,'tendril organs',F.organs.length,'years',F.years);
  for(const a of ages){
    const r=C.generatePlant({...base,ontogenyAge:a}), R=set(r), t=a*F.years, x=Math.max(0.08,a);
    const alive=(o)=>o.life[0]<=t&&t<o.life[1];
    const fa=new Map(F.organs.filter(alive).map(o=>[o.key,o])), ra=new Map((R?R.organs:[]).filter(alive).map(o=>[o.key,o]));
    let only=0,miss=0,dp=0,dao=0,nv=0;
    for(const [k,o] of ra){const f=fa.get(k);if(!f){miss++;continue;}
      const A=mesh(R,o,x),B=mesh(F,f,x);if(A.count!==B.count){nv++;continue;}
      for(let i=0;i<A.count;i++){for(let j=0;j<3;j++)dp=Math.max(dp,Math.abs(A.pos[3*i+j]-B.pos[3*i+j]));dao=Math.max(dao,Math.abs(A.ao[i]-B.ao[i]));}}
    for(const k of fa.keys())if(!ra.has(k))only++;
    // the build's own organs against its meshed tendrils (organsAsMesh)
    const m=C.generatePlant({...base,ontogenyAge:a,organsAsMesh:true});
    console.log(' a',a,'alive: build',ra.size,'organs',fa.size,'build only',miss,'organs only',only,'vertex count differs',nv,'max dpos',dp.toExponential(1),'ao',dao.toExponential(1),
      '| leaves mesh',r.leaves.count,'asMesh',m.leaves.count);
  }
}

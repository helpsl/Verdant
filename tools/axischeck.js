// node tools/axischeck.js [presets] [ages]: meshed leaves on axes as parametric organs
// (docs/parametric-organs.md) against a build at each age: the leaves alive at a x years
// in the full-age build's organs and in the build at a's own, matched by key; how many
// each has that the other lacks, and how far the matched ones' inputs are apart (base,
// size, direction, side, light, wind). The mesh of a leaf is bladeMesh on those inputs.
const vm=require('vm'),fs=require('fs');const S=__dirname+'/../src/';
const ctx={performance:{now:()=>Date.now()},console,TextEncoder,Float32Array,Uint8Array,Uint16Array,Int16Array,Uint32Array,DataView};ctx.globalThis=ctx;ctx.self=ctx;vm.createContext(ctx);
for(const f of ['verdant-core.js','verdant-params.js','verdant-presets.js'])vm.runInContext(fs.readFileSync(S+f,'utf8'),ctx,{filename:f});
const C=ctx.VerdantCore,PRE=vm.runInContext('PRESETS',ctx);
const names=(process.argv[2]||'pumpkin').split(','), ages=(process.argv[3]||'0.3,0.6,0.9').split(',').map(Number);
const alive=(o,t)=>!o.life||(o.life[0]<=t&&t<o.life[1]);
const at=(o,x)=>({base:o.base[0].map((v,k)=>v+o.base[1][k]*x),len:o.len[0]+o.len[1]*x});
const dist=(a,b)=>Math.hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);
for(const n of names){
  const base={...C.DEFAULTS,...PRE[n]};
  const full=C.generatePlant({...base,ontogenyAge:1});
  const ax=(r)=>(r.organSets||[]).filter(s=>s.axis&&s.kind==='blade');
  const F=new Map();for(const s of ax(full))for(const o of s.organs)F.set(o.key,{s,o});
  console.log(n,'axis organs',F.size,'years',ax(full)[0]?ax(full)[0].years:'-');
  for(const a of ages){
    const r=C.generatePlant({...base,ontogenyAge:a});const Y=full.organSets[0].years,t=a*Y;
    let only=0,extra=0,m=0;const mx={base:0,len:0,dir:0,side:0,light:0,wind0:0,wind12:0};const sum={base:0};
    const seen=new Set();
    for(const s of ax(r))for(const o of s.organs){if(!alive(o,t))continue;seen.add(o.key);const f=F.get(o.key);
      if(!f||!alive(f.o,t)){only++;continue;}m++;
      const A={base:o.rk?C.organBase(s,o,a):at(o,a).base,len:at(o,a).len},B={base:f.o.rk?C.organBase(f.s,f.o,a):at(f.o,a).base,len:at(f.o,a).len};const d=dist(A.base,B.base);mx.base=Math.max(mx.base,d);sum.base+=d;
      mx.len=Math.max(mx.len,Math.abs(A.len-B.len));mx.dir=Math.max(mx.dir,dist(o.dir,f.o.dir));mx.side=Math.max(mx.side,dist(o.side,f.o.side));
      mx.light=Math.max(mx.light,Math.abs(o.light-C.organLight(f.s,f.o,a)));mx.wind0=Math.max(mx.wind0,Math.abs(o.wind[0]-f.o.wind[0]));mx.wind12=Math.max(mx.wind12,Math.abs(o.wind[1]-f.o.wind[1]),Math.abs(o.wind[2]-f.o.wind[2]));}
    for(const [k,f] of F)if(alive(f.o,t)&&!seen.has(k))extra++;
    console.log(' a',a,'alive: build',m+only,'organs',m+extra,'matched',m,'build only',only,'organs only',extra,
      'max: base',mx.base.toExponential(1),'(mean',(sum.base/Math.max(1,m)).toExponential(1)+')','size',mx.len.toExponential(1),'dir',mx.dir.toExponential(1),'side',mx.side.toExponential(1),'light',mx.light.toExponential(1),'sway',mx.wind0.toExponential(1),'wind1,2',mx.wind12.toExponential(1));
  }
}

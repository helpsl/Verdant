// node tubemesh.js [preset,...] : the tubes made a mesh (docs/tubes-to-mesh.js, at the
// plant's age) against the generator's own wood mesh: how far each tube-mesh vertex lies
// from the nearest wood-mesh vertex, and each wood vertex from the nearest tube vertex
// (mm: p50, p99, max), and their triangles. What tubes don't model yet shows here: nodal
// bulges and constrictions, collars, buttresses, ribs, flat stems (docs/PLAN.md §5.4.6).
const vm=require('vm'),fs=require('fs'),path=require('path');
const S=path.join(__dirname,'..','src')+'/';
const ctx={performance:{now:()=>0},console,TextEncoder,Float32Array,Uint8Array,Uint16Array,Int16Array,Uint32Array,DataView};ctx.globalThis=ctx;ctx.self=ctx;vm.createContext(ctx);
for(const f of ['verdant-core.js','verdant-params.js','verdant-presets.js','verdant-output.js'])vm.runInContext(fs.readFileSync(S+f,'utf8'),ctx,{filename:f});
const C=ctx.VerdantCore,O=ctx.VerdantOutput,PRE=vm.runInContext('PRESETS',ctx);
const {tubesToMesh}=require(path.join(__dirname,'..','docs','tubes-to-mesh.js'));
const OVER=process.env.TUBE_OVER?JSON.parse(process.env.TUBE_OVER):{};
const names=process.argv[2]?process.argv[2].split(','):Object.keys(PRE);
// nearest-vertex distances from A's vertices to B's (a grid of cell h)
function nearest(A,B,h){const g=new Map(),key=(x,y,z)=>x+','+y+','+z;
  for(let i=0;i<B.length/3;i++){const k=key(Math.floor(B[i*3]/h),Math.floor(B[i*3+1]/h),Math.floor(B[i*3+2]/h));(g.get(k)||g.set(k,[]).get(k)).push(i);}
  const out=new Float64Array(A.length/3);
  for(let i=0;i<A.length/3;i++){const x=A[i*3],y=A[i*3+1],z=A[i*3+2],cx=Math.floor(x/h),cy=Math.floor(y/h),cz=Math.floor(z/h);let d=Infinity;
    for(let a=-1;a<=1;a++)for(let b=-1;b<=1;b++)for(let c=-1;c<=1;c++)for(const j of g.get(key(cx+a,cy+b,cz+c))||[])d=Math.min(d,Math.hypot(x-B[j*3],y-B[j*3+1],z-B[j*3+2]));
    out[i]=d;}
  return out;}
const q=(a,p)=>{const s=Float64Array.from(a).sort();return s.length?s[Math.min(s.length-1,Math.floor(p*(s.length-1)))]:0;};
const mm=(v)=>isFinite(v)?(v*1000).toFixed(1):'>'+(H*1000).toFixed(0);let H=0.05;
for(const n of names){
  const flat={...C.DEFAULTS,...PRE[n],...OVER},res=C.generatePlant(flat);
  const woodPos=Float32Array.from(res.wood.pos),woodTris=res.wood.idx.length/3;
  const {plant}=O.packPlant(C,res,{},new Set(),flat);
  const m=tubesToMesh(plant.tubes,{time:plant.tubes.age});
  if(!m.vertexCount||!woodPos.length){console.log(n.padEnd(10),`tube verts ${m.vertexCount} wood verts ${woodPos.length/3}`);continue;}
  const tw=nearest(m.positions,woodPos,H),wt=nearest(woodPos,m.positions,H);
  let bad=0;for(const v of m.positions)if(!isFinite(v))bad++;
  console.log(n.padEnd(10),`tris tubes ${(m.indices.length/3).toLocaleString()} wood ${woodTris.toLocaleString()} | tube→wood mm p50 ${mm(q(tw,.5))} p99 ${mm(q(tw,.99))} max ${mm(q(tw,1))} | wood→tube p50 ${mm(q(wt,.5))} p99 ${mm(q(wt,.99))} max ${mm(q(wt,1))}${bad?' NaN '+bad:''}`);
}

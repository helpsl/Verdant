// node tubecheck.js [preset,...] : the tubes (generatePlant's `tubes`, docs/PLAN.md §5.4.6)
// play the plant's growth back. The plant made at maturity (or at AGE_TOP) is read at
// younger ages and compared with the plant made at each of those ages:
// - which axes stand (a tube stands from its first point forming until its death) against
//   the axes the younger plant's own wood mesh draws, and against its own tubes;
// - how many points have formed on each (the growing tip aside);
// - the radius from the four keys against the younger plant's (mm, and relative);
// - the bark's AO at the age from the keys (TubeSet.aoKeys) against the younger plant's,
//   mean, and in brackets the older plant's own AO's (what playback drew without keys).
// Tubes are matched by their place in the plant (parent, point, rank); `moved` is how far a
// formed point lies from the younger plant's (the set past crops leave in fruiting wood).
// Then the packed TubeSet (24 bytes a point) against the core's floats: position (mm),
// formed and death (days), radius at each age (mm, and relative to the radius then).
// AGES=0.25,0.5,0.75 by default. Exit 1 if an axis or point count differs, or the packing
// misses by more than 1 mm of position, 2 days or 0.5 mm + 3 % of radius.
const vm=require('vm'),fs=require('fs'),path=require('path');
const S=path.join(__dirname,'..','src')+'/';
const ctx={performance:{now:()=>0},console,TextEncoder,Float32Array,Uint8Array,Uint16Array,Int16Array,Uint32Array,DataView};ctx.globalThis=ctx;ctx.self=ctx;vm.createContext(ctx);
for(const f of ['verdant-core.js','verdant-params.js','verdant-presets.js','verdant-output.js'])vm.runInContext(fs.readFileSync(S+f,'utf8'),ctx,{filename:f});
const C=ctx.VerdantCore,O=ctx.VerdantOutput,PRE=vm.runInContext('PRESETS',ctx);
const names=process.argv[2]?process.argv[2].split(','):Object.keys(PRE);
const ages=(process.env.AGES||'0.25,0.5,0.75').split(',').map(Number),top=+(process.env.AGE_TOP||1);
// Twig clusters are cut at the plant's age (a young plant's clusters are other subtrees),
// so axes are compared without them unless TUBE_OVER says otherwise (flat parameters, JSON)
const OVER=process.env.TUBE_OVER?JSON.parse(process.env.TUBE_OVER):{clusterSizeRatio:0};
const TS=8,K=6,PS=6+2*K+5;   // the core's layout (verdant-core.js: TUBE_KEYS, TUBE_POINT_STRIDE)
// radius from a point's keys at x (linear between keys, held outside)
const rad=(p,o,x)=>{const t=(k)=>p[o+6+k],r=(k)=>p[o+6+K+k];if(x<=t(0))return r(0);for(let k=0;k<K-1;k++)if(x<=t(k+1)){const d=t(k+1)-t(k);return d>1e-12?r(k)+(r(k+1)-r(k))*(x-t(k))/d:r(k+1);}return r(K-1);};
// a point's AO at u (a fraction of the age): its keys at 1, 2, 4, 6 eighths, rec at 1
const aoAt=(k,j,rec,u)=>{const t=[0.125,0.25,0.5,0.75,1],v=[k[j*4],k[j*4+1],k[j*4+2],k[j*4+3],rec];if(u<=t[0])return v[0];for(let q=1;q<5;q++)if(u<=t[q])return v[q-1]+(v[q]-v[q-1])*(u-t[q-1])/(t[q]-t[q-1]);return rec;};
// a tube's identity by its place in the plant: its parent's, the parent's point it starts
// at, and its rank among the tubes starting there in the older plant (a younger plant's
// tubes are a subsequence of an older one's, in the same order). A younger plant's tube
// takes the id of the older plant's tube at the same place whose first points lie nearest
// (points can move a little: the set past crops leave in fruiting wood).
const ids=(T)=>{const n=T.tubes.length/TS,id=new Array(n),rank=new Map();
  for(let i=0;i<n;i++){const par=T.tubes[i*TS+2],k=(par<0?'R':id[par])+'/'+T.tubes[i*TS+3];const r=rank.get(k)||0;rank.set(k,r+1);id[i]=k+'#'+r;}
  return id;};
const near=(T,i,U,j)=>{let d=0;for(let k=0;k<Math.min(2,T.tubes[i*TS+1],U.tubes[j*TS+1]);k++){const a=(T.tubes[i*TS]+k)*PS,b=(U.tubes[j*TS]+k)*PS;d+=Math.hypot(T.points[a]-U.points[b],T.points[a+1]-U.points[b+1],T.points[a+2]-U.points[b+2]);}return d;};
const idsLike=(T,E,idE)=>{const byPlace=new Map();
  for(let j=0;j<idE.length;j++){const k=idE[j].slice(0,idE[j].lastIndexOf('#'));(byPlace.get(k)||byPlace.set(k,[]).get(k)).push(j);}
  const n=T.tubes.length/TS,id=new Array(n),used=new Set();
  for(let i=0;i<n;i++){const par=T.tubes[i*TS+2],k=(par<0?'R':id[par])+'/'+T.tubes[i*TS+3];
    let best=-1,bd=Infinity;for(const j of byPlace.get(k)||[]){if(used.has(j))continue;const d=near(T,i,E,j);if(d<bd){bd=d;best=j;}}
    if(best<0)id[i]='?'+i;else{used.add(best);id[i]=idE[best];}}
  return id;};
// the tubes standing at x, with the points formed by then
const standing=(T,x,id)=>{const m=new Map();
  for(let i=0;i<T.tubes.length/TS;i++){const f=T.tubes[i*TS],n=T.tubes[i*TS+1];
    if(T.points[f*PS+6]>x+1e-6||T.tubes[i*TS+4]<=x)continue;
    let k=0;while(k<n&&T.points[(f+k)*PS+6]<=x+1e-6)k++;
    // (a plant made at x cuts a shoot partway along its internode and dates the stub x: the
    // growing tip, which tubes of an older plant reach by going partway to the next point)
    if(k>1&&k===n&&Math.abs(T.points[(f+k-1)*PS+6]-x)<1e-4)k--;
    m.set(id[i],{i,f,k});}
  return m;};
let bad=0;
for(const n of names){
  const base={...C.DEFAULTS,...PRE[n],...OVER};let E;
  try{E=C.generatePlant({...base,ontogenyAge:top});}catch(e){console.log(n.padEnd(10),'THROWS',e.message);bad++;continue;}
  const TE=E.tubes,line=[];let nbad=0;
  for(const a of ages){
    const G=C.generatePlant({...base,ontogenyAge:a}),TG=G.tubes,x=TG.age;
    const idE=ids(TE),sE=standing(TE,x,idE),sG=standing(TG,x,idsLike(TG,TE,idE));
    let onlyE=0,onlyG=0,ptDiff=0,wmm=0,wrel=0,worst='',moved=0,aoN=0,aoK=0,aoF=0;const rels=[];
    for(const k of sE.keys())if(!sG.has(k))onlyE++;
    for(const [k,g] of sG){const e=sE.get(k);if(!e){onlyG++;continue;}
      if(e.k!==g.k)ptDiff++;
      // the bark's light at x: the older plant's keys (TubeSet.aoKeys) and its AO at its
      // own age, against the younger plant's
      for(let j=0;j<Math.min(e.k,g.k);j++){const a=e.f+j,ref=TG.points[(g.f+j)*PS+2*K+6],rec=TE.points[a*PS+2*K+6];
        aoN++;aoF+=Math.abs(rec-ref);aoK+=Math.abs((TE.aoK?aoAt(TE.aoK,a,rec,x/TE.age):rec)-ref);}
      for(let j=0;j<Math.min(e.k,g.k);j++){const a=(e.f+j)*PS,b=(g.f+j)*PS;moved=Math.max(moved,Math.hypot(TE.points[a]-TG.points[b],TE.points[a+1]-TG.points[b+1],TE.points[a+2]-TG.points[b+2]));}
      for(let j=0;j<Math.min(e.k,g.k);j++){const re=rad(TE.points,(e.f+j)*PS,x),rg=rad(TG.points,(g.f+j)*PS,x);
        if((process.env.VERBOSE==='mm'?Math.abs(re-rg)*1000>wmm:Math.abs(re-rg)/Math.max(rg,1e-9)>wrel)&&process.env.VERBOSE){const pe=TE.points.slice((e.f+j)*PS,(e.f+j+1)*PS),pg=TG.points.slice((g.f+j)*PS,(g.f+j+1)*PS);
          worst=`point ${j}/${g.k} of tube ${g.i} (order ${TG.tubes[g.i*TS+5]}, death ${TE.tubes[e.i*TS+4].toFixed(2)}) at ${x.toFixed(2)}: keys E t ${[...pe.slice(6,6+K)].map(v=>v.toFixed(2))} r ${[...pe.slice(6+K,6+2*K)].map(v=>(v*1000).toFixed(2))} | G t ${[...pg.slice(6,6+K)].map(v=>v.toFixed(2))} r ${[...pg.slice(6+K,6+2*K)].map(v=>(v*1000).toFixed(2))}`;}
        wmm=Math.max(wmm,Math.abs(re-rg)*1000);wrel=Math.max(wrel,Math.abs(re-rg)/Math.max(rg,1e-9));rels.push(Math.abs(re-rg)/Math.max(rg,0.0005));}}
    if(process.env.VERBOSE)console.log('  worst',worst);
    const meshAxes=G.stats.woodAxes,diff=sG.size!==meshAxes;
    if(onlyE||onlyG||ptDiff||diff)nbad++;
    line.push(`@${a}: axes ${sG.size}${diff?` (mesh ${meshAxes})`:''} +${onlyE}/-${onlyG} pts≠${ptDiff} moved ${(moved*1000).toFixed(1)}mm r max ${wmm.toFixed(2)}mm ${(wrel*100).toFixed(1)}% p99 ${(rels.sort((a,b)=>a-b)[Math.floor(0.99*(rels.length-1))]*100||0).toFixed(1)}% p90 ${(rels[Math.floor(0.9*(rels.length-1))]*100||0).toFixed(1)}% ao ${aoN?(aoK/aoN).toFixed(3):'-'} (full-age ${aoN?(aoF/aoN).toFixed(3):'-'})`);
  }
  // the packed set against the floats
  const {plant}=O.packPlant(C,E,{},new Set(),{...base,ontogenyAge:top});const ts=plant.tubes;
  const W={pos:0,formed:0,death:0,rmm:0,rrel:0};
  for(let i=0;i<ts.tubeCount;i++){const t=O.decodeTube(ts,i),o=i*TS;
    if(t.first!==TE.tubes[o]||t.count!==TE.tubes[o+1]||t.parent!==TE.tubes[o+2]||t.parentPoint!==TE.tubes[o+3]||t.order!==TE.tubes[o+5]){W.struct=(W.struct||0)+1;}
    const de=TE.tubes[o+4];if(isFinite(t.death)||de<=TE.age)W.death=Math.max(W.death,Math.abs((isFinite(t.death)?t.death:Infinity)-de)*365);
    for(let j=t.first;j<t.first+t.count;j++){const d=O.decodeTubePoint(ts,t,j),q=j*PS,P=TE.points;
      W.pos=Math.max(W.pos,Math.hypot(d.pos[0]-P[q],d.pos[1]-P[q+1],d.pos[2]-P[q+2])*1000);
      W.formed=Math.max(W.formed,Math.abs(d.times[0]-P[q+6])*365);
      if(TE.lo)W.load=Math.max(W.load||0,Math.hypot(d.loadOffset[0]-TE.lo[j*3],d.loadOffset[1]-TE.lo[j*3+1],d.loadOffset[2]-TE.lo[j*3+2])*1000);
      if(P[q+6]>Math.min(TE.age,de))continue;
      for(const a of [...ages,top]){const x=a*TE.years;if(x<P[q+6]||x>de)continue;
        const rf=rad(P,q,x),rq=O.tubeRadius(d.times,d.radii,x);const e=Math.abs(rf-rq);
        W.rmm=Math.max(W.rmm,e*1000);W.rrel=Math.max(W.rrel,e/Math.max(rf,1e-9));if(e>0.0005+0.03*rf)W.rbad=(W.rbad||0)+1;}}}
  const pbad=W.struct||W.pos>1||(W.load||0)>0.05||W.formed>2||W.death>2||W.rbad;if(pbad)nbad++;
  line.push(`packed ${(ts.points.byteLength/1024).toFixed(0)} KB: pos ${W.pos.toFixed(2)}mm formed ${W.formed.toFixed(2)}d death ${W.death.toFixed(2)}d r ${W.rmm.toFixed(2)}mm${W.load!=null?` load ${W.load.toFixed(3)}mm`:''} ${(W.rrel*100).toFixed(1)}%${W.struct?' STRUCT '+W.struct:''}${W.rbad?' rbad '+W.rbad:''}`);
  bad+=nbad;
  console.log(n.padEnd(10),`tubes ${TE.tubes.length/TS} points ${TE.points.length/PS} |`,line.join(' | '),nbad?'BAD':'ok');
}
process.exit(bad?1:0);

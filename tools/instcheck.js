// node instcheck.js [preset,...] : the quantised instance sets (API 9) against the core's
// float placements, every instance: each decoded instance (VerdantOutput.decodeInstance) is
// matched to the nearest unused core instance (position and axes), and the worst errors
// are printed per preset: position (mm), turn (degrees), scale (relative), AO, colour,
// sway, flutter, phase, order, times (days), bend (direction, and curvature over its set's
// largest), crop move (mm), life (days: the years each shows, API 11; the gone ones
// included), anchor tube (growing tips: wrong ones counted). Leaves' bend is
// dropped by design (reported as the largest dropped, degrees). Exit 1 past tolerance.
const vm=require('vm'),fs=require('fs'),path=require('path');
const S=path.join(__dirname,'..','src')+'/';
const ctx={performance:{now:()=>0},console,TextEncoder,Float32Array,Uint8Array,Uint16Array,Int16Array,Uint32Array,DataView};ctx.globalThis=ctx;ctx.self=ctx;vm.createContext(ctx);
for(const f of ['verdant-core.js','verdant-params.js','verdant-presets.js','verdant-output.js'])vm.runInContext(fs.readFileSync(S+f,'utf8'),ctx,{filename:f});
const C=ctx.VerdantCore,O=ctx.VerdantOutput,PRE=vm.runInContext('PRESETS',ctx);
// INST_OVER='{"ontogenyAge":0.5}' etc.: flat parameters over every preset
const OVER=process.env.INST_OVER?JSON.parse(process.env.INST_OVER):{};
const tcl=(v)=>v<=-1?-2:v>=1e6?3:v;
const names=process.argv[2]?process.argv[2].split(','):Object.keys(PRE);
const TOL={posMm:1,turnDeg:0.05,scale:1e-3,ao:0.003,color:0.003,sway:0.02,flutter:0.003,phase:0.001,order:0.026,days:1,bendDir:0.012,bendRel:1e-5,loadMm:0.01};
let bad=0;
for(const n of names){
  const flat={...C.DEFAULTS,...PRE[n],...OVER};let res;
  try{res=C.generatePlant(flat);}catch(e){console.log(n.padEnd(10),'THROWS',e.message);continue;}
  // the core's placements before packPlant takes them
  const core=[];let leafBend=0;
  for(const [k,timed] of [['leafSets',1],['leafSetsGone',1],['clusterSets',0],['reproSets',1]])for(const st0 of res[k]||[])for(const st of [st0,st0.gone])if(st)for(let j=0;j<st.n;j++){
    const I=st.inst.slice(j*22,j*22+22);
    core.push({I,tl:st.timeline&&st.timeline.length?st.timeline.slice(j*4,j*4+4):null,lo:st.lo?st.lo.slice(j*3,j*3+3):null,leaf:k.startsWith('leafSets'),used:false,
      life:st.life?[st.life[2*j],st.life[2*j+1]]:[0,Infinity],anchor:st.anchor&&st.anchor[j]>=0?st.anchor[j]:-1});
    if(k==='leafSets')leafBend=Math.max(leafBend,I[14]);
  }
  const cell=0.01,grid=new Map(),key=(p)=>p.map(v=>Math.floor(v/cell)).join(',');
  for(const c of core){const kk=key(c.I.slice(0,3));(grid.get(kk)||grid.set(kk,[]).get(kk)).push(c);}
  const {plant}=O.packPlant(C,res,{},new Set(),flat);
  const W={pos:0,turn:0,scale:0,ao:0,color:0,sway:0,flutter:0,phase:0,order:0,days:0,bendDir:0,bend:0,load:0,life:0,anchor:0};let N=0,bytes=0,old=0,miss=0;
  const L=(v)=>Math.hypot(v[0],v[1],v[2]),D=(a,b)=>L([a[0]-b[0],a[1]-b[1],a[2]-b[2]]);
  for(const set of plant.instanceSets){
    bytes+=set.instances.byteLength+(set.life?set.life.byteLength:0)+(set.timeline?set.timeline.byteLength:0)+(set.bend?set.bend.byteLength:0)+(set.loadOffset?set.loadOffset.byteLength:0);
    old+=set.count*(22+(set.timelineMin?4:0)+(plant.cropLoad?3:0))*4;
    for(let i=0;i<set.count;i++){
      const d=O.decodeInstance(set,i);N++;
      const c0=d.pos.map(v=>Math.floor(v/cell));let best=null,be=Infinity;
      for(let a=-1;a<=1;a++)for(let b=-1;b<=1;b++)for(let e=-1;e<=1;e++)for(const c of grid.get([c0[0]+a,c0[1]+b,c0[2]+e].join(','))||[]){
        if(c.used)continue;const I=c.I,s=L(I.slice(9,12))||1;
        let err=D(d.pos,I.slice(0,3))+D(d.Z,I.slice(9,12))/s+D(d.X,I.slice(3,6))/s;
        // (a flower and a fruit, or this year's and next year's, can share a place)
        if(d.timeline&&c.tl)for(let k=0;k<4;k++)err+=Math.abs(d.timeline[k]-tcl(c.tl[k]));
        if(!c.leaf)err+=Math.abs(d.bend[2]-I[14]);
        // (a node's foliage in pieces over its years: the same place, other years)
        for(let k=0;k<2;k++)err+=d.life[k]===c.life[k]?0:isFinite(d.life[k])&&isFinite(c.life[k])?Math.abs(d.life[k]-c.life[k]):1e3;
        if(err<be){be=err;best=c;}}
      if(!best){miss++;continue;}
      best.used=true;const I=best.I,s=L(I.slice(9,12));
      W.pos=Math.max(W.pos,D(d.pos,I.slice(0,3))*1000);
      if(s>0)for(const [a,o] of [[d.X,3],[d.Y,6],[d.Z,9]]){const u=I.slice(o,o+3);const cs=(a[0]*u[0]+a[1]*u[1]+a[2]*u[2])/(L(a)*L(u));W.turn=Math.max(W.turn,Math.acos(Math.min(1,cs))*180/Math.PI);}
      W.scale=Math.max(W.scale,s>0?Math.abs(d.scale/s-1):d.scale);
      W.up=Math.max(W.up||0,Math.abs(d.normalUp-I[15]));
      W.ao=Math.max(W.ao,Math.abs(d.ao-I[18]));W.color=Math.max(W.color,Math.abs(d.color-I[16]));
      W.sway=Math.max(W.sway,Math.abs(d.sway-I[19]));W.flutter=Math.max(W.flutter,Math.abs(d.flutter-I[20]));
      W.phase=Math.max(W.phase,Math.abs(d.phase-I[21]));W.order=Math.max(W.order,Math.abs(d.order-I[17]));
      if(d.timeline&&best.tl)for(let k=0;k<4;k++){const t=tcl(best.tl[k]);W.days=Math.max(W.days,Math.abs(d.timeline[k]-t)*365);}
      if(!best.leaf&&I[14]>0){W.bendDir=Math.max(W.bendDir,Math.abs(d.bend[0]-I[12]),Math.abs(d.bend[1]-I[13]));W.bend=Math.max(W.bend,Math.abs(d.bend[2]-I[14])/(set.bendMax||1));}
      if(best.lo)W.load=Math.max(W.load,D(d.loadOffset,best.lo)*1000);
      for(let k=0;k<2;k++){const a=d.life[k],b=best.life[k];W.life=Math.max(W.life,a===b?0:Math.abs(a-b)*365);}
      if(d.anchorTube!==best.anchor)W.anchor++;
    }
  }
  const unused=core.filter(c=>!c.used).length;
  const fails=[];const chk=(v,t,nm)=>{if(v>t)fails.push(nm);};
  chk(W.pos,TOL.posMm,'pos');chk(W.turn,TOL.turnDeg,'turn');chk(W.scale,TOL.scale,'scale');chk(W.ao,TOL.ao,'ao');chk(W.color,TOL.color,'color');chk(W.sway,TOL.sway,'sway');
  chk(W.flutter,TOL.flutter,'flutter');chk(W.order,TOL.order,'order');chk(W.days,TOL.days,'days');chk(W.bendDir,TOL.bendDir,'bendDir');chk(W.bend,TOL.bendRel,'bend');chk(W.load,TOL.loadMm,'load');chk(W.life,TOL.days,'life');chk(W.anchor,0,'anchorTube');chk(W.up||0,1e-6,'normalUp');
  if(miss||unused||N!==core.length)fails.push(`count ${N}/${core.length} miss ${miss} unused ${unused}`);
  if(fails.length)bad++;
  console.log(n.padEnd(10),String(N).padStart(7),'inst',(bytes/1024).toFixed(0).padStart(6)+' KB (was '+(old/1024).toFixed(0)+')',
    'pos',W.pos.toFixed(3)+'mm','turn',W.turn.toFixed(4)+'°','scale',W.scale.toExponential(1),'ao',W.ao.toFixed(4),'col',W.color.toFixed(4),'sway',W.sway.toFixed(4),'flut',W.flutter.toFixed(4),
    'phase',W.phase.toExponential(1),'ord',W.order.toFixed(3),'days',W.days.toFixed(2),'bend',W.bendDir.toFixed(4)+'/'+W.bend.toExponential(1),'load',W.load.toFixed(4)+'mm','life',W.life.toFixed(2)+'d','anchors wrong',W.anchor,
    'leafBendDropped',(leafBend*180/Math.PI).toFixed(2)+'°',fails.length?'FAIL '+fails.join(' '):'ok');
}
process.exit(bad?1:0);

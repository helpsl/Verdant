// node instplay.js [preset,...] : growth playback of the instances (leaves, needles,
// juvenile foliage, flowers and fruit). The plant made at AGE_TOP (default 1), played back
// at each of AGES (default 0.25, 0.5, 0.75): its instances shown then (their life, gone
// ones included: st.gone, leafSetsGone), against the plant made at that age, instance by
// instance, paired by origin (the core's debug tags, hooks.instTags: axis, node or site,
// slot; never output). Instances with no life (flowers and fruit, for now) count as
// always shown. Per kind (L leaves, N needles, J juvenile foliage, F flowers and fruit):
//   young   the young plant's instances
//   only    ...that the old plant doesn't show then (missing from playback)
//   extra   the old plant's shown then that the young plant lacks (shown wrongly)
//   moved   paired, placed elsewhere (more than 1 mm; worst in mm)
//   size    paired, another size after the set-wide size for the age (leafMul, a
//           uniform: mix(0.38, 1, age); leaves and juvenile leaves only) (more than 1 %; worst ratio)
//   tmpl    paired, another template (shape baked into it)
//   time    paired, another season timeline (more than a day)
//   ao      paired, the mean AO difference (the light it is shaded by)
// and the meshes beside the instances (leaves, reproductive: vertices), which playback
// of fixed instances can't reach. TAG_OVER: flat parameters over every preset (default
// {"clusterSizeRatio":0}: clusters are cut at the age).
const vm=require('vm'),fs=require('fs'),path=require('path');
const S=path.join(__dirname,'..','src')+'/';
const ctx={performance:{now:()=>0},console,TextEncoder,Float32Array,Uint8Array,Uint16Array,Int16Array,Uint32Array,DataView};ctx.globalThis=ctx;ctx.self=ctx;vm.createContext(ctx);
for(const f of ['verdant-core.js','verdant-params.js','verdant-presets.js'])vm.runInContext(fs.readFileSync(S+f,'utf8'),ctx,{filename:f});
const C=ctx.VerdantCore,PRE=vm.runInContext('PRESETS',ctx);
const OVER=process.env.TAG_OVER?JSON.parse(process.env.TAG_OVER):{clusterSizeRatio:0};
const ages=(process.env.AGES||'0.25,0.5,0.75').split(',').map(Number),top=Number(process.env.AGE_TOP||1);
const names=process.argv[2]?process.argv[2].split(','):Object.keys(PRE);
const IS=22;
// a template's signature: its vertex count and first vertices
const sig=(st)=>{const t=st.tmpl;if(!t)return '?';const p=t.pos||[];let h=t.count+':';for(let i=0;i<Math.min(12,p.length);i++)h+=(+p[i]).toFixed(4)+',';return h;};
function collect(res,withGone){
  const m=new Map();let untagged=0,gone=0;
  for(const k of withGone?['leafSets','leafSetsGone','reproSets']:['leafSets','reproSets'])for(const st0 of res[k]||[]){
    const s=sig(st0);
    for(const st of [st0,withGone&&st0.gone])if(st)for(let j=0;j<st.n;j++){
      const id=st.ids&&st.ids[j];if(!id){untagged++;continue;}
      const I=st.inst.slice(j*IS,j*IS+IS);
      if(st!==st0)gone++;
      if(!m.has(id))m.set(id,[]);
      // (one origin can be drawn in pieces over its years: a node's foliage before, while
      // and after its side shoots stand)
      m.get(id).push({anchor:st.anchor&&st.anchor[j]>=0?st.anchor[j]:-1,kind:id[0],pos:[I[0],I[1],I[2]],len:Math.hypot(I[9],I[10],I[11]),ao:I[18],sig:s,tl:st.timeline&&st.timeline.length?st.timeline.slice(j*4,j*4+4):null,
        life:st.life?[st.life[2*j],st.life[2*j+1]]:[-Infinity,Infinity]});
    }
  }
  return {m,untagged,gone};
}
// a tube's growing tip at x (TubeSet's rule 3), from the core's floats; an anchored
// instance (InstanceSet.anchorTube) moves by tip(x) - tip(age)
const TS=6+2*6+5;
function tipAt(tb,ti,x){const T=tb.tubes,P=tb.points,first=T[ti*8],cnt=T[ti*8+1];let k=first;while(k+1<first+cnt&&P[(k+1)*TS+6]<=x)k++;
  const p=(i)=>[P[i*TS],P[i*TS+1],P[i*TS+2]];if(k+1>=first+cnt||P[k*TS+6]>x)return p(k);const f0=P[k*TS+6],f1=P[(k+1)*TS+6],g=f1>f0?Math.min(1,Math.max(0,(x-f0)/(f1-f0))):1;const a=p(k),b=p(k+1);return a.map((v,i)=>v+(b[i]-v)*g);}
const meshV=(res)=>({leaves:res.leaves?res.leaves.count:0,repro:res.repro?res.repro.count:0});
for(const n of names){
  const base={...C.DEFAULTS,...PRE[n],...OVER};
  const E=C.generatePlant({...base,ontogenyAge:top},{instTags:true}),cE=collect(E,true),mvE=meshV(E);
  const Y=Math.max(0.05,base.yearsToMaturity),ageOf=(a)=>Math.min(1,Math.max(0.08,a)),mul=(a)=>0.38+0.62*ageOf(a);
  const out=[`${n.padEnd(10)} old: ${cE.m.size} inst (${cE.gone} gone by its age)${cE.untagged?` (+${cE.untagged} untagged)`:''}, mesh verts leaves ${mvE.leaves} repro ${mvE.repro}`];
  for(const a of ages){
    const G=C.generatePlant({...base,ontogenyAge:a},{instTags:true}),cG=collect(G),mvG=meshV(G);
    const x=ageOf(a)*Y,shows=(e)=>e.life[0]<=x&&x<e.life[1],k=mul(a)/mul(top);
    const by=new Map();
    const row=(k)=>by.get(k)||by.set(k,{young:0,only:0,extra:0,moved:0,mm:0,size:0,ratio:1,tmpl:0,time:0,aoN:0,aoD:0}).get(k);
    for(const [id,es] of cE.m)for(const e of es)if(shows(e)&&!cG.m.has(id))row(e.kind).extra++;
    for(const [id,gs] of cG.m){
      const g=gs[0],r=row(g.kind);r.young++;
      const es=cE.m.get(id),e=es&&es.find(shows);if(!e){r.only++;continue;}
      let ep=e.pos;
      if(e.anchor>=0){const a=tipAt(E.tubes,e.anchor,x),b=tipAt(E.tubes,e.anchor,E.tubes.age);ep=ep.map((v,i)=>v+a[i]-b[i]);}
      const d=Math.hypot(ep[0]-g.pos[0],ep[1]-g.pos[1],ep[2]-g.pos[2])*1000;
      if(d>1){r.moved++;r.mm=Math.max(r.mm,d);}
      const q=g.len/Math.max(1e-9,e.len*(e.kind==='F'||e.kind==='N'?1:k));   // (a needle instance is its shoot's segment: never scaled; its needles' length is in the template)if(Math.abs(q-1)>0.01){r.size++;if(Math.abs(Math.log(q))>Math.abs(Math.log(r.ratio)))r.ratio=q;}
      r.aoN++;r.aoD+=Math.abs(e.ao-g.ao);
      if(e.sig!==g.sig)r.tmpl++;
      if(e.tl&&g.tl&&e.tl.some((v,i)=>Math.abs(v-g.tl[i])*365>1))r.time++;
    }
    const parts=[...by].sort().map(([k,r])=>`${k} ${r.young}: only ${r.only} extra ${r.extra} moved ${r.moved}${r.moved?` (${r.mm.toFixed(0)}mm)`:''} size ${r.size}${r.size?` (x${r.ratio.toFixed(2)})`:''} tmpl ${r.tmpl} time ${r.time} ao ${r.aoN?(r.aoD/r.aoN).toFixed(3):'-'}`);
    out.push(`  @${a}: ${parts.join(' | ')||'none'}${cG.untagged?` | untagged ${cG.untagged}`:''} | mesh verts leaves ${mvG.leaves} repro ${mvG.repro}`);
  }
  console.log(out.join('\n'));
}

// node instplay.js [preset,...] : growth playback of the instances (leaves, needles,
// juvenile foliage, flowers and fruit). The plant made at AGE_TOP (default 1) against the
// plant made at each of AGES (default 0.25, 0.5, 0.75), instance by instance, paired by
// origin (the core's debug tags, hooks.instTags: axis, node or site, slot; never output).
// Per kind (L leaves, N needles, J juvenile foliage, F flowers and fruit) at each age:
//   young   the young plant's instances
//   only    ...that the old plant has no instance for (playback can't show them)
//   moved   paired, placed elsewhere (more than 1 mm; worst in mm)
//   size    paired, another size (more than 1 %; worst ratio)
//   tmpl    paired, another template (shape baked into it)
//   time    paired, another season timeline (more than a day)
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
function collect(res){
  const m=new Map();let untagged=0;
  for(const k of ['leafSets','reproSets'])for(const st of res[k]||[]){
    const s=sig(st);
    for(let j=0;j<st.n;j++){
      const id=st.ids&&st.ids[j];if(!id){untagged++;continue;}
      const I=st.inst.slice(j*IS,j*IS+IS);
      m.set(id,{kind:id[0],pos:[I[0],I[1],I[2]],len:Math.hypot(I[9],I[10],I[11]),sig:s,tl:st.timeline&&st.timeline.length?st.timeline.slice(j*4,j*4+4):null});
    }
  }
  return {m,untagged};
}
const meshV=(res)=>({leaves:res.leaves?res.leaves.count:0,repro:res.repro?res.repro.count:0});
for(const n of names){
  const base={...C.DEFAULTS,...PRE[n],...OVER};
  const E=C.generatePlant({...base,ontogenyAge:top},{instTags:true}),cE=collect(E),mvE=meshV(E);
  const out=[`${n.padEnd(10)} old: ${cE.m.size} inst${cE.untagged?` (+${cE.untagged} untagged)`:''}, mesh verts leaves ${mvE.leaves} repro ${mvE.repro}`];
  for(const a of ages){
    const G=C.generatePlant({...base,ontogenyAge:a},{instTags:true}),cG=collect(G),mvG=meshV(G);
    const by=new Map();
    const row=(k)=>by.get(k)||by.set(k,{young:0,only:0,moved:0,mm:0,size:0,ratio:1,tmpl:0,time:0}).get(k);
    for(const [id,g] of cG.m){
      const r=row(g.kind);r.young++;
      const e=cE.m.get(id);if(!e){r.only++;continue;}
      const d=Math.hypot(e.pos[0]-g.pos[0],e.pos[1]-g.pos[1],e.pos[2]-g.pos[2])*1000;
      if(d>1){r.moved++;r.mm=Math.max(r.mm,d);}
      const q=g.len/Math.max(1e-9,e.len);if(Math.abs(q-1)>0.01){r.size++;if(Math.abs(Math.log(q))>Math.abs(Math.log(r.ratio)))r.ratio=q;}
      if(e.sig!==g.sig)r.tmpl++;
      if(e.tl&&g.tl&&e.tl.some((v,i)=>Math.abs(v-g.tl[i])*365>1))r.time++;
    }
    const parts=[...by].sort().map(([k,r])=>`${k} ${r.young}: only ${r.only} moved ${r.moved}${r.moved?` (${r.mm.toFixed(0)}mm)`:''} size ${r.size}${r.size?` (x${r.ratio.toFixed(2)})`:''} tmpl ${r.tmpl} time ${r.time}`);
    out.push(`  @${a}: ${parts.join(' | ')||'none'}${cG.untagged?` | untagged ${cG.untagged}`:''} | mesh verts leaves ${mvG.leaves} repro ${mvG.repro}`);
  }
  console.log(out.join('\n'));
}

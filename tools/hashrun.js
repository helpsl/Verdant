// node hashrun.js gen.js presets.json  -> one line per preset: name sha1 of every output buffer
// (meshes, and every instance set: templates at each level, placements, timelines)
const fs=require('fs'), crypto=require('crypto');
const src=fs.readFileSync(process.argv[2],'utf8');
const presets=JSON.parse(fs.readFileSync(process.argv[3],'utf8'));
const only=process.argv[4]?process.argv[4].split(','):null;
const performance={now:()=>0};
// HASH_SEASON=1: leaves expanded at the plant's season (no keyed colours: spruce fits in
// memory); only for generators that take the season (both sides must)
const atSeason=process.env.HASH_SEASON==='1';
const run=new Function('performance','presets','only','atSeason',src+`
const rows=[];
for (const [name,p] of Object.entries(presets)) {
  if (only && !only.includes(name)) continue;
  const cfg={...DEFAULTS,...p};
  let res; try { res=generatePlant(cfg); } catch(e){ rows.push([name,'THROWS '+e.message]); continue; }
  const parts={};
  // every instance set as it is: its templates (each level), placements and timelines,
  // so variants and which set each instance went to are covered (and the trees too big
  // to bake still hash)
  for (const k of ['leafSets','reproSets','clusterSets']) { const S=res[k]; if(!S||!S.length) continue; parts[k]=[];
    for (const st of S) { for (const t of (st.lods||(st.tmpl&&st.tmpl.levels?[st.tmpl.wood,...st.tmpl.levels]:[st.tmpl]))) if (t) for (const f of ['pos','norm','col','uv','idx']) if (t[f]) parts[k].push(t[f]);
      for (const f of ['inst','timeline','lo']) if (st[f]) parts[k].push(st[f]); parts[k].push([st.n||0]); } }
  // the baked leaves too, where they fit (HASH_EXPAND=0 skips)
  if (process.env.HASH_EXPAND!=='0' && typeof expandLeafInstances==="function") { try { res.leaves=(atSeason?expandLeafInstances(res,cfg.season):expandLeafInstances(res)); } catch(e){ parts.leavesBaked=[['too big']]; } }
  for (const k of ['wood','leaves','repro','support']) { const b=res[k]; if(!b) continue; parts[k]=[]; for (const f of ['pos','norm','col','uv','idx']) if (b[f]) parts[k].push(b[f]); }
  rows.push([name,parts]);
}
return rows;`);
for (const [name,parts] of run(performance,presets,only,atSeason)) {
  if (typeof parts==='string') { console.log(name,parts); continue; }
  const h={};
  for (const [k,arrs] of Object.entries(parts)) { const c=crypto.createHash('sha1'); for (const a of arrs) c.update(Buffer.from(a.buffer? new Uint8Array(a.buffer,a.byteOffset,a.byteLength): new Uint8Array(new Float64Array(Array.isArray(a)&&typeof a[0]==='string'?[0]:a).buffer))); h[k]=c.digest('hex').slice(0,10); }
  console.log(name.padEnd(10), Object.entries(h).map(([k,v])=>k+':'+v).join(' '));
}

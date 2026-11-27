const fs=require('fs');const src=fs.readFileSync(process.argv[2],'utf8');const performance={now:()=>0};
const name=process.argv[3], ord=+(process.argv[4]||1);
const res=new Function('performance','name',src+';const cfg={...DEFAULTS,...PRESETS[name]};const r=generatePlant(cfg);return {cfg,r};')(performance,name);
const B=globalThis.__br;
const rows=B.filter(b=>b.order===ord && b.nodes.length>1).map(b=>{const n=b.nodes,a=n[0].pos,t=n[n.length-1].pos;const m=n[Math.floor(n.length/2)];
 const hz=Math.hypot(t[0]-a[0],t[2]-a[2]); return {baseY:+a[1].toFixed(2),tipY:+t[1].toFixed(2),len:+b.L.toFixed(2),reach:+hz.toFixed(2),
 baseDirY:+n[0].dir[1].toFixed(2),midDirY:+m.dir[1].toFixed(2),tipDirY:+n[n.length-1].dir[1].toFixed(2),dead:b.death!==Infinity,bare:b.bareFrom!==Infinity,early:!!b.early};});
rows.sort((x,y)=>x.baseY-y.baseY);
const live=rows.filter(r=>!r.dead);
console.log(name,'order',ord,'count',rows.length,'live',live.length);
const pick=live.length>14?live.filter((_,i)=>i%Math.ceil(live.length/14)===0):live;
for(const r of pick) console.log(JSON.stringify(r));
if(ord===0){const t=B.filter(b=>b.order===0);for(const b of t){const n=b.nodes;console.log('trunk top',n[n.length-1].pos.map(v=>+v.toFixed(2)).join(','))}}

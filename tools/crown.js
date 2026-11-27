// node crown.js gen.js preset '{"top-level overrides"}' '{"k":{perOrder patch}}' : leaf crown width 5-95% over height
const fs=require('fs');const src=fs.readFileSync(process.argv[2],'utf8');const performance={now:()=>0};
const name=process.argv[3], ov=JSON.parse(process.argv[4]||'{}'), po=JSON.parse(process.argv[5]||'{}');
const r=new Function('performance','name','ov','po',src+`;const base=PRESETS[name];const per=(base.perOrder||[]).map((o,i)=>po[i]?{...(o||{}),...po[i]}:o);
const x=generatePlant({...DEFAULTS,...base,perOrder:per,...ov});x.leaves=expandLeafInstances(x);return x;`)(performance,name,ov,po);
const p=r.leaves.pos;const xs=[],zs=[],ys=[];for(let i=0;i<p.length;i+=3){xs.push(p[i]);ys.push(p[i+1]);zs.push(p[i+2]);}
const q=(a,f)=>{a.sort((x,y)=>x-y);return a[Math.floor(f*(a.length-1))];};
const w=Math.max(q(xs,.95)-q(xs,.05),q(zs,.95)-q(zs,.05));const lo=q(ys,.05),hi=q(ys,.95);
let top=0;const wp=r.wood.pos;for(let i=1;i<wp.length;i+=3)top=Math.max(top,wp[i]);
console.log(name,JSON.stringify(po),'leaves',r.stats.leaves,'width',w.toFixed(1),'foliage y',lo.toFixed(1),hi.toFixed(1),'w/h',(w/(hi-lo)).toFixed(2),'tree h',top.toFixed(1));

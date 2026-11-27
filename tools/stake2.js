// node stake2.js gen_br.js '{overrides}' : tomato stems near the stake; forks; how far each live shoot strays
const fs=require('fs');const src=fs.readFileSync(process.argv[2],'utf8');const performance={now:()=>0};
const ov=JSON.parse(process.argv[3]||'{}');
const {cfg,r}=new Function('performance','ov',src+';const cfg={...DEFAULTS,...PRESETS.tomato,...ov};const r=generatePlant(cfg);return {cfg,r};')(performance,ov);
const B=globalThis.__br, off=cfg.supportOffset, H=cfg.supportHeight;
const dist=nd=>Math.hypot(nd.pos[0]-off,nd.pos[2]);
const live=B.filter(b=>b.death===Infinity);
const forks=live.filter(b=>b.parentBr&&b.parentIdx>=b.parentBr.nodes.length-1);
let mx=0; for(const b of live) for(const nd of b.nodes) mx=Math.max(mx,nd.pos[1]);
console.log('height',mx.toFixed(2),'stake',H,'live axes',live.length,'forks',forks.length);
// stems: order0 + forks; per stem: y range, max dist from stake below stake top
for(const b of [...live.filter(b=>b.order===0),...forks]){const n=b.nodes;const below=n.filter(nd=>nd.pos[1]<H);
 const near=n.filter(nd=>dist(nd)<0.05);
 console.log(' stem o'+b.order,'y',n[0].pos[1].toFixed(2)+'-'+n[n.length-1].pos[1].toFixed(2),'len',b.L.toFixed(2),'max dist below stake top',below.length?(Math.max(...below.map(dist))*100).toFixed(0)+'cm':'-','within 5cm up to',near.length?Math.max(...near.map(nd=>nd.pos[1])).toFixed(2):'-');}
// how much of all live wood above 0.3 m lies within 10 cm of the stake
let n10=0,nt=0; for(const b of live) for(const nd of b.nodes) if(nd.pos[1]>0.3){nt++; if(dist(nd)<0.1)n10++;}
console.log('wood nodes above 0.3m within 10cm of stake',(100*n10/nt).toFixed(0)+'%','leaves',r.stats.leaves);

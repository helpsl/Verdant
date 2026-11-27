// node table.js gen.js name -> one JSON line of geometry numbers
const fs=require('fs');const src=fs.readFileSync(process.argv[2],'utf8');const performance={now:()=>0};
const name=process.argv[3];
const {cfg,res}=new Function('performance','name',src+';const cfg={...DEFAULTS,...PRESETS[name]};const res=generatePlant(cfg);if(typeof expandLeafInstances==="function")res.leaves=expandLeafInstances(res);return {cfg,res};')(performance,name);
const bb=m=>{const p=m.pos;if(!p.length)return null;const a=[1e9,1e9,1e9,-1e9,-1e9,-1e9];for(let i=0;i<p.length;i+=3)for(let j=0;j<3;j++){a[j]=Math.min(a[j],p[i+j]);a[j+3]=Math.max(a[j+3],p[i+j]);}return a.map(v=>+v.toFixed(2));};
const comps=m=>{const n=m.pos.length/3,par=new Int32Array(n).map((_,i)=>i);const f=x=>{while(par[x]!==x){par[x]=par[par[x]];x=par[x];}return x;};
 for(let i=0;i<m.idx.length;i+=3){const a=f(m.idx[i]),b=f(m.idx[i+1]),c=f(m.idx[i+2]);par[b]=a;par[f(c)]=a;}
 const box={};for(let i=0;i<n;i++){const k=f(i);const b=box[k]||(box[k]=[1e9,1e9,1e9,-1e9,-1e9,-1e9]);for(let j=0;j<3;j++){b[j]=Math.min(b[j],m.pos[i*3+j]);b[j+3]=Math.max(b[j+3],m.pos[i*3+j]);}}
 return Object.values(box).map(b=>({s:Math.max(b[3]-b[0],b[4]-b[1],b[5]-b[2]),y:(b[1]+b[4])/2,ylo:b[1]}));};
const out={name};
const w=bb(res.wood),l=bb(res.leaves);
if(w)out.wood={w:+Math.max(w[3]-w[0],w[5]-w[2]).toFixed(2),h:w[4],minY:w[1]};
if(l)out.leaves={w:+Math.max(l[3]-l[0],l[5]-l[2]).toFixed(2),h:l[4],minY:l[1]};
if(res.support&&res.support.pos.length){const s=bb(res.support);out.supportTop=s[4];}
if(res.repro.pos.length){const c=comps(res.repro).filter(c=>c.s>0.005);const big=c.filter(x=>x.s>=0.02);
 const q=(a,p)=>a.length?+a[Math.floor(p*(a.length-1))].toFixed(3):null;
 const ss=c.map(x=>x.s).sort((a,b)=>a-b),yy=c.map(x=>x.y).sort((a,b)=>a-b);
 const hist={};for(const x of ss){const k=Math.round(x*100);hist[k]=(hist[k]||0)+1;}
 out.repro={parts:c.length,size_cm_hist:hist,centreY:{min:q(yy,0),p10:q(yy,0.1),p50:q(yy,0.5),p90:q(yy,0.9),max:q(yy,1)},lowestPartY:+Math.min(...c.map(x=>x.ylo)).toFixed(3)};}
out.top={h:Math.max(w?w[4]:0,l?l[4]:0)};
console.log(JSON.stringify(out));

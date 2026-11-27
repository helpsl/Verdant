const fs=require('fs');const src=fs.readFileSync(process.argv[2],'utf8');const performance={now:()=>0};
const name=process.argv[3], buf=process.argv[4]||'repro', minS=+(process.argv[5]||0.1);
const res=new Function('performance','name',src+';const r=generatePlant({...DEFAULTS,...PRESETS[name]});if(typeof expandLeafInstances==="function")r.leaves=expandLeafInstances(r);return r;')(performance,name);
const m=res[buf],n=m.pos.length/3,par=new Int32Array(n).map((_,i)=>i);const f=x=>{while(par[x]!==x){par[x]=par[par[x]];x=par[x];}return x;};
for(let i=0;i<m.idx.length;i+=3){const a=f(m.idx[i]),b=f(m.idx[i+1]),c=f(m.idx[i+2]);par[b]=a;par[f(c)]=a;}
const box={};for(let i=0;i<n;i++){const k=f(i);const b=box[k]||(box[k]=[1e9,1e9,1e9,-1e9,-1e9,-1e9,0]);b[6]++;for(let j=0;j<3;j++){b[j]=Math.min(b[j],m.pos[i*3+j]);b[j+3]=Math.max(b[j+3],m.pos[i*3+j]);}}
const rows=Object.values(box).map(b=>({s:Math.max(b[3]-b[0],b[4]-b[1],b[5]-b[2]),ylo:b[1],yhi:b[4],v:b[6]})).filter(r=>r.s>=minS).sort((a,b)=>a.ylo-b.ylo);
for(const r of rows.slice(0,40)) console.log(name,buf,'size',r.s.toFixed(2),'y',r.ylo.toFixed(2),'-',r.yhi.toFixed(2),'verts',r.v);
console.log(name,buf,'parts >=',minS,':',rows.length);

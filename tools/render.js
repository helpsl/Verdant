// node render.js <html> <preset> <out.png> [jsonOverrides] [yawDeg] [pitchDeg]
// Software z-buffer render of wood+leaves+repro with vertex colours and a sun term; PNG via zlib.
const fs=require('fs'), zlib=require('zlib');
const [file,preset,out,ovr,yawS,pitchS]=process.argv.slice(2);
const html=fs.readFileSync(file,'utf8');
// the generator: its own script blocks (since the worker split), else the old page script
const blk=(id)=>html.includes('<script id="'+id+'">')?html.split('<script id="'+id+'">')[1].split('</script>')[0]:'';
const js=html.includes('<script id="verdant-core">')?['verdant-core','verdant-params','verdant-presets'].map(blk).join('\n;\n'):html.split('<script>')[1].split('</script>')[0].split('// 5. PURE WEBGL2 RENDERER')[0];
// LOD=n draws every leaf template at level n; LOD=auto picks each leaf's level by its size
// in this view, as the page does (BLADE_LOD_PX)
const M=new Function('performance',js+'; return {generatePlant, expand: typeof expandLeafInstances==="function" ? expandLeafInstances : null, DEFAULTS, PRESETS, clusters: typeof expandClusterInstances==="function" ? expandClusterInstances : null, repro: typeof expandReproInstances==="function" ? {expandReproInstances, flattenSeason, concatMesh} : null, PXR: typeof BLADE_LOD_PX==="number" ? BLADE_LOD_PX : 4};')({now:()=>0});
const cfg={...M.DEFAULTS,...M.PRESETS[preset],...(ovr?JSON.parse(ovr):{})};
const r=M.generatePlant(cfg); const sets0=r.leafSets, leaves0=r.leaves;
// as at the plant's season (the kept mesh): leaves' colours then and fallen ones left out,
// flowers and fruit made as instances baked in, growing stalks at their size
const atS=r.season!=null;
const fitLeaves=(r,max=2e7)=>{const S=r.leafSets||[];const t=(k)=>S.reduce((a,s)=>a+s.n*((s.lods&&s.lods[k])||s.tmpl).idx.length/3,0);const nv=(k)=>S.reduce((a,s)=>a+s.n*((s.lods&&s.lods[k])||s.tmpl).count,0);let k=0;while(k<3&&(t(k)>max||nv(k)>max))k++;if(k){for(const s of S)if(s.lods&&s.lods[k])s.tmpl=s.lods[k];if(typeof console!=='undefined')console.error('(leaves baked at level '+k+': '+Math.round(t(0)/1e6)+'M triangles at full detail)');}return k;};
if(M.expand&&!process.env.LOD) fitLeaves(r);   // (a tree too big to bake whole: its leaves at a coarser level)
if(M.expand) r.leaves=atS?M.expand(r,r.season):M.expand(r);
if(atS&&M.repro){r.repro=M.repro.flattenSeason(r.repro,r.season,r.seasonKeys);if(r.reproSets&&r.reproSets.length)r.repro=M.repro.concatMesh(r.repro,M.repro.expandReproInstances(r,r.season));}
// twig clusters: their wood and foliage baked in (foliage at a coarser level when too big)
if(M.clusters&&r.clusterSets&&r.clusterSets.length&&M.repro){const C=r.clusterSets;const t=(k)=>C.reduce((a,s)=>a+s.n*(s.tmpl.levels[k]||s.tmpl.levels[0]).count,0);let k=0;while(k<3&&t(k)>2e7)k++;if(k){for(const s of C)s.tmpl={...s.tmpl,levels:[s.tmpl.levels[k],...s.tmpl.levels.slice(1)]};console.error('(cluster foliage baked at level '+k+')');}const cl=M.clusters(r);r.wood=M.repro.concatMesh(r.wood,cl.wood);r.leaves=M.repro.concatMesh(r.leaves,atS?M.repro.flattenSeason(cl.leaves,r.season,r.seasonKeys):cl.leaves);}
const W=900,H=900, img=new Float32Array(W*H*3), zb=new Float32Array(W*H).fill(1e9);
for(let i=0;i<W*H;i++){const t=Math.floor(i/W)/H; img[i*3]=0.55+0.3*t;img[i*3+1]=0.65+0.25*t;img[i*3+2]=0.8+0.1*t;}
const yaw=(+yawS||35)*Math.PI/180, pit=(+pitchS||12)*Math.PI/180;
const meshes=[r.wood,r.leaves,r.repro].concat(r.support?[r.support]:[]);
let mn=[1e9,1e9,1e9],mx=[-1e9,-1e9,-1e9];
for(const m of meshes)for(let i=0;i<m.pos.length;i+=3)for(let k=0;k<3;k++){mn[k]=Math.min(mn[k],m.pos[i+k]);mx[k]=Math.max(mx[k],m.pos[i+k]);}
if(process.env.LOD&&M.expand){const ext0=Math.max(mx[0]-mn[0],mx[1]-mn[1],mx[2]-mn[2])*0.6+0.05;const sets=[];let drawn=0;
 for(const st of sets0){if(!st.lodRows){sets.push(st);drawn+=st.tmpl.idx.length/3*st.n;continue;}const parts=st.lods.map(t=>({tmpl:t,inst:[],n:0}));
  for(let j=0;j<st.n;j++){const o=j*22;let L;if(process.env.LOD==='auto'){const px=Math.hypot(st.inst[o+9],st.inst[o+10],st.inst[o+11])/ext0*W/2;L=st.lods.length-1;while(L>0&&st.lodRows[L]*M.PXR<px)L--;}else L=Math.min(+process.env.LOD,st.lods.length-1);
   parts[L].inst.push(...st.inst.slice(o,o+22));parts[L].n++;}
  for(const q of parts){sets.push(q);drawn+=q.tmpl.idx.length/3*q.n;}}
 r.leaves=atS?M.expand({leaves:leaves0,leafSets:sets,seasonKeys:r.seasonKeys},r.season):M.expand({leaves:leaves0,leafSets:sets});meshes[1]=r.leaves;console.log('leaf triangles drawn',drawn);}
const ctr=[(mn[0]+mx[0])/2,(mn[1]+mx[1])/2,(mn[2]+mx[2])/2], ext=Math.max(mx[0]-mn[0],mx[1]-mn[1],mx[2]-mn[2])*0.6+0.05;
const cy=Math.cos(yaw),sy=Math.sin(yaw),cp=Math.cos(pit),sp=-Math.sin(pit);
const view=(p)=>{let x=p[0]-ctr[0],y=p[1]-ctr[1],z=p[2]-ctr[2];const x1=cy*x-sy*z,z1=sy*x+cy*z;const y2=cp*y-sp*z1,z2=sp*y+cp*z1;return [W/2+x1/ext*W/2, H/2-y2/ext*H/2, z2];};
const sun=[0.4,0.8,0.45];const sl=Math.hypot(...sun);sun.forEach((v,i)=>sun[i]=v/sl);
// ground
for(const m of meshes){const P=m.pos,N=m.norm,C=m.col,I=m.idx,A=m.ao;
 for(let t=0;t<I.length;t+=3){const ids=[I[t],I[t+1],I[t+2]];const v=ids.map(i=>view([P[i*3],P[i*3+1],P[i*3+2]]));
  const x0=Math.max(0,Math.floor(Math.min(v[0][0],v[1][0],v[2][0]))),x1=Math.min(W-1,Math.ceil(Math.max(v[0][0],v[1][0],v[2][0])));
  const y0=Math.max(0,Math.floor(Math.min(v[0][1],v[1][1],v[2][1]))),y1=Math.min(H-1,Math.ceil(Math.max(v[0][1],v[1][1],v[2][1])));
  const den=(v[1][1]-v[2][1])*(v[0][0]-v[2][0])+(v[2][0]-v[1][0])*(v[0][1]-v[2][1]); if(Math.abs(den)<1e-9)continue;
  for(let y=y0;y<=y1;y++)for(let x=x0;x<=x1;x++){const px=x+0.5,py=y+0.5;
   const a=((v[1][1]-v[2][1])*(px-v[2][0])+(v[2][0]-v[1][0])*(py-v[2][1]))/den,b=((v[2][1]-v[0][1])*(px-v[2][0])+(v[0][0]-v[2][0])*(py-v[2][1]))/den,c=1-a-b;
   if(a<0||b<0||c<0)continue;const z=a*v[0][2]+b*v[1][2]+c*v[2][2];const o=y*W+x;if(z>=zb[o])continue;zb[o]=z;
   const w=[a,b,c];let n=[0,0,0],col=[0,0,0],ao=0;for(let k=0;k<3;k++){const i=ids[k];for(let q=0;q<3;q++){n[q]+=w[k]*N[i*3+q];col[q]+=w[k]*C[i*3+q];}ao+=w[k]*(A?A[i]:1);}
   const nl=Math.hypot(...n)||1;const d=Math.abs((n[0]*sun[0]+n[1]*sun[1]+n[2]*sun[2])/nl);const sh=(0.35+0.75*d)*(0.55+0.45*ao);
   for(let q=0;q<3;q++)img[o*3+q]=col[q]*sh;}}}
const raw=Buffer.alloc((W*3+1)*H);for(let y=0;y<H;y++){raw[y*(W*3+1)]=0;for(let x=0;x<W;x++)for(let q=0;q<3;q++)raw[y*(W*3+1)+1+x*3+q]=Math.max(0,Math.min(255,Math.round(Math.pow(Math.max(0,img[(y*W+x)*3+q]),1/1.6)*255)));}
const crc=(b)=>{let c,crcT=[];for(let n=0;n<256;n++){c=n;for(let k=0;k<8;k++)c=c&1?0xedb88320^(c>>>1):c>>>1;crcT[n]=c>>>0;}c=0xffffffff;for(const x of b)c=crcT[(c^x)&255]^(c>>>8);return (c^0xffffffff)>>>0;};
const chunk=(t,d)=>{const l=Buffer.alloc(4);l.writeUInt32BE(d.length);const td=Buffer.concat([Buffer.from(t),d]);const c=Buffer.alloc(4);c.writeUInt32BE(crc(td));return Buffer.concat([l,td,c]);};
const ih=Buffer.alloc(13);ih.writeUInt32BE(W,0);ih.writeUInt32BE(H,4);ih[8]=8;ih[9]=2;
fs.writeFileSync(out,Buffer.concat([Buffer.from([137,80,78,71,13,10,26,10]),chunk('IHDR',ih),chunk('IDAT',zlib.deflateSync(raw)),chunk('IEND',Buffer.alloc(0))]));
console.log(preset,JSON.stringify(r.stats),'extent',(mx[0]-mn[0]).toFixed(2),(mx[1]-mn[1]).toFixed(2),(mx[2]-mn[2]).toFixed(2));

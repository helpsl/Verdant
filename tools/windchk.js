// node windchk.js file.html preset : per mesh, sway (wind.x) and phase (wind.z) near the ground and at the top
const fs=require('fs');const js=fs.readFileSync(process.argv[2],'utf8').split('<script>')[1].split('</script>')[0].split('// 5. PURE WEBGL2 RENDERER')[0];
const r=new Function('performance',js+';const x=generatePlant({...DEFAULTS,...PRESETS["'+process.argv[3]+'"]});x.leaves=expandLeafInstances(x);return x;')({now:()=>0});
let H=0;for(const m of [r.wood,r.leaves,r.repro])for(let i=1;i<m.pos.length;i+=3)H=Math.max(H,m.pos[i]);
for(const k of ['wood','leaves','repro']){const m=r[k],n=m.pos.length/3;if(!n){console.log(k,'empty');continue;}
 const lo=[],hi=[];for(let i=0;i<n;i++){const y=m.pos[i*3+1];const e={y,sw:m.wind[i*3],ph:m.wind[i*3+2]};if(y<H*0.05)lo.push(e);if(y>H*0.9)hi.push(e);}
 const f=a=>a.length?`n ${a.length} sway ${Math.min(...a.map(e=>e.sw)).toFixed(2)}..${Math.max(...a.map(e=>e.sw)).toFixed(2)} phases ${new Set(a.map(e=>e.ph.toFixed(2))).size}`:'none';
 console.log(k,'| low 5%:',f(lo),'| top 10%:',f(hi));}

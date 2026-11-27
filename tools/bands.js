// node bands.js file.html preset age : share of leaf vertices in 5 height bands of the plant, and crown width per band
const fs=require('fs');const js=fs.readFileSync(process.argv[2],'utf8').split('<script>')[1].split('</script>')[0].split('// 5. PURE WEBGL2 RENDERER')[0];
const r=new Function('performance',js+';const x=generatePlant({...DEFAULTS,...PRESETS["'+process.argv[3]+'"],ontogenyAge:'+process.argv[4]+'});x.leaves=expandLeafInstances(x);return x;')({now:()=>0});
let H=0;const w=r.wood.pos;for(let i=1;i<w.length;i+=3)H=Math.max(H,w[i]);
const p=r.leaves.pos,n=p.length/3,c=[0,0,0,0,0],R=[[],[],[],[],[]];
for(let i=0;i<n;i++){const b=Math.min(4,Math.max(0,Math.floor(p[i*3+1]/H*5)));c[b]++;R[b].push(Math.hypot(p[i*3],p[i*3+2]));}
const q=a=>{if(!a.length)return 0;a.sort((x,y)=>x-y);return a[Math.floor(.9*(a.length-1))];};
console.log(process.argv[2].split('/').pop(),'H',H.toFixed(1),'leaves',r.stats.leaves,'bands low->high %',c.map(v=>(100*v/n).toFixed(0)).join(' '),'r90 m',R.map(a=>q(a).toFixed(1)).join(' '));

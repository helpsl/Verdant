// node posture.js file.html preset : per leaf, petiole elevation, mid-blade heading elevation, blade face tilt from level
const fs=require('fs');let s=fs.readFileSync(process.argv[2],'utf8').split('<script>')[1].split('</script>')[0].split('// 5. PURE WEBGL2 RENDERER')[0];
const a='          if (s === segs) break;';if(s.split(a).length!==2)throw 'anchor';
s=s.replace(a,'          if (s === Math.round(segs * (petRatio + 0.5 * (1 - petRatio)))) globalThis.__lp.push({ sd: V3.norm(startDir), d: [...d], up: [...up] });\n'+a);
globalThis.__lp=[];new Function('performance',s+';return generatePlant({...DEFAULTS,...PRESETS["'+process.argv[3]+'"]});')({now:()=>0});
const deg=x=>x*180/Math.PI, L=globalThis.__lp;
const pe=L.map(l=>deg(Math.asin(l.sd[1]))), be=L.map(l=>deg(Math.asin(l.d[1]))), ft=L.map(l=>deg(Math.acos(Math.abs(l.up[1]))));
const st=a=>{const m=a.reduce((x,y)=>x+y,0)/a.length;const sd=Math.sqrt(a.reduce((x,y)=>x+(y-m)**2,0)/a.length);return `mean ${m.toFixed(0)} sd ${sd.toFixed(0)} range ${Math.min(...a).toFixed(0)}..${Math.max(...a).toFixed(0)}`;};
console.log(process.argv[2].split('/').pop(),'leaves',L.length,'| petiole elevation',st(pe),'| mid-blade heading',st(be),'| blade face tilt from level',st(ft));

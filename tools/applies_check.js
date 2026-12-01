// node applies_check.js page.html preset: for every control the APPLIES rules disable on this preset,
// set it to a different value and check the generated plant is byte-identical (a wrong rule
// greys out a control that matters). Slow on big trees: run presets in parallel.
const crypto=require('crypto');const h=require('fs').readFileSync(process.argv[2],'utf8');const js=h.split('<script>')[1].split('</script>')[0];
// the generator: its own script blocks (since the worker split), else the old page script
const blk=(id)=>h.includes('<script id="'+id+'">')?h.split('<script id="'+id+'">')[1].split('</script>')[0]:'';
const gen=h.includes('<script id="verdant-core">')?['verdant-core','verdant-params','verdant-presets'].map(blk).join('\n;\n'):js.split('// 5. PURE WEBGL2 RENDERER')[0];
const a=js.indexOf('    const anyOrder'),b=js.indexOf('    const uiApplies');const c=js.indexOf('    const SECTIONS = ['),d=js.indexOf('];',js.indexOf('Engine Inspection',c))+2;
const P=new Function('performance',gen+';'+js.slice(a,b)+';let timeYears=0;const setTime=()=>{},liveMaterials=()=>{};'+js.slice(c,d)+';return {APPLIES,PRESETS,DEFAULTS,SECTIONS,generatePlant,expand:expandLeafInstances};')({now:()=>0});
const items={};for(const s of P.SECTIONS)for(const it of s.items)if(it.k)items[it.k]=it;
const hash=(cfg)=>{const r=P.generatePlant(cfg);r.leaves=P.expand(r);const H=crypto.createHash('sha1');
 for(const k of ['wood','leaves','repro','support'])if(r[k])for(const f of ['pos','norm','uv','col','wind','order','ao','idx'])if(r[k][f])H.update(Buffer.from(new Float64Array(r[k][f]).buffer));return H.digest('hex');};
// OVR='{"gravity":0}': overrides on the preset; KEYS='a b': only these controls; PROGRESS=1: a line per control
const name=process.argv[3];const base={...P.DEFAULTS,...P.PRESETS[name],...(process.env.OVR?JSON.parse(process.env.OVR):{})};const h0=hash(base);const bad=[];let n=0;
const only=process.env.KEYS?process.env.KEYS.split(' '):null;
for(const k of Object.keys(P.APPLIES)){if(only&&!only.includes(k))continue;if(P.APPLIES[k][0](base))continue;const it=items[k];if(!it)continue;
 let v;if(it.type==='range'){const cur=base[k]==null?it.min:base[k];v=Math.abs(cur-it.max)>1e-9?it.max:it.min;}
 else if(it.type==='select'){v=it.opts.map(o=>it.num?+o[0]:o[0]).find(x=>String(x)!==String(base[k]));}else if(it.type==='check')v=!base[k];else continue;
 n++;let hv;try{hv=hash({...base,[k]:v});}catch(e){hv='THROWS '+e.message;}if(hv!==h0)bad.push(k+'='+v);if(process.env.PROGRESS)console.log('  ',k,hv===h0?'inert':'CHANGES');}
console.log(name.padEnd(10),'disabled checked',n,bad.length?'CHANGES THE PLANT: '+bad.join(' '):'all inert');

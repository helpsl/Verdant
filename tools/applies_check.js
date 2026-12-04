// node applies_check.js page.html preset: for every control the APPLIES rules disable on this preset,
// set it to a different value and check the generated plant is byte-identical (a wrong rule
// greys out a control that matters). Slow on big trees: run presets in parallel.
const crypto=require('crypto');const PJ=require(__dirname+'/pagejs.js');
// the page's core's module (tools/verdant-node.js), and the page's own script (its
// controls), whatever the page's layout
const V=require(__dirname+'/verdant-node.js').load(process.argv[2]);const S=PJ.scripts(process.argv[2]);const js=(S.find(x=>x.name==='viewer')||S.find(x=>!x.name&&!x.plain)).text;
// (the page's script indented 4, inline, or not, page/viewer.js)
const at=(t,from)=>{const i=js.indexOf('\n    '+t,from);return i>=0?i+1:js.indexOf('\n'+t,from)+1;};
const a=at('const anyOrder'),b=at('const uiApplies');const c=at('const SECTIONS = ['),d=js.indexOf('];',js.indexOf('Engine Inspection',c))+2;
// (and the page's one-line rules the slice reads from elsewhere: playable)
const line=(t)=>{const i=at(t,0);return i>0?js.slice(i,js.indexOf('\n',i)):'';};
const P=new Function('VP','const {DEFAULTS,PRESETS,orderSettings}=VP;'+line('const playable =')+js.slice(a,b)+';let timeYears=0;const setTime=()=>{},liveMaterials=()=>{};'+js.slice(c,d)+';return {APPLIES,PRESETS,DEFAULTS,SECTIONS};')(V.params);
const items={};for(const s of P.SECTIONS)for(const it of s.items)if(it.k)items[it.k]=it;
// the plant's output (its templates by their content ids), all but its key (the
// parameters'), the build's time and the materials (drawn live: not the plant's shape)
const feed=(H,v)=>{if(v==null){H.update('n');return;}if(ArrayBuffer.isView(v)){H.update(new Uint8Array(v.buffer,v.byteOffset,v.byteLength));return;}
 if(typeof v!=='object'){H.update(typeof v+String(v));return;}if(Array.isArray(v)){H.update('['+v.length);for(const x of v)feed(H,x);return;}
 for(const k of Object.keys(v)){H.update(k);feed(H,v[k]);}};
// (a recorded organ set by its meshes at a few ages: its form's bytes hold every parameter)
const evals=(os)=>{if(os.kind!=='recorded')return os;const h=V.core.form(os.form);const e=[0.25,0.5,1].map(x=>h.evaluate(x));h.free();return e;};
const hash=(cfg)=>{const {plant}=V.build(cfg);const H=crypto.createHash('sha1');feed(H,{...plant,key:null,materials:null,stats:{...plant.stats,ms:0},organSets:plant.organSets.map(evals)});return H.digest('hex');};
// OVR='{"gravity":0}': overrides on the preset; KEYS='a b': only these controls; PROGRESS=1: a line per control
const name=process.argv[3];const base={...P.DEFAULTS,...P.PRESETS[name],...(process.env.OVR?JSON.parse(process.env.OVR):{})};
for(const k of V.params.VIEW_ONLY)delete base[k];const h0=hash(base);const bad=[];let n=0;
const only=process.env.KEYS?process.env.KEYS.split(' '):null;
for(const k of Object.keys(P.APPLIES)){if(only&&!only.includes(k))continue;if(P.APPLIES[k][0](base))continue;const it=items[k];if(!it)continue;
 let v;if(it.type==='range'){const cur=base[k]==null?it.min:base[k];v=Math.abs(cur-it.max)>1e-9?it.max:it.min;}
 else if(it.type==='select'){v=it.opts.map(o=>it.num?+o[0]:o[0]).find(x=>String(x)!==String(base[k]));}else if(it.type==='check')v=!base[k];else continue;
 n++;let hv;try{hv=hash({...base,[k]:v});}catch(e){hv='THROWS '+e.message;}if(hv!==h0)bad.push(k+'='+v);if(process.env.PROGRESS)console.log('  ',k,hv===h0?'inert':'CHANGES');}
console.log(name.padEnd(10),'disabled checked',n,bad.length?'CHANGES THE PLANT: '+bad.join(' '):'all inert');

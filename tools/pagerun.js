// node pagerun.js page.html preset[:camDist] ... : runs the whole page script, renderer included,
// against a stand-in WebGL2 and DOM (no browser needed): page errors, triangles drawn per
// frame and instances per template size. TIMEMOVE=1 [STEP=rad] times frames while orbiting.
const fs=require('fs');const html=fs.readFileSync(process.argv[2],'utf8');
const js=html.split('<script>')[1].split('</script>')[0];
const els={};const calls={draw:0,inst:0};let lastInst=[];
const any=()=>new Proxy(function(){},{get:(t,k)=>k===Symbol.toPrimitive?()=>0:k==='then'?undefined:(k in t?t[k]:(t[k]=any())),apply:()=>any(),construct:()=>any(),set:(t,k,v)=>{t[k]=v;return true;}});
const gl=new Proxy({},{get:(t,k)=>{
  if(k==='getShaderParameter'||k==='getProgramParameter')return()=>true;
  if(k==='drawElementsInstanced')return(m,c,ty,o,n)=>{lastInst.push([c/3,n]);};
  if(k==='getExtension')return()=>any();
  if(typeof k==='string'&&/^[A-Z_0-9]+$/.test(k))return 1;
  return (...a)=>any();}});
const el=(id)=>els[id]||(els[id]=new Proxy({id,textContent:'',value:'',style:{},classList:any(),dataset:{},width:1600,height:900,clientWidth:1600,clientHeight:900,children:[],options:[],
  getContext:()=>gl,addEventListener:()=>{},appendChild:()=>{},querySelectorAll:()=>[],querySelector:()=>el('q'+Math.random()),getBoundingClientRect:()=>({left:0,top:0,width:1600,height:900}),setAttribute:()=>{},removeAttribute:()=>{},focus:()=>{}},
  {get:(t,k)=>k in t?t[k]:any(),set:(t,k,v)=>{t[k]=v;return true;}}));
const document={getElementById:el,querySelector:el,querySelectorAll:()=>[],createElement:(n)=>el('new'+Math.random()),addEventListener:()=>{},body:el('body'),documentElement:el('html')};
let raf=[];const window={addEventListener:()=>{},devicePixelRatio:1,innerWidth:1600,innerHeight:900,location:{hash:''},localStorage:{getItem:()=>null,setItem:()=>{}}};
const errs=[];const consoleX={...console,error:(...a)=>errs.push(a.join(' '))};
try{
 new Function('document','window','requestAnimationFrame','console','localStorage','performance','alert','setTimeout','ResizeObserver','__expose',
  js+';initApp();__expose({state, cam, regenerate, syncUI: typeof syncUI==="function"?syncUI:null, PRESETS, DEFAULTS});')(document,window,(f)=>raf.push(f),consoleX,window.localStorage,{now:()=>0},(m)=>errs.push('alert '+m),()=>0,function(){return{observe(){}}},(o)=>{global.P=o;});
}catch(e){console.log('THROWS at load',e.stack.split('\n').slice(0,3).join(' | '));}
for(const k in els){const t=String(els[k].textContent||"")+String(els[k].innerHTML||"");if(/rror/.test(t))console.log("PAGE ERROR",k,t.slice(0,300));}
const run=(preset,dist)=>{
 if(P.PRESETS&&preset){Object.assign(P.state,P.DEFAULTS,P.PRESETS[preset]);P.regenerate();}
 if(dist)P.cam.dist=+dist;
 for(let f=0;f<3;f++){lastInst=[];const q=raf;raf=[];for(const cb of q)cb(16*(f+1));}
 const lv={};for(const[t,n]of lastInst){lv[t]=(lv[t]||0)+n;}
 console.log(preset,'dist',P.cam.dist,'drawn',els['st-drawn']&&els['st-drawn'].textContent,'| tris/instance: instances',JSON.stringify(lv),errs.length?'ERRORS '+errs.join(';'):'');
};
for(const a of process.argv.slice(3)){const [p,d]=a.split(':');run(p,d);}
if(process.env.TIMEMOVE){const t0=Date.now();const F=20;for(let f=0;f<F;f++){P.cam.yaw+=+(process.env.STEP||0.1);const q=raf;raf=[];for(const cb of q)cb(1000+16*f);}console.log('orbiting: ms per frame (CPU, incl. stub GL)',((Date.now()-t0)/F).toFixed(1));
 const t1=Date.now();for(let f=0;f<F;f++){const q=raf;raf=[];for(const cb of q)cb(5000+16*f);}console.log('still: ms per frame',((Date.now()-t1)/F).toFixed(1));}

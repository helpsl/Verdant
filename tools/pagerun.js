// node pagerun.js page.html preset[:camDist] ... : runs the whole page script, renderer included,
// against a stand-in WebGL2 and DOM (no browser needed): page errors, triangles drawn per
// frame and instances per template size. TIMEMOVE=1 [STEP=rad] times frames while orbiting.
const fs=require('fs'),path=require('path');const PS=require(__dirname+'/pagejs.js').scripts(process.argv[2]);
// every script the page runs (not type="text/plain" blocks: the worker's source), in
// order, whatever the page's layout (tools/pagejs.js)
const js=PS.filter(s=>!s.plain).map(s=>s.text).join('\n;\n');
const pageDir=path.dirname(path.resolve(process.argv[2]));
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
let raf=[];const window={addEventListener:()=>{},devicePixelRatio:1,innerWidth:1600,innerHeight:900,location:{hash:'',protocol:'http:'},localStorage:{getItem:()=>null,setItem:()=>{}}};
const errs=[];const consoleX={...console,error:(...a)=>errs.push(a.join(' '))};
// the page's own fetch (its core's module, beside it)
const fetchX=async(u)=>new Response(fs.readFileSync(path.resolve(pageDir,String(u))));
// the page's script blocks by id (the worker is made from their text)
// (inline blocks only: a script loaded from a file has no text in the page, and no id here)
for(const s of PS)if(!s.src&&s.name)el(s.name).textContent=s.text;
// Worker, Blob and URL stand-ins: the worker is a real thread (worker_threads), so it
// runs beside the page and terminate() stops a build, as in a browser
const {Worker:NodeWorker}=require('worker_threads');const blobs=new Map();let workers=0;
class BlobX{constructor(parts){this.text=parts.join('');}}
const URLX={createObjectURL:(b)=>{const u='blob:'+blobs.size;blobs.set(u,b.text);return u;},revokeObjectURL:()=>{}};
// a worker made from a file (src/verdant-worker.js beside the page) loads its siblings
// with importScripts, relative to itself, as in a browser
// (and fetches the core's module beside itself: fetch and location stand-ins)
const PRELUDE=(dir,file)=>"const {parentPort}=require('worker_threads');globalThis.self=globalThis;"+
 (file?"self.location={href:require('url').pathToFileURL("+JSON.stringify(file)+").href};":"")+
 "globalThis.fetch=async(u)=>new Response(require('fs').readFileSync(new URL(String(u))));"+
 "self.postMessage=(m,t)=>parentPort.postMessage(m,t);"+
 "self.importScripts=(...f)=>{for(const x of f)require('vm').runInThisContext(require('fs').readFileSync(require('path').join("+JSON.stringify(dir)+",x),'utf8'),{filename:x});};"+
 "parentPort.on('message',(d)=>{if(self.onmessage)self.onmessage({data:d});});\n";
class WorkerX{constructor(url){workers++;
  const file=blobs.has(url)?null:path.resolve(pageDir,String(url)),code=file?PRELUDE(path.dirname(file),file)+fs.readFileSync(file,'utf8'):PRELUDE(pageDir)+blobs.get(url);
  this.w=new NodeWorker(code,{eval:true,resourceLimits:{maxOldGenerationSizeMb:8000}});
  this.ls={message:[],error:[]};
  this.w.on('message',(d)=>{for(const f of this.ls.message)f({data:d});if(this.onmessage)this.onmessage({data:d});});
  this.w.on('error',(e)=>{const ev={message:e.message,preventDefault(){}};for(const f of this.ls.error)f(ev);if(this.onerror)this.onerror(ev);});}
 addEventListener(t,f){(this.ls[t]||(this.ls[t]=[])).push(f);}
 postMessage(m){this.w.postMessage(m);}
 terminate(){this.w.terminate();}}
try{
 new Function('location','document','window','requestAnimationFrame','console','localStorage','performance','alert','setTimeout','ResizeObserver','Worker','Blob','URL','fetch','__expose',
  js+';__expose({state, cam, regenerate, syncUI: typeof syncUI==="function"?syncUI:null, PRESETS, DEFAULTS, client: () => typeof verdant==="undefined"?null:verdant, direct: () => pageCore.generate(flatOf(presetParams()), new Set()).plant});')(window.location,document,window,(f)=>raf.push(f),consoleX,window.localStorage,{now:()=>0},(m)=>errs.push('alert '+m),setTimeout,function(){return{observe(){}}},WorkerX,BlobX,URLX,fetchX,(o)=>{global.P=o;});
}catch(e){console.log('THROWS at load',e.stack.split('\n').slice(0,3).join(' | '));}
const scriptIds=new Set(PS.map(s=>s.name));
for(const k in els){if(scriptIds.has(k))continue;const t=String(els[k].textContent||"")+String(els[k].innerHTML||"");if(/rror/.test(t))console.log("PAGE ERROR",k,t.slice(0,300));}
// until the generator worker is idle (a build's result applied)
const settle=async()=>{await new Promise(r=>setImmediate(r));const c=P.client&&P.client();while(c&&c.busy)await new Promise(r=>setTimeout(r,5));await new Promise(r=>setImmediate(r));};
const run=async(preset,dist)=>{
 if(P.PRESETS&&preset){Object.assign(P.state,P.DEFAULTS,P.PRESETS[preset],process.env.OVR?JSON.parse(process.env.OVR):{});P.regenerate();}
 await settle();
 if(dist)P.cam.dist=+dist;
 for(let f=0;f<3;f++){lastInst=[];const q=raf;raf=[];for(const cb of q)cb(16*(f+1));}
 const lv={};for(const[t,n]of lastInst){lv[t]=(lv[t]||0)+n;}
 console.log(preset,'dist',P.cam.dist,'drawn',els['st-drawn']&&els['st-drawn'].textContent,'| tris/instance: instances',JSON.stringify(lv),errs.length?'ERRORS '+errs.join(';'):'');
};
(async()=>{
// (the page starts once its core's module has loaded)
try{await window.onload();}catch(e){console.log('THROWS at start',e.stack.split('\n').slice(0,3).join(' | '));}
await settle();
for(const a of process.argv.slice(3)){const [p,d]=a.split(':');await run(p,d);}
const c=P.client&&P.client();console.log('generator:',c?'worker ('+workers+' started)':'on the page');
// DRAG=key: a drag (40 steps of that control, 16 ms apart), then: is the plant shown the
// last value's? (its counts against a build on this thread)
if(process.env.DRAG){const k=process.env.DRAG,v0=P.state[k],w0=workers;
 for(let i=0;i<40;i++){P.state[k]=v0*(1+0.01*i);P.regenerate();await new Promise(r=>setTimeout(r,16));}
 await settle();
 const want=P.direct();const got=[els['st-br'].textContent,els['st-lf'].textContent].join('/');
 console.log('drag',k,'shown',got,'last value',want.stats.branches+'/'+want.stats.leaves,String(got)===want.stats.branches+'/'+want.stats.leaves?'OK':'WRONG','workers restarted',workers-w0);}
if(process.env.TIMEMOVE){const t0=Date.now();const F=20;for(let f=0;f<F;f++){P.cam.yaw+=+(process.env.STEP||0.1);const q=raf;raf=[];for(const cb of q)cb(1000+16*f);}console.log('orbiting: ms per frame (CPU, incl. stub GL)',((Date.now()-t0)/F).toFixed(1));
 const t1=Date.now();for(let f=0;f<F;f++){const q=raf;raf=[];for(const cb of q)cb(5000+16*f);}console.log('still: ms per frame',((Date.now()-t1)/F).toFixed(1));}
process.exit(0);   // the worker threads would keep node running
})();

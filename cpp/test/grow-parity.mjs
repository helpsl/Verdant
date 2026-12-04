// growPlant's C++ port against the JavaScript, pass by pass: a copy of the core with
// probes at the pass boundaries hands each pass's state out, and the module's t_grow
// grows the same plant to the same point.
//   cpp/build.sh && node cpp/test/grow-parity.mjs [stage] [preset ...]
import fs from 'node:fs';
import vm from 'node:vm';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const W = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(path.join(here, '..', 'build', 'verdant-test.wasm'))), { env: { vd_on_pass() {}, vd_on_cluster_pool() {} } }).exports;
W._initialize();

// the probes: [stage, the line they go before, what they hand out]
const PROBES = [
  [1, '  // ---- THE PIPE MODEL (DA VINCI', '{ cfg, clusterCtx, branches, foliage, lightField, twigSp, earlyCount }'],
  [2, "  pass('aerial roots', 0.58);", '{ cfg, clusterCtx, Y, A, branches, tubeAxes, foliage, foliageAt, freshShootR, rootPlan, matureList }'],
  [3, '  // ---- TWIG CLUSTERS: THE CUT ----', '{ cfg, clusterCtx, Y, A, branches, tubeAxes, rootPlan, aerialRoots }'],
  [4, "  pass('wood mesh', 0.66);", '{ cfg, clusterCtx, Y, A, branches, tubeAxes, tubes, tubePointNode, clusterRoots }'],
  [5, "  pass('foliage', 0.77);", '{ cfg, clusterCtx, Y, A, branches, tubeAxes, aerialRoots, wood }'],
  [6, "  pass('flowers and fruit', 0.91);", '{ cfg, clusterCtx, Y, A, branches, tubeAxes, aerialRoots, wood, leaves, leafCount, organTris, leafSets, bladeOrgans, organCar }'],
  [7, "  // ---- THE CROP'S WEIGHT: THE BEND UNDER FULL CROP ----", '{ cfg, clusterCtx, Y, A, branches, tubeAxes, aerialRoots, repro, organSets, loads, siteCands }'],
  [8, '  // Optional Subterranean Storage Organ', '{ cfg, clusterCtx, Y, A, branches, tubeAxes, aerialRoots, wood, leaves, repro, tubes, leafSets, organSets, bladeOrgans, loadBend }'],
  [9, '  return {\n    wood, tubes, leaves, repro, collider, lightDir', '{ cfg, clusterCtx, Y, A, branches, tubeAxes, aerialRoots, wood, leaves, repro, collider, sets, goneSets, reproSets, cropLoad, loads, loadBend, placed, ' +
    'tris: (wood.idx.length + leaves.idx.length + repro.idx.length) / 3 + instTris + organTris, nBranches: branches.length, leafCount, woodAxes: allStems.filter(br => !skipCluster(br)).length, ' +
    'seasonKeys: [0, cfg.leafAutumnTime * (1 / 2.2) / 0.42, cfg.leafAutumnTime, cfg.leafAutumnTime + 0.36] }'],
];
let src = fs.readFileSync(path.join(root, 'src', 'verdant-core.js'), 'utf8');
for (const [stage, at, what] of PROBES) {
  if (src.split(at).length !== 2) throw new Error('probe marker not unique: ' + at);
  src = src.replace(at, `  if (globalThis.__probe && __probe(${stage}, ${what})) throw globalThis.__stop;\n${at}`);
}
const ctx = vm.createContext({ console, Math, performance: { now: () => 0 } });
vm.runInContext(src, ctx, { filename: 'verdant-core.js' });
for (const f of ['verdant-params.js', 'verdant-presets.js']) vm.runInContext(fs.readFileSync(path.join(root, 'src', f), 'utf8'), ctx, { filename: f });
vm.runInContext(fs.readFileSync(path.join(here, '..', 'js', 'params-pack.js'), 'utf8'), ctx, { filename: 'params-pack.js' });
const J = (e) => vm.runInContext(e, ctx);
const VC = J('VerdantCore'), packParams = J('packParams');
ctx.__stop = new Error('probe stop');

const np = W.vd_alloc(8);
const out = () => { const p = W.t_out(np), n = new Int32Array(W.memory.buffer, np, 1)[0]; return new Float64Array(W.memory.buffer, p, n); };
const decode = (cfg) => {
  const packed = packParams(cfg), p = W.vd_alloc(packed.byteLength);
  new Float64Array(W.memory.buffer, p, packed.length).set(packed);
  const e = W.t_params_decode(p, packed.length); W.vd_free(p);
  if (e) throw new Error('decode ' + e);
};
const bits = new Float64Array(1), bitsU = new BigUint64Array(bits.buffer);
const same = (a, b) => { if (Number.isNaN(a) && Number.isNaN(b)) return true; bits[0] = a; const x = bitsU[0]; bits[0] = b; return x === bitsU[0]; };

// the state at a stage, as t_grow dumps it
function dump(stage, S) {
  const o = [], put = (...v) => { for (const x of v) o.push(x === undefined || x === null ? NaN : typeof x === 'boolean' ? +x : +x); };
  const v3 = (v) => put(...(v || [NaN, NaN, NaN])), vec = (v) => { if (!v) put(-1); else put(v.length, ...v); };
  const list = S.tubeAxes || S.branches;
  const idx = new Map(list.map((b, i) => [b, i])), ix = (b) => (b ? (idx.has(b) ? idx.get(b) : -2) : -1);
  put(list.length);
  for (const br of list) {
    const at = o.length; put(0);
    put(br.order, br.cfgOrder, ix(br.parentBr), br.parentIdx, br.baseR, br.seed, br.L, br.ds, br.nMature, br.internode, br.early ? 1 : 0, br.birth, br.bareFrom, br.death);
    if (br.sucker) put(1, br.sucker.e, br.sucker.f); else put(0);
    vec(br.LA);
    put(br.nodes.length);
    for (const nd of br.nodes) {
      v3(nd.pos); v3(nd.dir); v3(nd.normal); put(nd.radius, nd.u); v3(nd.wind);
      put(nd.ao, nd.stemA, nd.isNode ? 1 : 0, nd.supported ? 1 : 0); v3(nd.supN); put(nd.supR === undefined ? Infinity : nd.supR, nd.t);
      if (nd.buds) put(nd.buds.length, ...nd.buds); else put(-1);
      if (stage >= 2) put(nd.d, nd.ts, nd.th, nd.t0, nd.crownT, nd.rMat, nd.spurOff);
      if (stage >= 3) put(nd.sway);
    }
    if (stage >= 4) {
      put(br.inCluster ? 1 : 0, ix(br.clusterRoot), br.tubeI === undefined ? -1 : br.tubeI);
      if (br.cluster) { const c = br.cluster; put(1, c.S, c.r0); v3(c.p0); v3(c.R); v3(c.F); put(c.tilt, c.age, c.light, c.sub.length, c.order); } else put(0);
    }
    put(br.children.length);
    for (const ch of br.children) put(ix(ch.branch), ch.nodeIdx);
    if (stage >= 2) {
      if (br.tsMap) put(1, br.tsMap(0), br.tsMap(S.Y * 0.3), br.tsMap(S.Y * 0.9)); else put(0);
      put(br.renewFrom, br.renewFrom0, br.death0, br.deathX, br.canLeaf === undefined ? -1 : +br.canLeaf, br.lostShoots ? 1 : 0);
      vec(br.LAt);
      put(br.carried, br.pipeS0, br.rTipMat);
      vec(br.LAc || []);
      vec(br.crownIdx || []);
      if (br.bfGrid) { put(1, br.bfGrid.A); vec(br.bfGrid.v); } else put(0);
      put(br.nodesAll ? br.nodesAll.length : -1, br.nodesM ? br.nodesM.length : -1);
      vec((br.childrenM || []).map(c => c.nodeIdx));
    }
    o[at] = o.length - at - 1;
  }
  if (stage >= 2) { put(S.branches.length); for (const br of S.branches) put(ix(br)); }
  if (stage === 1) { put(S.twigSp, S.earlyCount); for (const f of S.foliage.lad) o.push(f); for (const f of S.lightField.grid) o.push(f); }
  if (stage === 2) {
    put(S.freshShootR, S.rootPlan.length);
    for (const r of S.rootPlan) put(ix(r.br), r.i, r.u);
    put(S.matureList.length);
    for (const f of S.foliage.lad) o.push(f);
    for (const f of S.foliageAt(S.A * 0.5).lad) o.push(f);
  }
  if (stage === 4) {
    const t = S.tubes;
    put(t.tubes.length); for (const v of t.tubes) o.push(v);
    put(t.points.length); for (const v of t.points) o.push(v);
    if (t.aoK) { put(t.aoK.length); for (const v of t.aoK) o.push(v); } else put(-1);
    put(t.years, t.age); for (const c of t.tintColors) v3(c);
    put(S.tubePointNode.length, S.clusterRoots ? S.clusterRoots.length : -1);
  }
  if (stage === 5) {
    dumpMesh(S, S.wood, o);
    for (const br of S.tubeAxes || S.branches) { put((br.recW || []).length); for (const r of br.recW || []) put(r.from.v, r.from.i, r.to.v, r.to.i); }
  }
  if (stage === 6) {
    dumpMesh(S, S.wood, o);
    dumpMesh(S, S.leaves, o);
    put(S.leafCount, S.organTris);
    const arr = (v) => { o.push(v.length); for (const x of v) o.push(x); };
    const col = (c) => { o.push(c ? c.length : 3); for (const x of c || [0, 0, 0]) o.push(x); };
    const mark = (m) => { put(m.v, m.i, m.s.length); for (const x of m.s) o.push(x); };
    for (const br of S.tubeAxes || S.branches) { put((br.recF || []).length); for (const r of br.recF || []) { mark(r.from); mark(r.to); } }
    put(S.leafSets.length);
    for (const st of S.leafSets) {
      put(st.n, st.lods.length);
      for (const m of st.lods) dumpMesh(S, m, o);
      put(st.lodRows ? 1 : 0, st.lodSize == null ? NaN : st.lodSize, st.needleW, st.perInst || 0);
      arr(st.inst); arr(st.timeline); arr(st.life || []);
      put((st.car || []).length); for (const c of st.car || []) put(carCanon(S, c));
    }
    const KIND = { blade: 0, frond: 1, linear: 2, tendril: 3 };
    const evalOrganSet = J('evalOrganSet'), MeshBuf = J('MeshBuf');
    put(S.bladeOrgans.length);
    for (const os of S.bladeOrgans) {
      put(KIND[os.kind], os.gpu ? 1 : 0, os.axis ? 1 : 0, os.rows || 0, os.cols || 0, os.years, os.x, os.coilK || 0, os.coilRows || 0);
      const dv = os.derived || {};
      put(dv.peakPow ?? 1, dv.vFoldRad ?? 0); col(dv.varCol); col(dv.abaxCol); col(dv.stipeCol);
      put((os.layout || []).length); for (const r of os.layout || []) put(...r);
      if (os.light) {
        const K = os.light, sum = (a) => { let s = 0; for (const f of a) s += f; return s; };
        put(1, K.ext, K.res, K.k, K.skyF, K.end, K.iv.length);
        for (const q of K.iv) put(q.t0, q.t1, sum(q.a), sum(q.b));
        put(sum(K.last));
      } else put(0);
      if (os.lightK) arr(os.lightK); else put(-1);
      if (os.anchor) put(1, os.anchor.t.length, os.anchor.r, os.anchor.upTo); else put(0);
      if (os.kind === 'linear') { dumpMesh(S, os.mesh, o); arr(os.rate); }
      put((os.organs || []).length);
      const z3 = [0, 0, 0];
      for (const og of os.organs || []) {
        v3(og.base ? og.base[0] : z3); v3(og.base ? og.base[1] : z3); v3(og.dir || z3); v3(og.side || z3);
        put(og.len[0], og.len[1], og.aspect ?? 0, og.arch ?? 0, og.camber ?? 0, og.ruffle ?? 0, og.pet ?? 0);
        v3(og.wind || z3); put(og.ord ?? 0, og.tint ?? 1); col(og.col); put(og.light ?? 1, og.phase ?? 0);
        if (og.tl) put(...og.tl); else put(-1);
        if (og.draws) arr(og.draws); else put(-1);
        if (og.crown) put(og.crown.az, og.crown.pitch); else put(-1);
        if (og.sheath) { put(og.sheath.sl[0], og.sheath.sl[1], og.sheath.f); col(og.sheath.col); } else put(-1);
        if (og.life) put(og.life[0], og.life[1]); else put(-1);
        v3(og.rv || z3);
        if (og.rk) arr(og.rk); else put(-1);
        if (og.lk) arr(og.lk); else put(-1);
        put(og.furl || 0, og.wilt || 0, og.ageF ?? 0); v3(og.pos || z3); v3(og.rad || z3); put(og.coils ?? 0, og.r ?? 0, og.ao ?? 1, (og.layout || []).length);
        for (const r of og.layout || []) put(...r);
        put(carCanon(S, S.organCar.get(og)));
      }
      const m = new MeshBuf();
      evalOrganSet(os, os.x, m);
      dumpMesh(S, m, o);
    }
  }
  if (stage === 7) {
    const arr = (v) => { o.push(v.length); for (const x of v) o.push(x); };
    dumpMesh(S, S.repro, o);
    const sets = Object.values(S.organSets);
    put(sets.length);
    for (const st of sets) {
      put(st.kind === 'fruit' ? 1 : 0, st.n);
      dumpMesh(S, st.tmpl, o);
      arr(st.inst); arr(st.timeline); arr(st.life || []); arr(st.anchor || []);
      put((st.car || []).length); for (const c of st.car || []) put(carCanon(S, c));
      put(st.len, st.tipZ);
      if (st.collider) put(1, st.collider.radius, st.collider.height, st.collider.massKg); else put(0);
    }
    put(S.loads.length);
    for (const l of S.loads) { v3(l.p); put(l.m, carCanon(S, l.car), ...l.tl); }
    const site = (st) => { v3(st.pos); v3(st.dir); v3(st.wind); put(st.order, st.ao); };
    if (S.siteCands) {
      put(S.siteCands.length);
      for (const c of S.siteCands) { put(ix(c.root)); site(c.site); site(c.ly); }
    } else put(-1);
  }
  if (stage === 8) {
    const arr = (v) => { o.push(v.length); for (const x of v) o.push(x); };
    const lo = (v) => { if (v) arr(v); else put(-1); };
    put(S.loadBend ? S.loadBend.maxTurn : -1);
    for (const m of [S.wood, S.leaves, S.repro]) { dumpMesh(S, m, o); lo(m.lo); if (m.org) arr(m.org); else put(-1); }
    arr(S.tubes.points); lo(S.tubes.lo);
    for (const st of [...S.leafSets, ...Object.values(S.organSets)]) { arr(st.inst); lo(st.lo); }
    for (const os of S.bladeOrgans) for (const og of os.organs || []) lo(og.bend);
  }
  if (stage === 9) {
    const arr = (v) => { o.push(v.length); for (const x of v) o.push(x); };
    const lo = (v) => { if (v) arr(v); else put(-1); };
    for (const m of [S.wood, S.leaves, S.repro]) { dumpMesh(S, m, o); lo(m.lo); }
    put(S.collider.type === 'capsule' ? 1 : 0, S.collider.radius, S.collider.height);
    const gone = (g) => { if (!g) { put(-1); return; } put(g.n); arr(g.inst); arr(g.timeline); arr(g.life); lo(g.lo); };
    put(S.sets.length);
    for (const st of S.sets) {
      put(st.n); arr(st.inst); arr(st.timeline); arr(st.life || []); lo(st.lo);
      put((st.car || []).length); for (const c of st.car || []) put(carCanon(S, c));
      gone(st.gone);
    }
    put(S.goneSets.length); for (const st of S.goneSets) { put(st.n); gone(st.gone); }
    put(S.reproSets.length); for (const st of S.reproSets) { put(st.n); arr(st.inst); lo(st.lo); }
    lo(S.cropLoad);
    put(S.cropLoad ? S.loads.reduce((a, L) => a + L.m, 0) : -1, S.cropLoad ? S.loadBend.maxTurn : -1);
    const cs = S.placed ? S.placed.clusterSets : [];
    put(cs.length);
    for (const st of cs) {
      const t = st.tmpl;
      put(st.n, t.bound, t.lodSize, t.lodKind === 'needles' ? 1 : 0, t.sites.length);
      dumpMesh(S, t.wood, o);
      for (const m of t.levels) dumpMesh(S, m, o);
      arr(st.inst); arr(st.life); lo(st.lo);
      put((st.car || []).length); for (const c of st.car || []) put(carCanon(S, c));
    }
    put(S.tris, S.nBranches, S.leafCount, S.woodAxes, ...S.seasonKeys);
  }
  if (stage === 3) {
    put(S.aerialRoots.length);
    for (const ar of S.aerialRoots) {
      put(ar.isEpiphyte ? 1 : 0, ar.tb, ar.thickA, ar.tAnchor, ar.par ? S.rootPlan.indexOf(ar.par) : -1, ar.nodes.length);
      for (const nd of ar.nodes) { v3(nd.pos); v3(nd.dir); v3(nd.normal); put(nd.radius, nd.u); v3(nd.wind); put(nd.ao, nd.tApp, nd.rUn, nd.windF); }
    }
  }
  return o;
}

// a dump's branches, each its own array (then the rest, as one)
function split(a) {
  const n = a[0], out = []; let i = 1;
  for (let b = 0; b < n; b++) { const len = a[i]; out.push(Array.from(a.slice(i + 1, i + 1 + len))); i += len + 1; }
  out.push(Array.from(a.slice(i)));
  return out;
}

// a car as a canonical number (core_exports.cpp, carCanon)
function carCanon(S, car) {
  if (!car) return -1;
  const list = S.tubeAxes || S.branches;
  if (!S._ids) {
    S._ids = new Map();
    const add = (n) => { if (!S._ids.has(n)) S._ids.set(n, S._ids.size); };
    for (const br of list) { for (const n of br.nodes) add(n); for (const n of br.nodesAll || []) add(n); }
    for (const ar of S.aerialRoots || []) for (const n of ar.nodes) add(n);
  }
  if (!S._bi) S._bi = new Map(list.map((b, i) => [b, i]));
  if (car.nodes) { const i = S._bi.get(car); return i !== undefined ? -i - 2 : -1e9; }
  if (car.at) { const i = S._ids.get(car.nd); return i === undefined ? -1e9 : i + 0.5; }
  const i = S._ids.get(car); return i === undefined ? -1e9 : i;
}
function dumpMesh(S, m, o) {
  const arr = (v) => { o.push(v.length); for (const x of v) o.push(x); };
  o.push(m.count); arr(m.pos); arr(m.norm); arr(m.uv); arr(m.col); arr(m.wind); arr(m.order); arr(m.ao); arr(m.idx);
  o.push(m.colK ? m.colK.length : -1); for (const k of m.colK || []) arr(k);
  if (m.tl) arr(m.tl); else o.push(-1);
  if (m.org) arr(m.org); else o.push(-1);
  if (m.carRuns) { o.push(m.carRuns.length); for (const r of m.carRuns) o.push(r.v, carCanon(S, r.car)); } else o.push(-1);
}

const args = process.argv.slice(2);
const stage = args.length && /^\d+$/.test(args[0]) ? +args.shift() : PROBES.length;
// 'pool': the plant drawn from its cluster pool, not the pool's reference tree
const poolMode = args[0] === 'pool' ? (args.shift(), true) : false;
const names = args.length ? args : Object.keys(VC.PRESET_PARAMS);
let fails = 0;
for (const name of names) {
  // (a name may carry flat overrides: preset:key=value:...)
  const [base, ...over] = name.split(':');
  const cfg = { ...VC.DEFAULTS, ...VC.paramsToFlat(VC.mergeParams(VC.DEFAULT_PARAMS, VC.PRESET_PARAMS[base])) };
  for (const kv of over) { const [k, v] = kv.split('='); cfg[k] = v !== '' && !isNaN(+v) ? +v : v; }
  let want = null, used = null;
  ctx.__probe = (s, S) => {
    if (poolMode && S.clusterCtx && S.clusterCtx.record) return false;
    if (s === stage) { want = dump(s, S); used = S; return true; }
    return false;
  };
  try { VC.generatePlant(cfg); } catch (e) { if (e !== ctx.__stop) throw e; }
  if (!want) { console.log(`skip ${name}: stage ${stage} not reached`); continue; }
  decode(used.cfg);
  W.t_grow(stage, used.clusterCtx && used.clusterCtx.record ? 1 : used.clusterCtx && used.clusterCtx.pool ? 2 : 0);
  const tag = used.clusterCtx ? (used.clusterCtx.pool ? ' (drawn from its cluster pool)' : ' (its cluster reference tree)') : '';
  const got = out();
  let bad = -1;
  if (got.length !== want.length) bad = Math.min(got.length, want.length);
  for (let i = 0; i < Math.min(got.length, want.length); i++) if (!same(want[i], got[i])) { bad = i; break; }
  if (bad < 0) console.log(`ok   ${name}${tag} stage ${stage} (${want.length} values)`);
  else {
    fails++;
    console.log(`FAIL ${name} stage ${stage}: lengths ${want.length} / ${got.length}, first difference at ${bad}: ${want[bad]} / ${got[bad]}`);
    const bw = split(want), bg = split(got);
    if (process.env.EXTRA) for (let b = bg.length; b < Math.min(bw.length, bg.length + 5); b++) console.log("  extra js branch", b, bw[b].slice(0, 14).join(" "));
    for (let b = 0; b < Math.min(bw.length, bg.length); b++) {
      const x = bw[b], y = bg[b];
      const k = x.findIndex((v, i) => !same(v, y[i]));
      if (k >= 0 || x.length !== y.length) { console.log(`  ${b === bw.length - 1 ? 'tail' : 'branch'} ${b} of ${bw.length}/${bg.length} differs at ${k}: js [${x.slice(0, 14).join(' ')}] c++ [${y.slice(0, 14).join(' ')}]`); console.log('   js ', x.slice(Math.max(0, k - 3), k + 8).join(' ')); console.log('   c++', y.slice(Math.max(0, k - 3), k + 8).join(' ')); break; }
    }
    console.log('  js ', Array.from(want.slice(Math.max(0, bad - 4), bad + 6)).join(' '));
    console.log('  c++', Array.from(got.slice(Math.max(0, bad - 4), bad + 6)).join(' '));
  }
}
process.exit(fails ? 1 : 0);

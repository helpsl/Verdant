// node gltf.js <preset> <out.glb> [age] [season]: a plant as a glTF 2.0 binary, for an
// engine's importer (and the Khronos glTF validator). A reference for how Verdant's
// output (api/verdant.d.ts, PlantOutput) maps to glTF; not part of the API.
//
// What it holds, at the plant's age and the season asked (default its own):
//   materials   PlantOutput.materials as they are (they are glTF material objects:
//               pbrMetallicRoughness, doubleSided, KHR_materials_diffuse_transmission)
//   meshes      the wood (its tubes made a mesh, docs/tubes-to-mesh.js, and any wood
//               mesh), mesh leaves, the organ sets evaluated at the age, the reproductive
//               mesh and supports; each template's finest level, placed by its instance
//               set through EXT_mesh_gpu_instancing (TRANSLATION, ROTATION, SCALE)
//   attributes  POSITION, NORMAL, TEXCOORD_0, COLOR_0 (linear; keyed colours blended at
//               the season), _OCCLUSION (the baked ambient occlusion, 0..1: glTF has
//               occlusion only as a texture, so a custom attribute; an engine may use it
//               to dim indirect light, or ignore it)
// Left out: wind weights, timelines and growth playback, the crop's bend, an instance's
// own tint and AO, flowers' droop. Instances alive at the age only (not gone leaves).
'use strict';
const vm = require('vm'), fs = require('fs'), path = require('path');
const S = path.join(__dirname, '..', 'src') + '/';
const ctx = { performance: { now: () => 0 }, console, TextEncoder, Float32Array, Uint8Array, Uint16Array, Int16Array, Uint32Array, DataView };
ctx.globalThis = ctx; ctx.self = ctx; vm.createContext(ctx);
for (const f of ['verdant-core.js', 'verdant-params.js', 'verdant-presets.js', 'verdant-output.js']) vm.runInContext(fs.readFileSync(S + f, 'utf8'), ctx, { filename: f });
const C = ctx.VerdantCore, O = ctx.VerdantOutput, PRE = vm.runInContext('PRESETS', ctx);
const { tubesToMesh } = require(path.join(__dirname, '..', 'docs', 'tubes-to-mesh.js'));

const [preset, out, ageS, seasonS] = process.argv.slice(2);
if (!preset || !out || !PRE[preset]) { console.error('node gltf.js <preset> <out.glb> [age] [season]; presets: ' + Object.keys(PRE).join(' ')); process.exit(1); }
const flat = { ...C.DEFAULTS, ...PRE[preset] };
if (ageS) flat.ontogenyAge = +ageS;
if (seasonS) flat.season = +seasonS;
const res = C.generatePlant(flat);
// the organ sets at the plant's age (before packing: it lets the core's arrays go)
const organs = (res.organSets || []).length ? O.stream(C.expandOrgans(res, Infinity)) : null;
const { plant, templates } = O.packPlant(C, res, {}, new Set(), flat);
const season = plant.season, sk = plant.seasonKeys;
const ramp = (a, b, x) => (b > a ? Math.min(1, Math.max(0, (x - a) / (b - a))) : x >= a ? 1 : 0);

// ---- the binary buffer and its accessors ----
const chunks = [], bufferViews = [], accessors = [];
let byteLength = 0;
function view(bytes, target) {
  const pad = (4 - (byteLength % 4)) % 4;
  if (pad) { chunks.push(new Uint8Array(pad)); byteLength += pad; }
  chunks.push(new Uint8Array(bytes.buffer, bytes.byteOffset, bytes.byteLength));
  const v = { buffer: 0, byteOffset: byteLength, byteLength: bytes.byteLength };
  if (target) v.target = target;
  bufferViews.push(v); byteLength += bytes.byteLength;
  return bufferViews.length - 1;
}
const TYPES = { 1: 'SCALAR', 2: 'VEC2', 3: 'VEC3', 4: 'VEC4' };
function accessor(arr, n, { target = 34962, minmax = false } = {}) {
  const count = arr.length / n, a = { bufferView: view(arr, target), componentType: arr instanceof Uint32Array ? 5125 : 5126, count, type: TYPES[n] };
  if (minmax) {
    const lo = Array(n).fill(Infinity), hi = Array(n).fill(-Infinity);
    for (let i = 0; i < count; i++) for (let k = 0; k < n; k++) { const v = arr[i * n + k]; if (v < lo[k]) lo[k] = v; if (v > hi[k]) hi[k] = v; }
    a.min = lo; a.max = hi;
  }
  accessors.push(a); return accessors.length - 1;
}

// ---- materials: as the plant gives them ----
const matNames = ['wood', 'leaves', 'reproductive', 'support'];
const materials = matNames.map((k) => plant.materials[k]);
const extensionsUsed = new Set();
for (const m of materials) for (const e of Object.keys(m.extensions || {})) extensionsUsed.add(e);

// a MeshStream (or a tube mesh) as a primitive; keyed colours blended at the season
function primitive(s, material) {
  const n = s.vertexCount;
  if (!n) return null;
  const P = s.position || s.positions, N = s.normal || s.normals, UV = s.uv || s.uvs, idx = s.index || s.indices;
  let col = s.color || s.colors;
  if (s.color2 && material === 'leaves') {
    col = new Float32Array(n * 3);
    const [c1, c2, c3] = [s.color, s.color2, s.color3 || s.color2];
    const early = season < sk[2], f = early ? ramp(sk[0], sk[1], season) : ramp(sk[2], sk[3], season);
    for (let i = 0; i < n * 3; i++) col[i] = early ? c1[i] + (c2[i] - c1[i]) * f : c2[i] + (c3[i] - c2[i]) * f;
  }
  // (a closed mesh's normals must be unit length: renormalise what quantising left)
  const Nn = Float32Array.from(N);
  for (let i = 0; i < n; i++) {
    const l = Math.hypot(Nn[i * 3], Nn[i * 3 + 1], Nn[i * 3 + 2]);
    if (l > 0) for (let k = 0; k < 3; k++) Nn[i * 3 + k] /= l; else Nn[i * 3 + 1] = 1;
  }
  const attributes = { POSITION: accessor(Float32Array.from(P), 3, { minmax: true }), NORMAL: accessor(Nn, 3) };
  if (UV) attributes.TEXCOORD_0 = accessor(Float32Array.from(UV), 2);
  if (col) attributes.COLOR_0 = accessor(Float32Array.from(col, (v) => Math.min(1, Math.max(0, v))), 3);
  if (s.ao) attributes._OCCLUSION = accessor(Float32Array.from(s.ao, (v) => Math.min(1, Math.max(0, v))), 1);
  return { attributes, indices: accessor(Uint32Array.from(idx), 1, { target: 34963 }), material: matNames.indexOf(material) };
}

const meshes = [], nodes = [];
function addMesh(name, prims, extra) {
  const p = prims.filter(Boolean);
  if (!p.length) return;
  meshes.push({ name, primitives: p });
  nodes.push({ name, mesh: meshes.length - 1, ...extra });
}
addMesh('wood', [primitive(plant.meshes.wood, 'wood'), plant.tubes ? primitive(tubesToMesh(plant.tubes, { time: plant.tubes.age }), 'wood') : null]);
addMesh('leaves', [primitive(plant.meshes.leaves, 'leaves'), organs ? primitive(organs, 'leaves') : null]);
addMesh('reproductive', [primitive(plant.meshes.reproductive, 'reproductive')]);
addMesh('support', [primitive(plant.meshes.support, 'support')]);

// ---- instances: a template's finest level, placed by EXT_mesh_gpu_instancing ----
const tmpl = new Map(templates.map((t) => [t.id, t]));
const age = plant.tubes ? plant.tubes.age : Infinity;
let instTotal = 0;
plant.instanceSets.forEach((set, si) => {
  const t = tmpl.get(set.template);
  if (!t) return;
  const T = [], R = [], Sc = [];
  for (let i = 0; i < set.count; i++) {
    const d = O.decodeInstance(set, i);
    if (d.life && !(d.life[0] <= age && age < d.life[1])) continue;
    const s = d.scale || 1e-9, m = [d.X.map((v) => v / s), d.Y.map((v) => v / s), d.Z.map((v) => v / s)];   // columns
    // the rotation's quaternion from its matrix (columns X, Y, Z)
    const m00 = m[0][0], m11 = m[1][1], m22 = m[2][2], tr = m00 + m11 + m22;
    let q;
    if (tr > 0) { const k = 0.5 / Math.sqrt(tr + 1); q = [(m[1][2] - m[2][1]) * k, (m[2][0] - m[0][2]) * k, (m[0][1] - m[1][0]) * k, 0.25 / k]; }
    else if (m00 > m11 && m00 > m22) { const k = 2 * Math.sqrt(1 + m00 - m11 - m22); q = [0.25 * k, (m[1][0] + m[0][1]) / k, (m[2][0] + m[0][2]) / k, (m[1][2] - m[2][1]) / k]; }
    else if (m11 > m22) { const k = 2 * Math.sqrt(1 + m11 - m00 - m22); q = [(m[1][0] + m[0][1]) / k, 0.25 * k, (m[2][1] + m[1][2]) / k, (m[2][0] - m[0][2]) / k]; }
    else { const k = 2 * Math.sqrt(1 + m22 - m00 - m11); q = [(m[2][0] + m[0][2]) / k, (m[2][1] + m[1][2]) / k, 0.25 * k, (m[0][1] - m[1][0]) / k]; }
    const ql = Math.hypot(...q);
    T.push(...d.pos); R.push(...q.map((v) => v / ql)); Sc.push(s, s, s);
  }
  if (!T.length) return;
  instTotal += T.length / 3;
  const prims = t.parts.map((p) => (p.lods[0] ? primitive(p.lods[0], p.material) : null));
  extensionsUsed.add('EXT_mesh_gpu_instancing');
  addMesh(t.kind + ' ' + si, prims, { extensions: { EXT_mesh_gpu_instancing: { attributes: {
    TRANSLATION: accessor(new Float32Array(T), 3), ROTATION: accessor(new Float32Array(R), 4), SCALE: accessor(new Float32Array(Sc), 3) } } } });
});

// ---- the file ----
// (instance attributes are not vertex buffers: no target on their views)
for (const n of nodes) {
  const ex = n.extensions && n.extensions.EXT_mesh_gpu_instancing;
  if (ex) for (const a of Object.values(ex.attributes)) delete bufferViews[accessors[a].bufferView].target;
}
const gltf = {
  asset: { version: '2.0', generator: 'Verdant tools/gltf.js' },
  extensionsUsed: [...extensionsUsed],
  scene: 0, scenes: [{ name: preset, nodes: nodes.map((_, i) => i) }],
  nodes, meshes, materials, accessors, bufferViews, buffers: [{ byteLength }]
};
if (extensionsUsed.has('EXT_mesh_gpu_instancing')) gltf.extensionsRequired = ['EXT_mesh_gpu_instancing'];
const json = Buffer.from(JSON.stringify(gltf)), jsonPad = (4 - (json.length % 4)) % 4;
const bin = Buffer.concat(chunks.map((c) => Buffer.from(c.buffer, c.byteOffset, c.byteLength))), binPad = (4 - (bin.length % 4)) % 4;
const head = Buffer.alloc(12), jh = Buffer.alloc(8), bh = Buffer.alloc(8);
const total = 12 + 8 + json.length + jsonPad + 8 + bin.length + binPad;
head.writeUInt32LE(0x46546c67, 0); head.writeUInt32LE(2, 4); head.writeUInt32LE(total, 8);
jh.writeUInt32LE(json.length + jsonPad, 0); jh.writeUInt32LE(0x4e4f534a, 4);
bh.writeUInt32LE(bin.length + binPad, 0); bh.writeUInt32LE(0x004e4942, 4);
fs.writeFileSync(out, Buffer.concat([head, jh, json, Buffer.alloc(jsonPad, 0x20), bh, bin, Buffer.alloc(binPad)]));
console.log(`${out}: ${(total / 1048576).toFixed(1)} MB, ${meshes.length} meshes, ${instTotal} instances, extensions ${[...extensionsUsed].join(' ') || 'none'}`);

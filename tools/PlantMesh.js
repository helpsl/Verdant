// A plant (PlantOutput and its templates) as four plain meshes at its age and season, for
// the tools that look at triangles (Render.js, Closeups.js, PresetCheck.js): the meshes
// as they are, the tubes made a mesh (docs/tubes-to-mesh.js), every instance living at
// the age placed from its template's finest level (or a coarser one: `lod`, or picked so
// the whole stays under `maxTris`). Leaves' keyed colours blended at the season. Organ sets
// are expected baked into the leaf mesh (build with organsAsMesh: true).
//   plantMesh(V.output, plant, templates, { lod, maxTris }) ->
//     { wood, leaves, repro, support: { pos, norm, col, ao, idx }, tris, lod }
'use strict';
const path = require('path');
const { tubesToMesh } = require(path.join(__dirname, '..', 'docs', 'tubes-to-mesh.js'));

const ramp = (a, b, x) => (b > a ? Math.min(1, Math.max(0, (x - a) / (b - a))) : x >= a ? 1 : 0);

function plantMesh(O, plant, templates, opts = {}) {
  const season = plant.season, sk = plant.seasonKeys, age = plant.tubes ? plant.tubes.age : Infinity;
  const out = {};
  for (const k of ['wood', 'leaves', 'reproductive', 'support']) out[k] = { pos: [], norm: [], col: [], ao: [], idx: [] };
  /** a stream's colour at the season (keyed leaves blended) */
  const colours = (s, mat) => {
    const c1 = s.color || s.colors;
    if (!(s.color2 && mat === 'leaves')) return c1;
    const c2 = s.color2, c3 = s.color3 || s.color2, early = season < sk[2], f = early ? ramp(sk[0], sk[1], season) : ramp(sk[2], sk[3], season);
    const c = new Float32Array(c1.length);
    for (let i = 0; i < c.length; i++) c[i] = early ? c1[i] + (c2[i] - c1[i]) * f : c2[i] + (c3[i] - c2[i]) * f;
    return c;
  };
  /** a stream into mesh mat, each vertex placed by place(p, n) (or as it is) */
  const add = (s, mat, place, aoMul = 1) => {
    if (!s || !s.vertexCount) return;
    const M = out[mat], base = M.pos.length / 3, P = s.position || s.positions, N = s.normal || s.normals, C = colours(s, mat), A = s.ao, I = s.index || s.indices;
    for (let i = 0; i < s.vertexCount; i++) {
      let p = [P[i * 3], P[i * 3 + 1], P[i * 3 + 2]], n = [N[i * 3], N[i * 3 + 1], N[i * 3 + 2]];
      if (place) [p, n] = place(p, n);
      M.pos.push(p[0], p[1], p[2]); M.norm.push(n[0], n[1], n[2]);
      M.col.push(C ? C[i * 3] : 1, C ? C[i * 3 + 1] : 1, C ? C[i * 3 + 2] : 1);
      M.ao.push((A ? A[i] : 1) * aoMul);
    }
    for (let i = 0; i < I.length; i++) M.idx.push(base + I[i]);
  };
  add(plant.meshes.wood, 'wood');
  if (plant.tubes) add(tubesToMesh(plant.tubes, { time: age }), 'wood');
  add(plant.meshes.leaves, 'leaves');
  add(plant.meshes.reproductive, 'reproductive');
  add(plant.meshes.support, 'support');

  // the instances living at the age, and the level they are drawn at
  const live = plant.instanceSets.map((set) => {
    const t = templates.get(set.template), d = [];
    if (t) for (let i = 0; i < set.count; i++) { const x = O.decodeInstance(set, i); if (!x.life || (x.life[0] <= age && age < x.life[1])) d.push(x); }
    return { t, d };
  });
  const trisAt = (k) => live.reduce((a, { t, d }) => a + (t ? d.length * t.parts.reduce((b, p) => { const l = p.lods[Math.min(k, p.lods.length - 1)]; return b + (l ? l.index.length / 3 : 0); }, 0) : 0), 0);
  let lod = opts.lod != null ? opts.lod : 0;
  if (opts.lod == null && opts.maxTris) while (lod < 3 && trisAt(lod) > opts.maxTris) lod++;
  for (const { t, d } of live) {
    if (!t) continue;
    for (const x of d) {
      const s = x.scale || 1e-9;
      const place = (p, n) => [
        [0, 1, 2].map((k) => x.pos[k] + x.X[k] * p[0] + x.Y[k] * p[1] + x.Z[k] * p[2]),
        [0, 1, 2].map((k) => (x.X[k] * n[0] + x.Y[k] * n[1] + x.Z[k] * n[2]) / s)
      ];
      for (const part of t.parts) add(part.lods[Math.min(lod, part.lods.length - 1)], part.material, place, x.ao);
    }
  }
  const mesh = (m) => ({ pos: Float32Array.from(m.pos), norm: Float32Array.from(m.norm), col: Float32Array.from(m.col), ao: Float32Array.from(m.ao), idx: Uint32Array.from(m.idx) });
  const r = { wood: mesh(out.wood), leaves: mesh(out.leaves), repro: mesh(out.reproductive), support: mesh(out.support), lod };
  r.tris = (r.wood.idx.length + r.leaves.idx.length + r.repro.idx.length + r.support.idx.length) / 3;
  return r;
}

module.exports = { plantMesh };

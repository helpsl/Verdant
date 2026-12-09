// The viewer page (index.html): WebGL2 renderer, controls and generator client. Loaded after
// the src/ scripts, whose globals it uses.
'use strict';
const { DEFAULTS, DEFAULT_PARAMS, PRESETS, paramsToFlat, flatToParams, mergeParams, orderSettings } = VerdantParams;
const clamp = (v, a, b) => Math.max(a, Math.min(b, v));
const deg2rad = (d) => d * Math.PI / 180;
const V3 = {
  sub: (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]],
  scale: (a, s) => [a[0] * s, a[1] * s, a[2] * s],
  addS: (a, b, s) => [a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s],
  dot: (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2],
  cross: (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]],
  norm(a) { const l = Math.hypot(a[0], a[1], a[2]); return l > 1e-7 ? [a[0] / l, a[1] / l, a[2] / l] : [0, 1, 0]; }
};
const M4 = {
  persp(fov, aspect, n, f) {
    const t = 1 / Math.tan(fov * 0.5), nf = 1 / (n - f);
    return new Float32Array([t / aspect, 0, 0, 0, 0, t, 0, 0, 0, 0, (f + n) * nf, -1, 0, 0, 2 * f * n * nf, 0]);
  },
  lookAt(eye, tgt, up) {
    const z = V3.norm(V3.sub(eye, tgt)), x = V3.norm(V3.cross(up, z)), y = V3.cross(z, x);
    return new Float32Array([x[0], y[0], z[0], 0, x[1], y[1], z[1], 0, x[2], y[2], z[2], 0, -V3.dot(x, eye), -V3.dot(y, eye), -V3.dot(z, eye), 1]);
  },
  mul(a, b) {
    const o = new Float32Array(16);
    for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) o[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3];
    return o;
  }
};
// every nth needle a needle template's levels keep; must match cpp/src/GrowerFoliagePass.cpp
const NEEDLE_LOD_STEPS = [1, 2, 4, 8, 16];
// a leaf is drawn at the coarsest level whose rows are no more than this many pixels apart
const BLADE_LOD_PX = 4;
// a flower or fruit smaller than this on screen (Template.lodSize) is drawn at its second
// level (a hull, a corolla cone); a fruit smaller than the second, as its octahedron
const HULL_LOD_PX = 12, OCTAHEDRON_LOD_PX = 4;
const state = { ...DEFAULTS, ...PRESETS.apple, playbackGrowth: true };
let activePreset = 'apple';

// Leaves' colour over the year (PlantOutput.seasonKeys): spring, summer, autumn keys
const SEASON_GLSL = `
  uniform float uSeason, uKeys;        // the season drawn; this mesh's colour keys (1..3)
  uniform float uVTime;                // 1: the mesh has per-vertex timelines (aTL)
  uniform vec4 uSeasonKeys;
  float ramp(float a, float b, float x) { return b > a ? clamp((x - a) / (b - a), 0.0, 1.0) : (x >= a ? 1.0 : 0.0); }
  // an organ's size at x from its timeline (InstanceSet.timeline): grows .x..y, goes .z..w
  float organSize(vec4 t, float x) { return x < t.z ? ramp(t.x, t.y, x) : 1.0 - ramp(t.z, t.w, x); }
  vec3 keyedColour(vec3 c1, vec3 c2, vec3 c3) {
    if (uKeys < 2.5) return c1;
    return uSeason < uSeasonKeys.z ? mix(c1, c2, ramp(uSeasonKeys.x, uSeasonKeys.y, uSeason)) : mix(c2, c3, ramp(uSeasonKeys.z, uSeasonKeys.w, uSeason));
  }`;
const VS_MAIN = `#version 300 es
  layout(location=0) in vec3 aPos;
  layout(location=1) in vec3 aNorm;
  layout(location=2) in vec4 aUVOA;    // uv, order, AO
  layout(location=3) in vec3 aCol;
  layout(location=4) in vec3 aWind;
  layout(location=5) in vec4 aTL;      // per-vertex timeline (leaves: when they fall; stalks)
  layout(location=6) in vec3 aCol2;
  layout(location=15) in vec3 aCol3;
  layout(location=7) in vec3 aOrigin;  // growth origin (a stalk's site)
  layout(location=8) in vec3 aLoad;    // its move under the full crop (MeshStream.loadOffset; 0 when absent)
  layout(location=9) in vec3 aRate;    // a linear organ set's rate (LinearOrganSet; 0 when absent)
  uniform float uOrigin, uCrop;        // uCrop: the crop's weight now (PlantOutput.cropLoad)
  uniform float uRateX;                // a linear organ set's x - 1 (0 for other meshes)
  uniform mat4 uVP;
  uniform float uTime, uWind;
  ${SEASON_GLSL}
  out vec3 vN, vC, vW, vP;
  out float vOrd, vAO;
  void main() {
    float size = uVTime > 0.5 ? organSize(aTL, uSeason) : 1.0;
    if (size <= 0.0) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vN = vec3(0.0); vC = vec3(0.0); vW = vec3(0.0); vP = vec3(0.0); vOrd = 0.0; vAO = 0.0; return; }
    vec3 p0 = aPos + aRate * uRateX;
    vec3 p = (uOrigin > 0.5 ? aOrigin + (p0 - aOrigin) * size : p0) + aLoad * uCrop;
    float sway = aWind.x * uWind;
    float flut = aWind.y * uWind;
    p.x += sin(uTime * 1.7 + aWind.z + p.y * 0.08) * sway * 0.22 + sin(uTime * 5.2 + aWind.z * 2.0) * flut * 0.03;
    p.z += cos(uTime * 1.3 + aWind.z * 1.4) * sway * 0.16;
    gl_Position = uVP * vec4(p, 1.0);
    vP = p;
    vN = normalize(aNorm); vC = keyedColour(aCol, aCol2, aCol3); vW = aWind; vOrd = aUVOA.z; vAO = aUVOA.w;
  }`;

// Instances (InstanceSet, quantised): decoded with the set's ranges, the template
// vertex bent (a flower's or fruit's droop) and placed by the instance's turn and
// scale; the rest matches VS_MAIN
const VS_INST = `#version 300 es
  layout(location=0) in vec3 aPos;
  layout(location=1) in vec3 aNorm;
  layout(location=2) in vec4 aUVOA;    // uv, order, AO
  layout(location=3) in vec3 aCol;
  layout(location=4) in vec3 aWind;
  layout(location=5) in vec4 aTL;      // per-vertex timeline (a cluster's leaves)
  layout(location=6) in vec3 aCol2;    // a keyed colour's second key (summer; a fruit's ripe)
  layout(location=15) in vec3 aCol3;   // its third (autumn)
  layout(location=7) in vec3 iPos;     // unorm16 x 3 over uPosMin + uPosRange
  layout(location=8) in float iScale;  // float16
  layout(location=9) in vec4 iQuat;    // snorm16 x 4
  layout(location=10) in vec4 iMisc;   // unorm8: AO, colour, sway, flutter
  layout(location=11) in vec4 iPhOrd;  // bytes: phase (unorm16, low byte first), order x 20, 0
  layout(location=12) in vec4 iBend;   // bytes: direction (int8 x 2), curvature (unorm16)
  layout(location=13) in vec3 iLoad;   // snorm16 x 3 (x uLoadMax); 0 when absent
  layout(location=14) in vec4 iTime;   // unorm8 x 4 over uTMin + uTRange; 0 when absent
  uniform mat4 uVP;
  uniform float uTime, uWind, uCrop;
  uniform float uKind;                 // the instances' timelines: 0 none, 1 organ, 2 fruit (by season)
  uniform vec3 uPosMin, uPosRange;     // the set's ranges (InstanceSet)
  uniform vec2 uColRange, uPhRange;
  uniform float uSwayMax, uNormalUp, uBendMax, uLoadMax;
  uniform vec4 uTMin, uTRange;
  uniform float uTStream;              // 1: per-instance times (iTime), 0: the set's (uTMin)
  // growth playback (InstanceSet.life): at growth time uGrow (years) an instance shows from
  // it appears until it is gone. uLifeMode 1: both in iBend's slot (a set with no bend:
  // unorm16 x 2 over uLifeMax, 65535 never gone); 2: appear only, in the record's spare
  // byte 23 (iPhOrd.w, x uLifeMax / 255: flowers and fruit that bend). uLeafScale: the
  // leaves' size for the age; uGrowIn (years): a twig cluster grows in over this;
  // uSwellUntil (years, 0: off): InstanceSet.swells
  uniform float uGrow, uLifeMode, uLifeMax, uLeafScale, uGrowIn, uSwellUntil;
  float swelling(float at, float appear) { float s = clamp((at - appear) / max(1e-6, uSwellUntil - appear), 0.0, 1.0); return s * s * (3.0 - 2.0 * s); }
  vec3 qrot(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
  ${SEASON_GLSL}
  out vec3 vN, vC, vW, vP;
  out float vOrd, vAO;
  void main() {
    // a flower's or fruit's size and ripeness now (InstanceSet.timeline)
    // times: codes 0 always (-2), 255 never (3), 1..254 over the set's ranges
    vec4 tc = floor(iTime * 255.0 + 0.5);
    vec4 tl = uTStream > 0.5 ? mix(mix(uTMin + (tc - 1.0) / 253.0 * uTRange, vec4(-2.0), step(tc, vec4(0.5))), vec4(3.0), step(vec4(254.5), tc)) : uTMin;
    float size = 1.0, ripe = 0.0, appear = 0.0, gone = 1e9;
    if (uLifeMode > 1.5) appear = iPhOrd.w / 255.0 * uLifeMax;
    else if (uLifeMode > 0.5) { appear = iBend.x / 65534.0 * uLifeMax; gone = iBend.y > 65534.5 ? 1e9 : iBend.y / 65534.0 * uLifeMax; }
    if (uLifeMode > 0.5 && (appear > uGrow || gone <= uGrow)) size = 0.0;
    else if (uKind > 1.5) { size = uSeason >= tl.w ? 0.0 : ramp(tl.x, tl.y, uSeason); ripe = ramp(tl.x, tl.z, uSeason); }
    else if (uKind > 0.5) size = organSize(tl, uSeason);
    if (uVTime > 0.5) size *= organSize(aTL, uSeason) > 0.0 ? 1.0 : 0.0;
    size *= uLeafScale;
    if (uGrowIn > 0.0) size *= clamp((uGrow - appear) / uGrowIn, 0.15, 1.0);
    if (uSwellUntil > 0.0) { float now = swelling(uGrow, appear); size *= now < 0.05 ? 0.0 : now / max(1e-6, swelling(uLifeMax, appear)); }
    if (size <= 0.0) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vN = vec3(0.0); vC = vec3(0.0); vW = vec3(0.0); vP = vec3(0.0); vOrd = 0.0; vAO = 0.0; return; }
    vec3 q = aPos, n = aNorm;
    float th = uLifeMode > 0.5 && uLifeMode < 1.5 ? 0.0 : (iBend.z + iBend.w * 256.0) / 65535.0 * uBendMax;
    if (th > 1e-6) {
      vec2 b = vec2(iBend.x > 127.5 ? iBend.x - 256.0 : iBend.x, iBend.y > 127.5 ? iBend.y - 256.0 : iBend.y) / 127.0;
      float ph = th * aPos.z, c = cos(ph), s = sin(ph);
      float h = dot(aPos.xy, b), nh = dot(aNorm.xy, b);
      vec2 r = aPos.xy - h * b, nr = aNorm.xy - nh * b;
      q = vec3(r + ((1.0 - c) / th + h * c) * b, s / th - h * s);
      n = vec3(nr + (aNorm.z * s + nh * c) * b, aNorm.z * c - nh * s);
    }
    vec4 qt = normalize(iQuat);
    vec3 p = uPosMin + iPos * uPosRange + iLoad * (uLoadMax * uCrop) + qrot(qt, q) * (iScale * size);
    vec3 wn = normalize(qrot(qt, n));
    float phase = uPhRange.x + (iPhOrd.x + iPhOrd.y * 256.0) / 65535.0 * (uPhRange.y - uPhRange.x);
    vec3 w = vec3(iMisc.z * uSwayMax, min(iMisc.w + aWind.y, 1.0), phase);
    float sway = w.x * uWind;
    float flut = w.y * uWind;
    p.x += sin(uTime * 1.7 + w.z + p.y * 0.08) * sway * 0.22 + sin(uTime * 5.2 + w.z * 2.0) * flut * 0.03;
    p.z += cos(uTime * 1.3 + w.z * 1.4) * sway * 0.16;
    gl_Position = uVP * vec4(p, 1.0);
    vP = p;
    vec3 col = uKind > 1.5 ? mix(aCol, aCol2, ripe) : keyedColour(aCol, aCol2, aCol3);
    vN = wn; vC = clamp(col * mix(uColRange.x, uColRange.y, iMisc.y), 0.0, 1.0); vW = w; vOrd = iPhOrd.z / 20.0; vAO = iMisc.x * aUVOA.w;
  }`;

const RIB_FADE_REACH = 2.5;   // (base radii of a branch, along its parent)
const BARK_PATTERNS = ['Smooth', 'Furrowed', 'Plated', 'Scaly', 'PeelingPapery', 'ExfoliatingPatches', 'Fibrous', 'Lenticellate', 'RingScarred', 'LeafBases'];   // wood.barkPattern, BARK_GLSL's kinds
const TUBE_TEX_W = 2048;   // texels a row in the tube textures (VS_TUBE, uploadTubes)
// Tubes (PlantOutput.tubes, TubeSet): the wood drawn from its
// points at the growth time uGrow (years) with no mesh. Points and tubes are integer
// textures (the 24- and 16-byte records as they come); a segment (two points of a
// tube) is one instance, its vertex id a ring (0, 1) and a side; a tube's tip is one
// instance of a dome (rings 0..3). A point formed after uGrow is hidden; the growing
// tip runs toward the next point. Wind and the crop's move as VS_MAIN.
// The helpers that read a point (VS_TUBE, and the bake: FS_TUBE_BAKE)
const TUBE_FUNCS = `
  uniform usampler2D uPts0, uPts1;         // point bytes 0..15, 16..27
  uniform isampler2D uLoad;                // the points' moves under the full crop
  uniform usampler2D uAoK;                 // the points' AO at 1, 2, 4, 6 eighths of the age (TubeSet.aoKeys)
  uniform int uHasLoad, uHasAoK;
  uniform vec3 uPosMin, uPosRange;
  uniform float uTimeMax, uAge, uRadiusMax, uLoadMax, uCrop;
  const int TW = ${TUBE_TEX_W};
  ivec2 at(uint i) { return ivec2(int(i % uint(TW)), int(i / uint(TW))); }
  uvec4 P0(uint i) { return texelFetch(uPts0, at(i), 0); }
  uvec4 P1(uint i) { return texelFetch(uPts1, at(i), 0); }
  float s8(uint b) { return max(-1.0, float(int(b) - (b > 127u ? 256 : 0)) / 127.0); }
  vec3 pos(uint i) {
    uvec4 a = P0(i);
    vec3 p = uPosMin + vec3(float(a.x & 0xffffu), float(a.x >> 16), float(a.y & 0xffffu)) / 65535.0 * uPosRange;
    if (uHasLoad == 1) p += vec3(texelFetch(uLoad, at(i), 0).xyz) / 32767.0 * uLoadMax * uCrop;
    return p;
  }
  float formed(uint i) { return float(P0(i).z & 0xffffu) / 65535.0 * uTimeMax; }
  vec3 frameNormal(uint i) {   // octahedral
    uvec4 a = P0(i);
    float u = s8((a.y >> 16) & 0xffu), v = s8(a.y >> 24), z = 1.0 - abs(u) - abs(v);
    vec3 n = z < 0.0 ? vec3((1.0 - abs(v)) * (u < 0.0 ? -1.0 : 1.0), (1.0 - abs(u)) * (v < 0.0 ? -1.0 : 1.0), z) : vec3(u, v, z);
    return normalize(n);
  }
  // the radius at t from the point's six keys (linear, held outside)
  float radius(uint i, float end, float t) {
    uvec4 a = P0(i), b = P1(i);
    float f = float(a.z & 0xffffu) / 65535.0 * uTimeMax, span = max(0.0, end - f);
    float rl = float(a.z >> 16) / 65535.0 * uRadiusMax;   // the largest key's
    uint tb[5] = uint[5](a.w & 0xffu, (a.w >> 8) & 0xffu, (a.w >> 16) & 0xffu, a.w >> 24, b.x & 0xffu);
    uint qb[6] = uint[6]((b.x >> 8) & 0xffu, (b.x >> 16) & 0xffu, b.x >> 24, b.y & 0xffu, (b.y >> 8) & 0xffu, b.z >> 24);
    float q = float(qb[0]) / 255.0, t0 = f, r0 = rl * q * q;
    if (t <= t0) return r0;
    for (int k = 0; k < 5; k++) {
      float t1 = f + float(tb[k]) / 255.0 * span;
      q = float(qb[k + 1]) / 255.0;
      float r1 = rl * q * q;
      if (t <= t1) return t1 > t0 ? mix(r0, r1, (t - t0) / (t1 - t0)) : r1;
      t0 = t1; r0 = r1;
    }
    return r0;
  }
  // the AO at t: the keys' (linear between, held before the first), the record's at the age
  float aoAt(uint i, float rec, float t) {
    if (uHasAoK == 0) return rec;
    uint w = texelFetch(uAoK, at(i), 0).x;
    float a[5] = float[5](float(w & 0xffu) / 255.0, float((w >> 8) & 0xffu) / 255.0, float((w >> 16) & 0xffu) / 255.0, float(w >> 24) / 255.0, rec);
    float tk[5] = float[5](0.125, 0.25, 0.5, 0.75, 1.0);
    float x = t / max(uAge, 1e-6);
    if (x <= tk[0]) return a[0];
    for (int q = 1; q < 5; q++) if (x <= tk[q]) return mix(a[q - 1], a[q], (x - tk[q - 1]) / (tk[q] - tk[q - 1]));
    return rec;
  }
`;
const VS_TUBE = `#version 300 es
  precision highp float; precision highp int;
  precision highp usampler2D; precision highp isampler2D; precision highp sampler2D;
  layout(location=0) in uvec2 iSeg;        // a segment: its first point, its tube; a tip: its tube
  uniform usampler2D uTubes;               // tube records
  uniform sampler2D uBakeA, uBakeB;        // baked at uGrow: position and radius; formed time and AO
  uniform sampler2D uLen;                  // each point's length along its tube from the tube's base (m)
  uniform int uSides, uTip, uStep, uBaked, uCone, uRings;
  uniform int uGrown;                      // 1: every point has formed by uGrow (not looked up)
  uniform float uJunction, uRootJunction;  // TubeSet.junctionSwell, rootJunctionSwell
  uniform vec4 uRib;                       // TubeSet.crossSection: ribCount, ribDepth, buttressCount, buttressReach
  uniform vec3 uPad;                       // and padWidth, padThickness, padRadius
  uniform vec3 uTint[4];
  uniform float uSeason; uniform vec2 uDieDown;   // tubes.dieDown, or a span past the year's end
  uniform vec2 uPhRange;
  uniform float uSwayMax, uGrow;
  uniform mat4 uVP;
  uniform float uTime, uWind;
  uniform vec3 uEye; uniform float uThin;  // the thinnest a tube is drawn, in radians at the eye (TUBE_THIN_PX)
  out vec3 vN, vC, vW, vP;
  out float vOrd, vAO;
  out vec4 vBark;                          // for the bark's pattern (BARK_GLSL)
  ${TUBE_FUNCS}
  float bLen(uint i) { return texelFetch(uLen, at(i), 0).x; }
  // a point's values at uGrow: baked (once a growth time, not at every vertex) or worked out
  vec3 bPos(uint i) { return uBaked == 1 ? texelFetch(uBakeA, at(i), 0).xyz : pos(i); }
  float bFormed(uint i) { return uBaked == 1 ? texelFetch(uBakeB, at(i), 0).x : formed(i); }
  float bRadius(uint i, float end) { return uBaked == 1 ? texelFetch(uBakeA, at(i), 0).w : radius(i, end, uGrow); }
  float bAO(uint i, float rec) { return uBaked == 1 ? texelFetch(uBakeB, at(i), 0).y : aoAt(i, rec, uGrow); }
  vec3 tintColour(float x) { float s = clamp(x, 0.0, 1.0) * 3.0; int k = min(int(s), 2); return mix(uTint[k], uTint[k + 1], s - float(k)); }
  void hide() { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vN = vec3(0.0); vC = vec3(0.0); vW = vec3(0.0); vP = vec3(0.0); vOrd = 0.0; vAO = 0.0; vBark = vec4(0.0); }
  void main() {
    uint tube = uTip == 1 ? iSeg.x : iSeg.y;
    uvec4 T = texelFetch(uTubes, at(tube), 0);
    uint first = T.x, last = T.x + (T.y & 0xffffu) - 1u, dc = T.w & 0xffffu;
    float death = dc == 0xffffu ? 1e9 : float(dc) / 65534.0 * uAge, end = min(uAge, death), t = uGrow;
    bool grown = uGrown == 1;
    if (death <= t || (!grown && bFormed(first) > t)) { hide(); return; }
    int around = uSides == 2 ? 2 : uSides + 1;   // (a ribbon: its two edges)
    int ring = gl_VertexID / around, side = gl_VertexID - ring * around;
    if (uCone == 1 && ring == 1) ring = 3;   // (a small tube's tip: a cone, its rings 0 and 3)
    // the ring's point k (and, growing, how far toward the next): a segment's ring 0 or
    // its last, or the tip (the last point formed by t); between, a segment's rings at s
    // along a Catmull-Rom curve through its points k0 and k
    uint k, k0 = iSeg.x; float grow = 1.0, s = 0.0;
    if (uTip == 1) {
      uint lo = grown ? last : first, hi = last;   // (formed times rise along a tube)
      while (lo < hi) { uint mid = (lo + hi + 1u) / 2u; if (bFormed(mid) <= t) lo = mid; else hi = mid - 1u; }
      k = lo;
      if (k < last) { float f0 = bFormed(k), f1 = bFormed(k + 1u); grow = f1 > f0 ? clamp((t - f0) / (f1 - f0), 0.0, 1.0) : 1.0; k = k + 1u; }
      k0 = k;
    } else {
      // (a segment spans uStep points: a small tube far off is drawn over fewer)
      s = float(ring) / float(uRings - 1);
      k = min(k0 + uint(uStep), last);
      if (!grown && bFormed(k0) > t) { hide(); return; }
      if (!grown && bFormed(k) > t) {
        uint q = k0;   // (the last point formed by t, and toward the next)
        while (q + 1u < k && bFormed(q + 1u) <= t) q++;
        float f0 = bFormed(q), f1 = bFormed(q + 1u); grow = f1 > f0 ? clamp((t - f0) / (f1 - f0), 0.0, 1.0) : 0.0; k = q + 1u;
        grow *= s; s = 0.0;   // (growing: its rings straight on to the growing end)
        if (ring == 0) { k = k0; grow = 1.0; }
      } else if (ring == 0) k = k0;
    }
    vec3 pk, c, tan; float r;
    if (uBaked == 1) { vec4 baked = texelFetch(uBakeA, at(k), 0); pk = baked.xyz; r = baked.w; } else { pk = pos(k); r = radius(k, end, uGrow); }
    c = pk;
    uint kp = k;   // (the point whose wind, tint and AO the ring takes; between, both mixed)
    if (s > 0.0 && s < 1.0) {
      vec3 a = bPos(k0), m0 = (pk - bPos(k0 > first ? k0 - 1u : k0)) * 0.5, m1 = (bPos(min(k + 1u, last)) - a) * 0.5;
      float s2 = s * s, s3 = s2 * s;
      c = (2.0 * s3 - 3.0 * s2 + 1.0) * a + (s3 - 2.0 * s2 + s) * m0 + (-2.0 * s3 + 3.0 * s2) * pk + (s3 - s2) * m1;
      tan = normalize((6.0 * s2 - 6.0 * s) * a + (3.0 * s2 - 4.0 * s + 1.0) * m0 + (-6.0 * s2 + 6.0 * s) * pk + (3.0 * s2 - 2.0 * s) * m1 + vec3(0.0, 1e-9, 0.0));
      // (the radius on a curve as well, held between its ends: no kink at a point)
      float r0 = bRadius(k0, end), rm = k0 > first ? bRadius(k0 - 1u, end) : r0, rn = k < last ? bRadius(k + 1u, end) : r;
      r = clamp((2.0 * s3 - 3.0 * s2 + 1.0) * r0 + (s3 - 2.0 * s2 + s) * (r - rm) * 0.5 + (-2.0 * s3 + 3.0 * s2) * r + (s3 - s2) * (rn - r0) * 0.5, min(r0, r), max(r0, r));
      kp = k0;
    } else {
      tan = normalize(bPos(min(k + 1u, last)) - bPos(k > first ? k - 1u : k) + vec3(0.0, 1e-9, 0.0));
      if (grow < 1.0) { vec3 pb = bPos(k - 1u); c = mix(pb, pk, grow); tan = normalize(pk - pb + vec3(0.0, 1e-9, 0.0)); }
    }
    // where it leaves its parent's bark: the collar and the fillet into it (TubeSet.junctionSwell)
    uint parent = (T.y >> 16) | ((T.z & 0xffffu) << 16);
    float swell = ((T.w >> 24) & 16u) != 0u ? uRootJunction : uJunction;
    float ribsIn = 1.0;   // (a profiled tube's ribs rise out of a round base as it leaves its parent)
    vec3 seat = vec3(0.0), seatAxis = vec3(0.0); float seatBark = 0.0, seatRadius = 0.0; bool seatAtTip = false;   // (the parent's axis there, for the surface's turn into its bark)
    if (swell > 0.0 && parent != 0xffffffffu && k0 - first < 12u && uStep == 1 && uSides != 2) {   // (not a ribbon's: under a pixel)
      uvec4 PT = texelFetch(uTubes, at(parent), 0);
      uint pc = PT.w & 0xffffu, pk0 = PT.x + (T.z >> 16);
      float pend = min(uAge, pc == 0xffffu ? 1e9 : float(pc) / 65534.0 * uAge);
      vec3 pp = bPos(pk0);
      float rp = bRadius(pk0, pend), rb = bRadius(first, end);
      if (distance(bPos(first), pp) < rp * 0.75 + 1e-4) {
        // (d: from the parent's axis, or past its tip from the tip)
        uint pfirst = PT.x, plast = PT.x + (PT.y & 0xffffu) - 1u;
        vec3 pt = normalize(bPos(min(pk0 + 1u, plast)) - bPos(pk0 > pfirst ? pk0 - 1u : pk0) + vec3(0.0, 1e-9, 0.0));
        float along = dot(c - pp, pt);
        if (pk0 == plast) along = min(along, 0.0);
        // (the bark of a ribbed parent: its ribs' valleys, so the collar starts where the tube first shows)
        float bark = rp * (((PT.w >> 24) & 32u) != 0u ? 1.0 - uRib.y : 1.0);
        float d = length(c - pp - pt * along), x = clamp((d - bark) / max(1e-6, 1.5 * rb), 0.0, 1.0);
        // (a branch leaving along its parent swells less: its collar lies in the parent's wood)
        float lean = dot(normalize(bPos(min(first + 1u, last)) - bPos(first) + vec3(0.0, 1e-9, 0.0)), pt);
        r = min(r * (1.0 + swell * (1.0 - lean * lean) * (1.0 - x) * (1.0 - x)), max(r, 0.9 * bark)); // a fork swells no wider than its parent
        if (d < bark) r = min(r, bark * (0.7 + 0.2 * d / bark));   // (within the parent: under its bark)
        ribsIn = x * x * (3.0 - 2.0 * x);
        seat = pp; seatAxis = pt; seatBark = bark; seatRadius = max(rb, 1e-5); seatAtTip = pk0 == plast;
      }
    }
    r = max(r, uThin * distance(c, uEye));
    vec3 nf = vec3(0.0, 1.0, 0.0);   // (a round ribbon has no use for its frame)
    if (uSides != 2 || ((T.w >> 24) & 32u) != 0u) nf = s > 0.0 && s < 1.0 ? mix(frameNormal(k0), frameNormal(k), s) : frameNormal(k);
    nf = nf - tan * dot(nf, tan);
    nf = dot(nf, nf) > 1e-8 ? normalize(nf) : normalize(cross(tan, abs(tan.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
    vec3 bf = cross(tan, nf);
    float th = float(side) / float(uSides) * 6.28318530718;
    float ct = cos(th), st = sin(th), phi = uTip == 1 ? float(ring) / 3.0 * 1.57079632679 : 0.0;   // (phi: up a dome over the tip)
    // the cross-section: round, or a profiled tube's ribs, flattened pad or buttresses
    float rx = r, ry = r, slope = 0.0, shade = 1.0;
    if (((T.w >> 24) & 32u) != 0u) {
      float fade = cos(phi);
      if (uRib.x > 0.0) {
        // a ribbed tube's ribs fade round the base of a branch it bears
        uint borne = texelFetch(uPts1, at(kp), 0).w;
        if (borne != 0u) {
          uvec4 BT = texelFetch(uTubes, at(borne - 1u), 0);
          uint bfirst = BT.x, blast = BT.x + (BT.y & 0xffffu) - 1u, bdc = BT.w & 0xffffu;
          if (bFormed(bfirst) <= t) {
            vec3 pj = bPos(bfirst), out_ = normalize(bPos(min(bfirst + 1u, blast)) - pj + vec3(0.0, 1e-9, 0.0)), rel = c + (nf * ct + bf * st) * r - pj;
            float rb2 = bRadius(bfirst, min(uAge, bdc == 0xffffu ? 1e9 : float(bdc) / 65534.0 * uAge));
            ribsIn *= smoothstep(1.1 * rb2, 2.2 * rb2, length(rel - out_ * max(0.0, dot(rel, out_))));
          }
        }
        float depth = uRib.y * fade * ribsIn * clamp((float(uSides) - 2.0 * uRib.x) / (2.0 * uRib.x), 0.0, 1.0);   // (no ribs where too few sides to show them)
        rx = ry = r * (1.0 + depth * cos(th * uRib.x));
        slope = -r * depth * uRib.x * sin(th * uRib.x);
        shade = 0.86 + 0.14 * cos(th * uRib.x) * fade;
      } else if (uPad.z > 0.0) {
        float padded = min(r, uPad.z), excess = max(0.0, r - uPad.z);
        rx = padded * uPad.x + excess; ry = padded * uPad.y + excess;
      }
      uint order = (T.w >> 16) & 0xffu;
      float along = float(k - first) / float(max(1u, last - first));
      float bf2 = order == 0u && uRib.z > 0.0 ? pow(max(0.0, 1.0 - along / 0.45), 1.8) * fade : 0.0, bc = cos(th * uRib.z);
      if (bf2 > 0.002 && bc > 0.0) {
        float add = r * uRib.w * bf2 * pow(bc, 5.0);
        rx += add; ry += add;
        slope += -r * uRib.w * bf2 * 5.0 * pow(bc, 4.0) * uRib.z * sin(th * uRib.z);
      }
    }
    vec3 radial = nf * ct + bf * st, n = radial, p;
    if (rx != ry || slope != 0.0) {
      vec3 around = nf * (-st * rx + ct * slope) + bf * (ct * rx + st * slope);
      n = abs(slope) > 1e-7 ? normalize(cross(around, tan)) : normalize(nf * (ct / max(1e-5, rx)) + bf * (st / max(1e-5, ry)));
    }
    vec3 rim = nf * (ct * rx) + bf * (st * ry);
    if (uSides == 2) {
      // a ribbon facing the eye, as wide as the tube is seen from there, its normals a round stem's
      vec3 toEye = normalize(uEye - c), across = normalize(cross(tan, toEye) + vec3(1e-9, 0.0, 0.0));
      float edge = side == 0 ? -1.0 : 1.0;
      rim = across * (edge * length(vec2(rx * dot(across, nf), ry * dot(across, bf))));
      n = normalize(across * (edge * 0.8) + toEye * 0.6);
    }
    if (uTip == 1) {   // a dome over the tip, as the mesh's three cap rings
      p = c + tan * (sin(phi) * max(rx, ry) * 0.65) + rim * max(1e-4, cos(phi));
      n = normalize(n * cos(phi) + tan * sin(phi));
    } else {
      p = c + rim;
    }
    // where it comes out of its parent its surface turns into the parent's bark (TubeSet.junctionSwell)
    if (seatRadius > 0.0 && uTip != 1) {
      vec3 q = p - seat;
      float past = dot(q, seatAxis);
      vec3 fromAxis = q - seatAxis * (seatAtTip ? min(past, 0.0) : past);
      float away = length(fromAxis);
      n = normalize(mix(n, fromAxis / max(away, 1e-6), 0.85 * (1.0 - smoothstep(seatBark, seatBark + 1.2 * seatRadius, away))));
    }
    uvec4 b = P1(kp), b1 = b;
    if (kp != k) b1 = P1(k);
    float w = kp == k ? 0.0 : s;
    float sway = mix(float(b.z & 0xffu), float(b1.z & 0xffu), w) / 255.0 * uSwayMax, flut = mix(float((b.z >> 8) & 0xffu), float((b1.z >> 8) & 0xffu), w) / 255.0;
    float ph = uPhRange.x + mix(float((b.z >> 16) & 0xffu), float((b1.z >> 16) & 0xffu), w) / 255.0 * (uPhRange.y - uPhRange.x);
    p.x += sin(uTime * 1.7 + ph + p.y * 0.08) * sway * uWind * 0.22 + sin(uTime * 5.2 + ph * 2.0) * flut * uWind * 0.03;
    p.z += cos(uTime * 1.3 + ph * 1.4) * sway * uWind * 0.16;
    gl_Position = uVP * vec4(p, 1.0);
    vP = p; vN = n;
    float tint = mix(float(b.y >> 24), float(b1.y >> 24), w) / 255.0;
    vec3 stem = tintColour(tint);
    if (tint > 0.34 && tint < 0.995) stem = mix(stem, uTint[0], smoothstep(uDieDown.x, uDieDown.y, uSeason));
    vC = stem * shade;
    // (each tube's pattern starts at its own place; bark and dead bark, not green stems)
    float along = 0.0;   // (three sides or fewer: no pattern to place, progTubeFar)
    if (uSides > 3) { along = bLen(kp); if (kp != k) along = mix(along, bLen(k), w); }
    vBark = vec4(ct * rx, st * ry, along + float(tube % 89u) * 0.731, 1.0 - smoothstep(0.38, 0.6, tint));
    vW = vec3(sway, flut, ph); vOrd = float((T.w >> 16) & 0xffu);
    vAO = bAO(kp, float((b.y >> 16) & 0xffu) / 255.0);
    if (kp != k) vAO = mix(vAO, bAO(k, float((b1.y >> 16) & 0xffu) / 255.0), w);
  }`;

// The bake (bakeTubes): each point's values at the growth time, once, into float
// textures the tube vertices read (a point is read by some 20 to 50 of them): its
// position with the crop's move, its radius from its keys, its formed time and AO. A
// full-screen triangle over a TUBE_TEX_W-wide target, a pixel a point
const VS_TUBE_BAKE = `#version 300 es
  void main() { gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0); }`;
const FS_TUBE_BAKE = `#version 300 es
  precision highp float; precision highp int;
  precision highp usampler2D; precision highp isampler2D; precision highp sampler2D;
  uniform sampler2D uEnd;   // each point's tube's end: the age, or its death if before
  uniform float uGrow;
  layout(location=0) out vec4 oA;
  layout(location=1) out vec4 oB;
  ${TUBE_FUNCS}
  void main() {
    ivec2 c = ivec2(gl_FragCoord.xy);
    uint i = uint(c.y * TW + c.x);
    oA = vec4(pos(i), radius(i, texelFetch(uEnd, c, 0).x, uGrow));
    oB = vec4(formed(i), aoAt(i, float((P1(i).y >> 16) & 0xffu) / 255.0, uGrow), 0.0, 1.0);
  }`;

// Parametric organs (OrganSet, docs/parametric-organs.md), at the age fraction uX, as the
// generator makes them: one instance an organ, its inputs a texture row, the vertex from
// gl_VertexID. BLADE_GLSL is bladeMesh (the walk along a blade's frames from its base to
// the vertex's row); VS_ORGAN draws blade sets, VS_FROND fronds (frondMesh: the rachis
// walk to a pinna, then its blade; the stipe and rachis tubes). The rest as VS_MAIN.
const ORGAN_TEXELS = 11, ORGAN_TEX_ROW = 64;   // texels an organ; organs a texture row
const FROND_TEXELS = 10;                       // texels a frond's inputs (its draws after them)
const BLADE_GLSL = `
  uniform float uX;
  uniform float uPeakPow, uVFold, uNBias, uSag, uApex, uBase, uLobes, uLobeDepth, uSerr, uTeeth, uRuffleRad, uBendDeg, uVarieg, uCoil, uGrav, uFloor, uThick;
  uniform vec3 uVarCol, uGravDir, uUp, uAbax;
  uniform mat4 uVP;
  uniform float uTime, uWind;
  ${SEASON_GLSL}
  out vec3 vN, vC, vW, vP;
  out float vOrd, vAO;
  const float PI = 3.14159265358979;
  vec3 nrm(vec3 a) { float l = length(a); return l > 1e-7 ? a / l : vec3(0.0, 1.0, 0.0); }
  vec3 perp(vec3 v, vec3 t) { return v - t * dot(v, t); }
  void hide() { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vN = vec3(0.0); vC = vec3(0.0); vW = vec3(0.0); vP = vec3(0.0); vOrd = 0.0; vAO = 0.0; }
  // a blade's vertex (row s, column c; under: its underside), bladeMesh's walk step for step
  void bladeVertex(vec3 base, vec3 sDir, vec3 sHint, float len, float halfW, float arch, float camber, float ruffle, float pet,
      float phase, float tint, vec3 k1, vec3 k2, vec3 k3, int rows, int cols, int s, int c, int under,
      out vec3 pt, out vec3 n, out vec3 c1, out vec3 c2, out vec3 c3, out float aoMul, out float u) {
    float du = 1.0 / float(rows), ds = len * du, coil = (1.0 - uX) * uCoil;
    vec3 p = base, d = nrm(sDir);
    vec3 side = -nrm(perp(sHint, d));
    vec3 up = nrm(cross(side, d));
    for (int k = 0; k < s; k++) {
      float uk = float(k) * du;
      if (uBendDeg != 0.0 && pet > 0.01 && uk < pet && float(k + 1) * du >= pet) {
        float ba = radians(uBendDeg);
        d = nrm(d * cos(ba) - up * sin(ba));
        side = nrm(perp(side, d)); up = nrm(cross(side, d));
      }
      float ib = (arch + coil * pow(uk, 1.5)) * du, gb = uGrav * uSag * 0.42 * ds;
      vec3 fB = -up * ib + perp(uGravDir, d) * gb;
      float fm = length(fB);
      if (fm > 1e-5) {
        float ang = min(0.62, fm);
        vec3 nd = nrm(d * cos(ang) + (fB / fm) * sin(ang));
        side = nrm(perp(side, nd)); up = nrm(cross(side, nd)); d = nd;
      }
      p += d * ds;
      float h = dot(p, uUp);
      if (h < uFloor) {
        p += uUp * (uFloor - h);
        if (dot(d, uUp) < 0.0) { d = nrm(d - uUp * dot(d, uUp)); side = nrm(perp(side, d)); up = nrm(cross(side, d)); }
      }
    }
    u = float(s) * du;
    float hw, lu = 0.0;
    if (u < pet && pet > 0.01) hw = max(0.0015, halfW * 0.045);
    else {
      lu = clamp((u - pet) / max(0.05, 1.0 - pet), 0.0, 1.0);
      float tw = pow(lu, uPeakPow);
      // (the ends closed: sin(pi) is not 0 in floats)
      float env = (tw <= 0.0 || tw >= 1.0) ? 0.0 : sin(tw * PI);
      float sh = tw > 0.5 ? uApex : uBase;
      if (sh > 0.001) env = env > 1e-9 ? pow(env, 1.0 - 0.85 * clamp(sh, 0.0, 1.0)) : 0.0;
      hw = halfW * env;
      if (uLobes > 0.0) hw *= 1.0 - clamp(uLobeDepth, 0.0, 0.95) * pow(1.0 - abs(sin(PI * uLobes * lu)), 2.2);
      if (uSerr > 0.01) hw *= 1.0 + uSerr * pow(abs(sin(lu * PI * uTeeth)), 2.6) * sin(lu * PI);
    }
    float halfC = float(cols - 1) * 0.5, x = (float(c) - halfC) / halfC, ax = abs(x);
    float lift = sin(uVFold) * hw * ax + camber * hw * 0.55 * x * x + ruffle * hw * 0.34 * x * x * pow(u, 0.7) * sin(u * uRuffleRad + phase + x * 1.6);
    pt = p + side * (x * hw * cos(uVFold)) + up * lift;
    float h = dot(pt, uUp);
    if (h < uFloor) pt += uUp * (uFloor - h);
    n = nrm(mix(nrm(up - side * (x * (sin(uVFold) + camber * 0.5))), vec3(0.0, 1.0, 0.0), uNBias));
    float cm = tint * mix(0.88, 1.12, u), vm = uVarieg > 0.01 ? uVarieg * clamp((ax - 0.52) * 2.2, 0.0, 1.0) : 0.0;
    c1 = clamp(mix(k1 * cm, uVarCol, vm), 0.0, 1.0); c2 = clamp(mix(k2 * cm, uVarCol, vm), 0.0, 1.0); c3 = clamp(mix(k3 * cm, uVarCol, vm), 0.0, 1.0);
    aoMul = 1.0;
    if (under == 1) {
      pt -= up * (uThick * sin(pow(lu, 0.55) * PI) * (1.0 - x * x));
      float hb = dot(pt, uUp);
      if (hb < uFloor) pt += uUp * (uFloor - hb);
      n = nrm(-up + side * (x * 0.75));
      c1 = clamp(uAbax * tint, 0.0, 1.0); c2 = c1; c3 = c1; aoMul = 0.85;
    }
  }
  // the vertex out: grown from base by its timeline, swayed, as VS_MAIN
  void emitVertex(vec3 pt, vec3 n, vec3 c1, vec3 c2, vec3 c3, vec3 base, float timed, vec4 tl, vec3 w, float ord, float ao) {
    float size = timed > 0.5 ? organSize(tl, uSeason) : 1.0;
    if (size <= 0.0) { hide(); return; }
    pt = base + (pt - base) * size;
    float sway = w.x * uWind, flut = w.y * uWind;
    pt.x += sin(uTime * 1.7 + w.z + pt.y * 0.08) * sway * 0.22 + sin(uTime * 5.2 + w.z * 2.0) * flut * 0.03;
    pt.z += cos(uTime * 1.3 + w.z * 1.4) * sway * 0.16;
    gl_Position = uVP * vec4(pt, 1.0);
    vP = pt; vN = n; vC = keyedColour(c1, c2, c3); vW = w; vOrd = ord; vAO = ao;
  }`;
const VS_ORGAN = `#version 300 es
  precision highp float; precision highp int;
  uniform highp sampler2D uOrg;
  uniform int uRows, uCols;
  ${BLADE_GLSL}
  vec4 R(int j) { int i = gl_InstanceID; return texelFetch(uOrg, ivec2((i % ${ORGAN_TEX_ROW}) * ${ORGAN_TEXELS} + j, i / ${ORGAN_TEX_ROW}), 0); }
  void main() {
    vec4 r0 = R(0), r1 = R(1), r2 = R(2), r3 = R(3), r4 = R(4), r5 = R(5), r6 = R(6), r7 = R(7), r8 = R(8), r9 = R(9), r10 = R(10);
    vec3 base = vec3(r0.xyz) + vec3(r0.w, r1.xy) * uX;
    float len = r3.x + r3.y * uX;
    // (a thick blade: the underside shell, a second layer of the grid)
    int grid = (uRows + 1) * uCols, vid = gl_VertexID, under = vid >= grid ? 1 : 0;
    if (under == 1) vid -= grid;
    int s = vid / uCols, c = vid - s * uCols;
    vec3 pt, n, c1, c2, c3; float aoMul, u;
    bladeVertex(base, vec3(r1.zw, r2.x), r2.yzw, len, len * r3.z * 0.5, r3.w, r4.x, r4.y, r4.z, r6.x, r4.w,
      r8.xyz, vec3(r8.w, r9.xy), vec3(r9.zw, r10.x), uRows, uCols, s, c, under, pt, n, c1, c2, c3, aoMul, u);
    emitVertex(pt, n, c1, c2, c3, base, r6.z, r7, vec3(r5.x, clamp(r5.y + u * 0.5, 0.0, 1.0), r5.z), r6.y, clamp(r5.w, 0.22, 1.0) * aoMul);
  }`;
const VS_FROND = `#version 300 es
  precision highp float; precision highp int;
  uniform highp sampler2D uOrg, uLay;
  uniform int uPairs, uBip, uSubPairs, uSegs, uStipeEnd, uEntries;
  uniform float uPinLen, uPinAng, uSweep, uDroop, uCirc, uRachR, uAspect, uStipe;
  uniform vec3 uStipeCol;
  ${BLADE_GLSL}
  vec4 R(int j) { return texelFetch(uOrg, ivec2(j, gl_InstanceID), 0); }
  float draw(int i) { vec4 t = R(${FROND_TEXELS} + i / 4); int m = i - (i / 4) * 4; return m == 0 ? t.x : m == 1 ? t.y : m == 2 ? t.z : t.w; }
  // one rachis segment (frondMesh's): bend, step, kept above the floor
  void rstep(int si, inout vec3 p, inout vec3 d, inout vec3 side, inout vec3 up, float arch, float ageF, float coil, float du, float ds) {
    float u = (float(si) + 0.5) * du;
    float bend = arch * ageF * du - coil * pow(u, 2.2) * du * 3.0 + uGrav * uSag * 0.35 * ds * ageF;
    vec3 nd = nrm(d + up * (-bend));
    side = nrm(perp(side, nd)); up = nrm(cross(side, nd)); d = nd;
    p += d * ds;
    float h = dot(p, uUp);
    if (h < uFloor) p += uUp * (uFloor - h);
  }
  vec3 initNormal(vec3 d) { return nrm(cross(abs(d.y) < 0.92 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), d)); }
  vec3 transport(vec3 d0, vec3 n0, vec3 d1) {
    vec3 ax = cross(d0, d1); float s = length(ax);
    if (s < 1e-6) return n0;
    float ang = atan(s, clamp(dot(d0, d1), -1.0, 1.0)), c = cos(ang), sn = sin(ang);
    vec3 a = ax / s;
    return nrm(perp(n0 * c + cross(a, n0) * sn + a * dot(a, n0) * (1.0 - c), d1));
  }
  void main() {
    // its blade grid or tube: the last entry starting at or before this vertex
    int vid = gl_VertexID, e = 0;
    for (int i = 1; i < uEntries; i++) if (int(texelFetch(uLay, ivec2(1, i), 0).w) <= vid) e = i;
    vec4 L0 = texelFetch(uLay, ivec2(0, e), 0), L1 = texelFetch(uLay, ivec2(1, e), 0);
    int type = int(L0.x), local = vid - int(L1.w);
    vec4 r0 = R(0), r1 = R(1), r2 = R(2), r3 = R(3), r4 = R(4), r5 = R(5), r6 = R(6), r7 = R(7), r8 = R(8), r9 = R(9);
    vec3 base = vec3(r0.xyz) + vec3(r0.w, r1.xy) * uX;
    float sz = r3.x + r3.y * uX, arch = r3.z, ftint = r3.w, light = r4.w, ageF = r5.x, timed = r5.y;
    vec3 wind = r4.xyz, k1 = r7.xyz, k2 = vec3(r7.w, r8.xy), k3 = vec3(r8.zw, r9.x);
    float coil = (1.0 - ageF) * uCirc + (1.0 - uX) * uCoil, pinFrac = uPinLen * pow(ageF, 1.5);
    float du = 1.0 / float(uSegs), ds = sz * du, span = max(0.05, 1.0 - uStipe), ao = clamp(light, 0.22, 1.0);
    vec3 p = base, d = nrm(vec3(r1.zw, r2.x));
    vec3 side = -nrm(perp(r2.yzw, d));
    vec3 up = nrm(cross(side, d));
    if (type <= 1) {
      // a pinna's blade (type 1: the end leaflet)
      int k = int(L0.y), nb = uBip == 1 ? 4 * uSubPairs : 2, si = 0;
      float sg = L0.z, sk = L0.w, ss = L1.x;
      int rows = int(L1.y), cols = int(L1.z), grid = (rows + 1) * cols, under = local >= grid ? 1 : 0;
      if (under == 1) local -= grid;
      int s = local / cols, c = local - s * cols;
      vec3 bb, bd, bh; float bl, bw, ba, phase, tint;
      if (type == 1) {
        for (int i = 0; i < uSegs; i++) rstep(i, p, d, side, up, arch, ageF, coil, du, ds);
        bl = sz * pinFrac * 1.15;
        if (bl <= 0.006) { hide(); return; }
        bb = p; bd = d; bh = nrm(cross(up, d)); bw = bl * uAspect * 0.5; ba = arch * 0.35;
        phase = draw(uPairs * (1 + nb)) * 2.0 * PI; tint = ftint;
      } else {
        float pu = (float(k) + 0.5) / float(uPairs);
        // (the segment it leaves from: the first whose end passes it)
        while (si < uSegs && !(pu < ((float(si + 1) * du - uStipe) / span))) { rstep(si, p, d, side, up, arch, ageF, coil, du, ds); si++; }
        float pLen = sz * pinFrac * sin(pow(pu, 0.65) * PI);
        if (pLen < 0.006) { hide(); return; }
        float angB = radians(uPinAng) - radians(uSweep) * clamp((pu - 0.55) / 0.45, 0.0, 1.0), droop = radians(uDroop);
        int d0 = k * (1 + nb);
        tint = ftint * (1.0 + 0.06 * (draw(d0) * 2.0 - 1.0));
        vec3 pDir = nrm(side * (sg * sin(angB)) + d * cos(angB));
        pDir = nrm(pDir * cos(droop) - up * sin(droop));
        vec3 pSide = nrm(cross(up, pDir));
        int j = sg < 0.0 ? 0 : 1;
        if (uBip == 1) {
          float su = (sk + 0.5) / float(uSubPairs);
          bl = pLen * 0.32 * sin(su * PI);
          bb = p + pDir * (su * pLen); bd = nrm(pSide * (ss * 0.85) + pDir * 0.52); bh = nrm(cross(up, bd));
          ba = arch * 0.2; j = j * 2 * uSubPairs + int(sk) * 2 + (ss < 0.0 ? 0 : 1);
        } else { bl = pLen; bb = p; bd = pDir; bh = pSide; ba = arch * 0.35; }
        bw = bl * uAspect * 0.5;
        phase = draw(d0 + 1 + j) * 2.0 * PI;
      }
      vec3 pt, n, c1, c2, c3; float aoMul, u;
      bladeVertex(bb, bd, bh, bl, bw, ba, 0.0, 0.0, 0.0, phase, tint, k1, k2, k3, rows, cols, s, c, under, pt, n, c1, c2, c3, aoMul, u);
      emitVertex(pt, n, c1, c2, c3, base, timed, r6, vec3(wind.x, clamp(wind.y + u * 0.5, 0.0, 1.0), wind.z), 1.0, ao * aoMul);
      return;
    }
    // the stipe (type 2: rachis points 0..stipeEnd) or the rachis (3: stipeEnd..segments)
    // tube, its frames carried by parallel transport from its start (polyTube's)
    int g0 = type == 2 ? 0 : uStipeEnd, last = (type == 2 ? uStipeEnd : uSegs) - g0;
    int ring = local / 6, j = local - ring * 6;
    for (int i = 0; i < g0; i++) rstep(i, p, d, side, up, arch, ageF, coil, du, ds);
    vec3 q0 = p;
    rstep(g0, p, d, side, up, arch, ageF, coil, du, ds);
    int stepped = g0 + 1;
    vec3 prevD = nrm(p - q0), nn = initNormal(prevD), a = q0, b = q0, cp = p, tan = prevD;
    for (int m = 0; m <= ring; m++) {
      tan = nrm(cp - a);
      nn = transport(prevD, nn, tan); prevD = tan;
      if (m == ring) break;
      a = b; b = cp;
      if (m + 2 <= last) { rstep(stepped, p, d, side, up, arch, ageF, coil, du, ds); stepped++; cp = p; }
    }
    float t = float(ring) / float(last), R0 = max(0.0015, sz * uRachR);
    float r = type == 2 ? mix(R0 * 1.15, R0, t) : mix(R0, R0 * 0.35, t);
    float th = float(j) / 5.0 * 2.0 * PI;
    vec3 nr = nn * cos(th) + cross(tan, nn) * sin(th);
    vec3 g1 = k1 * 0.8, g2 = k2 * 0.8, g3 = k3 * 0.8;
    if (type == 2) { g1 = mix(g1, uStipeCol, 0.6); g2 = mix(g2, uStipeCol, 0.6); g3 = mix(g3, uStipeCol, 0.6); }
    emitVertex(b + nr * r, nr, clamp(g1, 0.0, 1.0), clamp(g2, 0.0, 1.0), clamp(g3, 0.0, 1.0), base, timed, r6, vec3(wind.x, wind.y * t, wind.z), 1.0, ao);
  }`;

// The bark's pattern (the wood material's extras.bark, wood.barkPattern) on a tube's
// surface: FS_MAIN's for tubes. A height (1 the outer bark, 0 a furrow's floor) and how
// much of the second colour shows, from solid noise at the surface point in the tube's own
// space (across its section and along its length, in pattern sizes), so it has no seam
// round the tube and none where the tube tapers.
const BARK_GLSL = `
  in vec4 vBark;                       // on the cross-section (m, xy), along the tube (m), how much its tint is bark's
  uniform vec3 uBark;                  // pattern (0 none), size (m), relief
  uniform vec3 uBark2;                 // the second colour (linear)
  const float BARK_DEPTH = 0.35;       // the deepest furrow at full relief, in pattern sizes
  float bHash(vec3 p) { p = fract(p * 0.1031); p += dot(p, p.zyx + 31.32); return fract((p.x + p.y) * p.z); }
  vec3 bHash3(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return fract((p.xxy + p.yxx) * p.zyx); }
  float bNoise(vec3 p) {
    vec3 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(bHash(i), bHash(i + vec3(1, 0, 0)), f.x), mix(bHash(i + vec3(0, 1, 0)), bHash(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(bHash(i + vec3(0, 0, 1)), bHash(i + vec3(1, 0, 1)), f.x), mix(bHash(i + vec3(0, 1, 1)), bHash(i + vec3(1, 1, 1)), f.x), f.y), f.z);
  }
  float bFbm(vec3 p) { return 0.5 * bNoise(p) + 0.3 * bNoise(p * 2.07 + 11.3) + 0.2 * bNoise(p * 4.3 + 27.1); }
  // cells: the distance to the nearest cell's point, how far inside its border, its hash;
  // toPoint: from here to that point
  vec3 bCells(vec3 p, out vec3 toPoint) {
    // (the eight cells round the nearest corner: their points keep off their cells' edges, so the nearest two are among them)
    vec3 i = floor(p - 0.5), f = p - i; float d1 = 9.0, d2 = 9.0, id = 0.0;
    toPoint = vec3(0.0);
    for (int z = 0; z <= 1; z++) for (int y = 0; y <= 1; y++) for (int x = 0; x <= 1; x++) {
      vec3 g = vec3(float(x), float(y), float(z)), o = bHash3(i + g), r = g + 0.2 + 0.6 * o - f;
      float d = dot(r, r);
      if (d < d1) { d2 = d1; d1 = d; id = o.x; toPoint = r; } else if (d < d2) d2 = d;
    }
    d1 = sqrt(d1); d2 = sqrt(d2);
    return vec3(d1, d2 - d1, id);
  }
  // (x: the height, 1 the outer bark; y: the second colour's share; z: the first colour's brightness)
  vec3 barkAt(vec3 q, int kind) {
    float h = 1.0, m = 0.0, tone = 1.0, rough = 1.0;
    vec3 to;
    if (kind == 1) {          // furrowed: long ridges that part and join over V-shaped furrows, their tops cracked across
      vec3 c = bCells(q * vec3(1.15, 1.15, 0.1) + 0.35 * bNoise(q * vec3(0.8, 0.8, 0.45)), to);
      float ridge = smoothstep(0.0, 0.32, c.y);
      vec3 k = bCells(q * vec3(2.4, 2.4, 0.75) + c.z * 9.0, to);
      float crack = (1.0 - smoothstep(0.0, 0.1, k.y)) * ridge, strand = bNoise(q * vec3(10.0, 10.0, 0.45));
      // (fine fissures along the ridges' tops)
      float fissure = (1.0 - smoothstep(0.0, 0.16, abs(bNoise(q * vec3(6.0, 6.0, 0.3) + 2.0) - 0.5) * 2.0)) * ridge;
      h = sqrt(ridge) * (0.75 + 0.25 * c.z) - 0.22 * crack - 0.2 * fissure - 0.1 * strand * ridge;
      m = 1.0 - smoothstep(0.0, 0.55, ridge) + 0.35 * crack + 0.3 * fissure;
      tone = 0.92 + 0.3 * c.z + 0.2 * (strand - 0.5);
    } else if (kind == 2) {   // plated: plates longer than wide between fissures, each flaking in layers
      vec3 c = bCells(q * vec3(0.85, 0.85, 0.34) + 0.3 * bNoise(q * 1.2), to);
      float layer = bNoise(q * vec3(2.2, 2.2, 0.9) + c.z * 13.0) * 3.0;
      float steps = (floor(layer) + smoothstep(0.42, 0.58, fract(layer))) / 3.0;
      h = smoothstep(0.0, 0.13, c.y) * (0.5 + 0.25 * c.z + 0.25 * steps);
      m = 1.0 - smoothstep(0.02, 0.16, c.y);
      tone = 0.85 + 0.3 * c.z + 0.25 * steps;
    } else if (kind == 3) {   // scaly: small flakes, each lifting at its lower edge
      vec3 c = bCells(q * vec3(1.35, 1.35, 0.8), to);
      h = smoothstep(0.0, 0.1, c.y) * clamp(0.55 + 0.3 * c.z + 0.9 * to.z, 0.15, 1.0);
      m = (1.0 - smoothstep(0.0, 0.1, c.y)) * 0.85;
      tone = 0.82 + 0.45 * c.z;
    } else if (kind == 4 || kind == 7) {   // papery, lenticellate: lenticels, short lines across the stem, of two sizes
      bool papery = kind == 4;
      vec3 c = bCells(q * vec3(0.5, 0.5, papery ? 6.0 : 3.4), to);
      vec3 c2 = bCells(q * vec3(1.3, 1.3, papery ? 14.0 : 8.0) + 5.0, to);
      float dash = max((1.0 - smoothstep(0.08, 0.26, c.x)) * step(0.5, c.z), (1.0 - smoothstep(0.1, 0.3, c2.x)) * step(0.6, c2.z) * 0.7);
      rough = 0.25;
      if (papery) {
        // sheets one over another, dark along their curling edges; scars wider than tall
        float sheet = bNoise(q * vec3(0.3, 0.3, 1.2) + 5.0) * 2.0, over = step(0.5, fract(sheet));
        float edge = 1.0 - smoothstep(0.0, 0.025, abs(fract(sheet) - 0.5));
        float scar = smoothstep(0.8, 0.86, bNoise(q * vec3(0.3, 0.3, 1.6) + 3.0));
        m = max(dash * 0.85, max(scar, edge * 0.4));
        h = 1.0 - 0.3 * dash - 0.6 * scar - 0.4 * edge - 0.1 * over;
        tone = 0.93 + 0.12 * over;
      } else {
        m = dash; h = 0.7 + 0.3 * dash;
        tone = 0.82 + 0.36 * bNoise(q * vec3(0.3, 0.3, 4.0));   // (bands round the stem)
      }
    } else if (kind == 5) {   // exfoliating: two ages of fresh bark under the old
      float n = 0.6 * bNoise(q * vec3(0.9, 0.9, 0.55)) + 0.4 * bNoise(q * vec3(2.1, 2.1, 1.3) + 4.0);
      float fresh = smoothstep(0.52, 0.535, n), recent = smoothstep(0.40, 0.415, n);
      m = max(fresh, recent * 0.4);
      h = 1.0 - 0.4 * recent - 0.4 * fresh;
      tone = 0.9 + 0.2 * bNoise(q * vec3(1.5, 1.5, 0.6) + 8.0);
      rough = 0.3;
    } else if (kind == 6) {   // fibrous: strips along the stem, of fine strands
      float strip = bNoise(q * vec3(2.4, 2.4, 0.06) + 0.8 * bNoise(q * vec3(0.9, 0.9, 0.35)));
      float fine = bNoise(q * vec3(9.0, 9.0, 0.16)), ridge = abs(strip - 0.5) * 2.0;
      h = 0.25 + 0.5 * smoothstep(0.0, 0.5, ridge) + 0.25 * fine;
      m = 1.0 - smoothstep(0.0, 0.3, ridge);
      tone = 0.8 + 0.35 * fine;
      rough = 0.5;
    } else if (kind == 8) {   // ring scars: a line round the stem every pattern size
      float f = fract(q.z + 0.05 * bNoise(q * vec3(1.5, 1.5, 0.0))), d = min(f, 1.0 - f);
      float line = 1.0 - smoothstep(0.03, 0.09, d);
      h = 1.0 - line; m = line * 0.9; tone = 0.9 + 0.2 * f;
      rough = 0.5;
    } else if (kind == 9) {   // leaf bases: two crossing spirals of them
      float around = max(3.0, floor(6.2832 * length(q.xy) + 0.5));
      float a = atan(q.y, q.x) / 6.2832 * around, fu = fract(a + q.z * 0.7), fw = fract(a - q.z * 0.7);
      float inside = min(1.0 - abs(2.0 * fu - 1.0), 1.0 - abs(2.0 * fw - 1.0));
      h = smoothstep(0.0, 0.4, inside) * mix(1.0, 0.45, clamp(0.5 + 0.5 * (fu - fw), 0.0, 1.0));
      m = 1.0 - smoothstep(0.0, 0.22, inside);
      tone = 0.85 + 0.3 * bHash(vec3(floor(a + q.z * 0.7), floor(a - q.z * 0.7), 1.0));
    }
    // every bark: its grain, and slow patches of weathering
    float grain = bFbm(q * vec3(7.0, 7.0, 2.2)), weather = bNoise(q * vec3(0.4, 0.4, 0.17) + 17.0);
    float pits = bNoise(q * vec3(19.0, 19.0, 7.0) + 31.0);
    tone *= (1.0 - 0.2 * rough + 0.3 * rough * grain + 0.1 * rough * pits) * (0.86 + 0.28 * weather) * mix(1.0, 0.82 + 0.3 * h, rough);
    h = clamp(h - rough * (0.26 * grain + 0.1 * pits), 0.0, 1.0);
    return vec3(h, clamp(m, 0.0, 1.0), tone);
  }
`;

const fsMain = (bark) => `#version 300 es
  precision highp float;
  in vec3 vN, vC, vW, vP;
  in float vOrd, vAO;
  uniform vec3 uLightDir, uEye;
  uniform int uDebug;
  uniform vec4 uMat;                   // the part's glTF material (PlantOutput.materials): roughness, diffuse transmission, double-sided
  uniform vec3 uSSS;                   // diffuseTransmissionColorFactor (linear)
  uniform vec4 uSheen;                 // KHR_materials_sheen: colour (linear), roughness
  uniform vec2 uCoat;                  // KHR_materials_clearcoat: factor, roughness
  uniform float uNormalUp;             // instances: their normals' tilt to the sky for diffuse light (InstanceSet.normalUp)
  out vec4 oCol;
  ${bark === 'far' ? 'in vec4 vBark; uniform vec3 uBark, uBark2;' : bark ? BARK_GLSL : ''}
  vec3 V0() { return normalize(uEye - vP); }
  void main() {
    // a sheet is lit on the side facing the viewer; a closed solid by its own normals
    // diffuse light by the canopy's softened normal; gloss by the surface's own, or a glossy
    // leaf seen side on would mirror the sky all over
    bool backFace = uMat.z > 0.5 && !gl_FrontFacing;
    vec3 n0 = normalize(vN), nb = normalize(mix(n0, vec3(0.0, 1.0, 0.0), uNormalUp));
    vec3 n = backFace ? -nb : nb, ns = backFace ? -n0 : n0;
    vec3 albedo = vC; float cavity = 1.0;
    ${bark === 'far' ? `
    // (bark too small on screen for its pattern: its colours' mean, as fsMain(true) far off)
    albedo = mix(vC, uBark2, uBark.x > 0.5 ? 0.1 * vBark.w * smoothstep(0.2, 0.8, length(vBark.xy) / uBark.y) : 0.0);` : bark ? `
    // bark: full on stems wider than four fifths of the pattern's size, none under a fifth,
    // and fading where a pattern cell is smaller than a pixel
    float barkShare = uBark.x > 0.5 ? vBark.w * smoothstep(0.2, 0.8, length(vBark.xy) / uBark.y) : 0.0;
    if (barkShare > 0.01) {
      // the height at this point and a step round the stem and along it, for its slope
      vec3 q = vBark.xyz, dqx = dFdx(q), dqy = dFdy(q), dpx = dFdx(vP), dpy = dFdy(vP);
      vec3 round_ = normalize(vec3(-q.y, q.x, 1e-9)), up = vec3(0.0, 0.0, 1.0);
      float pixel = max(length(dqx), length(dqy)), reach = max(pixel, 0.012 * uBark.y);
      float sharp = 1.0 - smoothstep(0.2, 0.6, pixel / uBark.y);
      int kind = int(uBark.x + 0.5);
      // (too far off to show: the bark's colour with a little of its second, and no more work)
      vec3 b = sharp > 0.0 ? barkAt(q / uBark.y, kind) : vec3(1.0, 0.0, 1.0);
      float share = barkShare * sharp;
      vec3 outer = vC * mix(1.0, b.z, share);
      outer = mix(outer, vec3(dot(outer, vec3(0.3, 0.6, 0.1))) * 1.08, 0.2 * share);   // (weathered: greyer)
      albedo = mix(outer, uBark2, mix(0.1 * barkShare, b.y * barkShare, sharp));
      cavity = 1.0 - 0.6 * (1.0 - b.x) * share * uBark.z;
      // (the surface's directions round and along, from how the pattern's place and the point change between pixels)
      float ux = dot(dqx, round_), uy = dot(dqy, round_), vx = dot(dqx, up), vy = dot(dqy, up), det = ux * vy - uy * vx;
      if (share > 0.02 && abs(det) > 1e-20) {
        vec3 alongRound = (vy * dpx - vx * dpy) / det, alongUp = (ux * dpy - uy * dpx) / det;
        float hRound = barkAt((q + round_ * reach) / uBark.y, kind).x, hUp = barkAt((q + up * reach) / uBark.y, kind).x;
        vec3 slope = (normalize(alongRound) * (hRound - b.x) + normalize(alongUp) * (hUp - b.x)) * (share * uBark.z * uBark.y * BARK_DEPTH / reach);
        ns = normalize(ns - slope); n = ns;
      }
    }` : ''}
    if (uDebug == 1) { oCol = vec4(n * 0.5 + 0.5, 1.0); return; }
    if (uDebug == 2) { oCol = vec4(vW.x, vW.y, 0.2, 1.0); return; }
    if (uDebug == 3) {
      vec3 lo = vec3(0.08, 0.16, 0.45), hi = vec3(0.98, 0.88, 0.28);
      oCol = vec4(mix(lo, hi, clamp(vAO, 0.0, 1.0)), 1.0); return;
    }
    if (uDebug == 4) {
      vec3 c0 = vec3(0.95, 0.35, 0.25), c1 = vec3(0.95, 0.78, 0.2), c2 = vec3(0.25, 0.85, 0.45), c3 = vec3(0.3, 0.65, 0.98);
      vec3 c = vOrd < 0.5 ? c0 : (vOrd < 1.5 ? c1 : (vOrd < 2.5 ? c2 : c3));
      oCol = vec4(c * (0.55 + 0.45 * max(dot(n, uLightDir), 0.0)), 1.0); return;
    }
    float ndl = max(dot(n, uLightDir), 0.0);
    float wrap = clamp((dot(n, uLightDir) + 0.35) / 1.35, 0.0, 1.0);
    vec3 hemi = mix(vec3(0.18, 0.20, 0.26), vec3(0.42, 0.50, 0.62), n.y * 0.5 + 0.5);
    vec3 sun = vec3(1.05, 0.99, 0.90) * (0.35 + 0.65 * vAO);
    // diffuse: the vertex colour (COLOR_0, linear) reflected; KHR_materials_diffuse_transmission
    // mixes in, by its factor, the light through the sheet from behind, of its own colour
    vec3 lit = albedo * cavity * (hemi * (0.45 + 0.55 * vAO) + sun * (ndl * 0.72 + wrap * 0.22));
    float back = max(-dot(n, uLightDir), 0.0), into = pow(max(dot(-V0(), uLightDir), 0.0), 4.0);
    vec3 hemiB = mix(vec3(0.18, 0.20, 0.26), vec3(0.42, 0.50, 0.62), -n.y * 0.5 + 0.5);
    vec3 thru = uSSS * (hemiB * (0.45 + 0.55 * vAO) * 0.5 + sun * (back * 0.75 + into * 0.25));
    lit = mix(lit, thru, uMat.y);
    // specular: a normalised Blinn-Phong lobe matched to the roughness, Fresnel
    // (Schlick) from the 4% of a dielectric
    vec3 V = normalize(uEye - vP), H = normalize(uLightDir + V);
    float r2 = max(uMat.x * uMat.x, 0.03), shin = clamp(2.0 / (r2 * r2) - 2.0, 1.0, 2048.0);
    float F = 0.04 + 0.96 * pow(1.0 - max(dot(H, V), 0.0), 5.0);
    float ndlS = max(dot(ns, uLightDir), 0.0);
    lit += sun * F * (shin + 8.0) / 8.0 * pow(max(dot(ns, H), 0.0), shin) * ndlS * 0.6;
    float NoV = max(dot(ns, V), 1e-3), NoH = max(dot(ns, H), 0.0);
    // sheen (hairs, a wax bloom): the Charlie lobe and Neubelt's visibility, as glTF's
    // sheen; the layer under it loses what the sheen takes
    float sMax = max(uSheen.r, max(uSheen.g, uSheen.b));
    if (sMax > 0.0) {
      float a = max(uSheen.a * uSheen.a, 0.07), sinH = sqrt(max(1.0 - NoH * NoH, 0.0));
      float D = (2.0 + 1.0 / a) * pow(sinH, 1.0 / a) / 6.2832;
      float Vis = 1.0 / (4.0 * (ndlS + NoV - ndlS * NoV) + 1e-3);
      float rim = pow(1.0 - NoV, 3.0);
      lit = lit * (1.0 - 0.25 * sMax) + uSheen.rgb * (sun * D * Vis * ndlS * 3.1416 + hemi * (0.45 + 0.55 * vAO) * rim * 0.6);
    }
    // clear coat (a smooth cuticle): a second, glossier specular lobe on top; the colour
    // under it dims by the coat's Fresnel
    if (uCoat.x > 0.0) {
      float Fv = 0.04 + 0.96 * pow(1.0 - NoV, 5.0);
      float c2 = max(uCoat.y * uCoat.y, 0.003), cs = clamp(2.0 / (c2 * c2) - 2.0, 1.0, 4096.0);
      float Fc = 0.04 + 0.96 * pow(1.0 - max(dot(H, V), 0.0), 5.0);
      lit = lit * (1.0 - uCoat.x * Fv) + uCoat.x * (sun * Fc * (cs + 8.0) / 8.0 * pow(NoH, cs) * ndlS * 0.6 + hemi * Fv * 0.5);
    }
    oCol = vec4(pow(clamp(lit, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
  }`;
const FS_MAIN = fsMain(false);

const VS_LINE = `#version 300 es
  layout(location=0) in vec3 aPos;
  layout(location=1) in vec3 aCol;
  uniform mat4 uVP;
  out vec3 vC;
  void main() { gl_Position = uVP * vec4(aPos, 1.0); vC = aCol; }`;

const FS_LINE = `#version 300 es
  precision mediump float;
  in vec3 vC; out vec4 oCol;
  void main() { oCol = vec4(vC, 1.0); }`;

let gl, progMain, progInst, progLine, progTube, progTubeFar, progOrgan, progFrond, supportGL = null, instMeshes = [], organGL = [], frondGL = [], linearGL = [], recGL = [], lineVAO, lineCount = 0;
let tubeGL = null;   // the plant's tubes on the GPU
let bakeOn = true;   // the tube points' values baked a growth time (bakeTubes); off: worked out at each vertex (to compare)
// (panX, panZ: the orbit's centre moved off the plant's axis)
const cam = { yaw: 0.65, pitch: 0.34, dist: 10.5, targetY: 3.1, panX: 0, panZ: 0 };
const camTarget = () => [cam.panX, cam.targetY, cam.panZ];
let ontogenyPlaying = false;
// years since germination (a preset loads at the season of its last year)
let timeYears = 0;
const timeMax = () => Math.max(1, state.yearsToMaturity) + 1;
function setTime(t) {
  timeYears = clamp(t, 0, timeMax());
  const Y = Math.max(0.05, state.yearsToMaturity);
  growYears = Math.min(timeYears, Y);
  state.ontogenyAge = clamp(timeYears / Y, 0.08, 1);
  state.season = Math.min(timeYears - Math.floor(timeYears), 0.999);
}
// the Time that Age and Season give: Season within the year that age is in
function timeFromState() {
  const Y = Math.max(0.05, state.yearsToMaturity), yr = Math.max(0, Math.ceil(state.ontogenyAge * Y - 1e-6) - 1);
  timeYears = Math.min(timeMax(), yr + state.season);
  growYears = clamp(state.ontogenyAge, 0, 1) * Y;
}
// Growth playback: the plant is built once at full age and drawn at the growth time
// growYears (the Time slider's, or the Age slider's), so moving either rebuilds nothing:
// the wood shows what had grown by then (its tubes), each leaf, needle shoot, twig
// cluster, flower and fruit only in its own years (InstanceSet.life), leaves at the
// size they had. For branching plants whose foliage is all instances; mesh foliage
// (peltate, tubular, thick leaves; rosettes) has no years yet: those rebuild.
let growYears = 0;
let curPlayback = false, curTop = 0, curYears = 1;   // the plant shown: played back; its age and years to maturity
// branching plants with instanced foliage; apical rosettes, whose organ leaves ride the trunk tip
const playable = (s) => (s.meristemLayout === 'apical_rosette' || (s.meristemLayout === 'branching_axes' && foliageInstanced(s)));
const playbackOn = () => state.playbackGrowth === true && playable(state);
// the growth time drawn (years): the plant's age unless it is played back
const growNow = () => (curPlayback ? clamp(growYears, 0, curTop) : curTop);
const leafMul = (t) => 0.38 + 0.62 * clamp(t / Math.max(0.05, curYears), 0.08, 1);

function compile(type, src) {
  const s = gl.createShader(type);
  gl.shaderSource(s, src); gl.compileShader(s);
  if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
  return s;
}
function makeProg(vs, fs) {
  const p = gl.createProgram();
  gl.attachShader(p, compile(gl.VERTEX_SHADER, vs));
  gl.attachShader(p, compile(gl.FRAGMENT_SHADER, fs));
  gl.linkProgram(p);
  if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p));
  return p;
}

function uploadMesh(buf) {
  if (!buf || buf.index.length === 0) return null;
  const vao = gl.createVertexArray();
  gl.bindVertexArray(vao);
  const vbos = [];
  const addAttr = (loc, arr, size) => {
    const b = gl.createBuffer(); vbos.push(b);
    gl.bindBuffer(gl.ARRAY_BUFFER, b);
    gl.bufferData(gl.ARRAY_BUFFER, arr, gl.STATIC_DRAW);
    gl.enableVertexAttribArray(loc);
    gl.vertexAttribPointer(loc, size, gl.FLOAT, false, 0, 0);
  };
  const n = buf.vertexCount, ones = (k) => new Float32Array(n * k).fill(1);
  addAttr(0, buf.position, 3); addAttr(1, buf.normal, 3);
  addAttr(3, buf.color || ones(3), 3); addAttr(4, buf.wind || new Float32Array(n * 3), 3);
  // uv, order and AO share a slot (WebGL2 guarantees 16), freeing slots for the colour
  // keys and the per-vertex timeline
  const uo = new Float32Array(n * 4);
  for (let i = 0; i < n; i++) {
    uo[i * 4] = buf.uv[i * 2]; uo[i * 4 + 1] = buf.uv[i * 2 + 1];
    uo[i * 4 + 2] = buf.order ? buf.order[i] : 0; uo[i * 4 + 3] = buf.ao ? buf.ao[i] : 1;
  }
  addAttr(2, uo, 4);
  if (buf.timeline) addAttr(5, buf.timeline, 4);
  if (buf.origin) addAttr(7, buf.origin, 3);   // (meshes only: instances use 7 and up)
  if (buf.loadOffset) addAttr(8, buf.loadOffset, 3);   // (meshes only, as origin)
  if (buf.color2) addAttr(6, buf.color2, 3);
  if (buf.color3) addAttr(15, buf.color3, 3);
  const ibo = gl.createBuffer(); vbos.push(ibo);
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ibo);
  gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, buf.index, gl.STATIC_DRAW);
  gl.bindVertexArray(null);
  return { vao, vbos, count: buf.index.length, keys: buf.color3 ? 3 : (buf.color2 ? 2 : 1), vtime: buf.timeline ? 1 : 0, origin: buf.origin ? 1 : 0 };
}

// A TubeSet on the GPU (VS_TUBE): its records as integer textures, and per side count
// (the wood mesh's: 12 sides on the trunk, 8 on its branches, 6 beyond) the segments
// and tips to draw as instances
function uploadTubes(ts) {
  if (!ts || !ts.tubeCount) return null;
  const W = TUBE_TEX_W, tex = (internal, format, type, data, comps) => {
    const t = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, t);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 1);
    gl.texImage2D(gl.TEXTURE_2D, 0, internal, W, data.length / comps / W, 0, format, type, data);
    return t;
  };
  const rows = (n) => Math.max(1, Math.ceil(n / W));
  const np = ts.pointCount, pr = rows(np), src = new DataView(ts.points.buffer, ts.points.byteOffset);
  const p0 = new Uint32Array(pr * W * 4), p1 = new Uint32Array(pr * W * 4);
  for (let i = 0; i < np; i++) {
    for (let k = 0; k < 4; k++) p0[i * 4 + k] = src.getUint32(i * 28 + k * 4, true);
    for (let k = 0; k < 3; k++) p1[i * 4 + k] = src.getUint32(i * 28 + 16 + k * 4, true);
  }
  const nt = ts.tubeCount, tr = rows(nt), tv = new DataView(ts.tubes.buffer, ts.tubes.byteOffset);
  // a ribbed tube's points near a branch's base: the branch (its tube + 1; the thickest in
  // reach), in the point record's spare word, for the ribs' fading round it (TubeSet.crossSection)
  if (ts.crossSection && ts.crossSection.ribCount > 0) {
    const at = (i) => [0, 1, 2].map((k) => ts.positionMin[k] + src.getUint16(i * 28 + k * 2, true) / 65535 * ts.positionRange[k]);
    const baseRadius = (tube) => src.getUint16(tv.getUint32(tube * 16, true) * 28 + 10, true) / 65535 * ts.radiusMax;
    const thickest = new Float32Array(np);
    for (let tube = 0; tube < nt; tube++) {
      const parent = tv.getUint32(tube * 16 + 6, true), flags = tv.getUint8(tube * 16 + 15);
      if (parent === 0xffffffff || (flags & 16) || !(tv.getUint8(parent * 16 + 15) & 32)) continue;
      const pFirst = tv.getUint32(parent * 16, true), pCount = tv.getUint16(parent * 16 + 4, true), junction = at(pFirst + tv.getUint16(tube * 16 + 10, true));
      const radius = baseRadius(tube), reach = RIB_FADE_REACH * radius;
      for (let i = pFirst; i < pFirst + pCount; i++) {
        const p = at(i);
        if (Math.hypot(p[0] - junction[0], p[1] - junction[1], p[2] - junction[2]) > reach || radius <= thickest[i]) continue;
        thickest[i] = radius; p1[i * 4 + 3] = tube + 1;
      }
    }
  }
  const tb = new Uint32Array(tr * W * 4);
  for (let i = 0; i < nt * 4; i++) tb[i] = tv.getUint32(i * 4, true);
  const texs = [tex(gl.RGBA32UI, gl.RGBA_INTEGER, gl.UNSIGNED_INT, p0, 4), tex(gl.RGBA32UI, gl.RGBA_INTEGER, gl.UNSIGNED_INT, p1, 4),
    tex(gl.RGBA32UI, gl.RGBA_INTEGER, gl.UNSIGNED_INT, tb, 4)];
  // (on fixed units, 3 and 4, null when absent: samplers of different types on one unit
  // fail every draw)
  let loadTex = null, aoTex = null;
  if (ts.loadOffset) {
    const lo = new Int16Array(pr * W * 3); lo.set(ts.loadOffset);
    loadTex = tex(gl.RGB16I, gl.RGB_INTEGER, gl.SHORT, lo, 3); texs.push(loadTex);
  }
  if (ts.aoKeys) {
    const av = new DataView(ts.aoKeys.buffer, ts.aoKeys.byteOffset), a = new Uint32Array(pr * W);
    for (let i = 0; i < np; i++) a[i] = av.getUint32(i * 4, true);
    aoTex = tex(gl.R32UI, gl.RED_INTEGER, gl.UNSIGNED_INT, a, 1); texs.push(aoTex);
  }
  // Every segment and tip, in the order its pieces form (a segment by its first point,
  // a tip by its tube's first), so in any subset the pieces formed by a growth time are
  // a prefix: drawn alone (growth playback: the rest would only be hidden by the
  // vertex shader). Each tube's side count at most its order's (the wood mesh's: 12 on
  // the trunk, 8 on its branches, 6 beyond) and fewer as it gets smaller on screen
  // (tubeLod): a whole tube at one count, so its rings always meet.
  const formedAt = (i) => src.getUint16(i * 28 + 8, true) / 65535 * ts.timeMax;
  const cs = ts.crossSection || { ribCount: 0, buttressCount: 0 };
  const padSides = cs.padRadius > 0 && cs.padWidth > 2 * cs.padThickness ? PAD_SIDES : 0;   // (a flat pad's faces and rim want more sides than a round stem of its order)
  const segs = [], tips = [];
  const tFirst = new Uint32Array(nt), tCount = new Uint16Array(nt), tMaxS = new Uint8Array(nt), tR = new Float32Array(nt);
  for (let i = 0; i < nt; i++) {
    const first = tv.getUint32(i * 16, true), count = tv.getUint16(i * 16 + 4, true), order = ts.tubes[i * 16 + 14];
    tFirst[i] = first; tCount[i] = count; tMaxS[i] = order === 0 ? 12 : order === 1 ? 8 : 6;
    // (a profiled tube: enough sides for its ribs or buttresses)
    if (ts.tubes[i * 16 + 15] & 32) {
      const want = Math.max(tMaxS[i], cs.ribCount ? Math.min(48, Math.max(16, cs.ribCount * 4)) : 0, order === 0 ? cs.buttressCount * 6 : 0, padSides);
      tMaxS[i] = TUBE_SIDES.find(S => S >= want) || 48;
    }
    tR[i] = src.getUint16(first * 28 + 10, true) / 65535 * ts.radiusMax;   // (its base's largest radius key)
    if (padSides && ts.tubes[i * 16 + 15] & 32) {
      // (a pad is narrow at its joint: its widest point's half width)
      let widest = 0;
      for (let k = 0; k < count; k++) widest = Math.max(widest, src.getUint16((first + k) * 28 + 10, true));
      tR[i] = Math.min(widest / 65535 * ts.radiusMax, cs.padRadius) * cs.padWidth;
    }
    for (let j = 0; j + 1 < count; j++) segs.push(first + j, i);
    if (((ts.tubes[i * 16 + 15] >> 2) & 3) === 2) tips.push(i, 0);
  }
  const sortByFormed = (list, tip) => {
    const n2 = list.length / 2, ord = new Uint32Array(n2), f = new Float64Array(n2);
    for (let q = 0; q < n2; q++) { ord[q] = q; f[q] = formedAt(tip ? tFirst[list[q * 2]] : list[q * 2]); }
    ord.sort((a, b) => f[a] - f[b]);
    const sorted = new Uint32Array(list.length), formed = new Float32Array(n2);
    ord.forEach((q, k) => { sorted[k * 2] = list[q * 2]; sorted[k * 2 + 1] = list[q * 2 + 1]; formed[k] = f[q]; });
    return { list: sorted, formed };
  };
  const all = [sortByFormed(segs, 0), sortByFormed(tips, 1)];
  const bufs = [], vaos = [], draws = [];
  const grid = (S, rings) => {   // quads between consecutive rings of S + 1 vertices (a ribbon: of its two)
    if (S === TUBE_RIBBON) return new Uint16Array([0, 1, 3, 0, 3, 2]);
    const idx = [];
    for (let r = 0; r + 1 < rings; r++) for (let j = 0; j < S; j++) {
      const a = r * (S + 1) + j, b = a + 1, c2 = a + S + 1, d = c2 + 1;
      idx.push(a, b, d, a, d, c2);
    }
    return new Uint16Array(idx);
  };
  // a draw per side count, kind and step, its instances filled by tubeLod
  for (const S of [TUBE_RIBBON, ...TUBE_SIDES]) for (const [tip, step] of [[1, 1], ...TUBE_STEPS.map(st => [0, st])]) {
    if (tip && S === TUBE_RIBBON) continue;
    const vao = gl.createVertexArray(); gl.bindVertexArray(vao); vaos.push(vao);
    const ib = gl.createBuffer(); bufs.push(ib);
    gl.bindBuffer(gl.ARRAY_BUFFER, ib);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribIPointer(0, 2, gl.UNSIGNED_INT, 8, 0);
    gl.vertexAttribDivisor(0, 1);
    // (a tip a dome of three rings; at 3 or 4 sides, a cone: its first and last)
    const cone = tip && S <= 4, rings = tip ? (cone ? 2 : 4) : (S >= TUBE_CURVE_SIDES && step === 1 ? TUBE_CURVE_RINGS : 2), idx = grid(S, rings), eb = gl.createBuffer(); bufs.push(eb);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, eb);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, idx, gl.STATIC_DRAW);
    draws.push({ vao, ib, sides: S, tip, step, cone, rings, count: idx.length, instances: 0, formed: new Float32Array(0) });
  }
  gl.bindVertexArray(null);
  // each tube's points, for its distance from the eye
  const pts = new Float32Array(np * 3);
  for (let i = 0; i < np; i++) for (let k = 0; k < 3; k++) pts[i * 3 + k] = ts.positionMin[k] + src.getUint16(i * 28 + k * 2, true) / 65535 * ts.positionRange[k];
  // how far a tube's points lie from segments spanning TUBE_STEPS[1..] of them, at most (m)
  const NL = TUBE_STEPS.length - 1, tDev = new Float32Array(nt * NL);
  for (let i = 0; i < nt; i++) for (let l = 1; l <= NL; l++) {
    const st = TUBE_STEPS[l], end = tFirst[i] + tCount[i] - 1;
    let worst = 0;
    for (let a = tFirst[i]; a < end; a += st) {
      const b = Math.min(a + st, end), ax = pts[a * 3], ay = pts[a * 3 + 1], az = pts[a * 3 + 2], ux = pts[b * 3] - ax, uy = pts[b * 3 + 1] - ay, uz = pts[b * 3 + 2] - az, uu = ux * ux + uy * uy + uz * uz;
      for (let q = a + 1; q < b; q++) {
        const vx = pts[q * 3] - ax, vy = pts[q * 3 + 1] - ay, vz = pts[q * 3 + 2] - az, k = uu > 0 ? Math.min(1, Math.max(0, (vx * ux + vy * uy + vz * uz) / uu)) : 0;
        worst = Math.max(worst, (vx - ux * k) ** 2 + (vy - uy * k) ** 2 + (vz - uz * k) ** 2);
      }
    }
    tDev[i * NL + l - 1] = Math.sqrt(worst);
  }
  // each point's length along its tube, for the bark's pattern (BARK_GLSL)
  const along = new Float32Array(pr * W);
  for (let i = 0; i < nt; i++) for (let q = tFirst[i] + 1; q < tFirst[i] + tCount[i]; q++) along[q] = along[q - 1] + Math.hypot(pts[q * 3] - pts[q * 3 - 3], pts[q * 3 + 1] - pts[q * 3 - 2], pts[q * 3 + 2] - pts[q * 3 - 1]);
  const lenTex = tex(gl.R32F, gl.RED, gl.FLOAT, along, 1);
  texs.push(lenTex);
  // the bake's targets (bakeTubes), and its input: each point's tube's end (the age, or
  // its death if before). Without float targets (EXT_color_buffer_float) the vertices
  // work every value out
  let bake = null;
  if (gl.getExtension('EXT_color_buffer_float')) {
    const end = new Float32Array(pr * W);
    for (let i = 0; i < nt; i++) {
      const dc = tv.getUint16(i * 16 + 12, true), e = Math.min(ts.age, dc === 0xffff ? VerdantConstants.YEARS_NEVER : dc / 65534 * ts.age);
      end.fill(e, tFirst[i], tFirst[i] + tCount[i]);
    }
    const ft = (internal, format, data) => {
      const t = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, t);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      gl.texImage2D(gl.TEXTURE_2D, 0, internal, W, pr, 0, format, gl.FLOAT, data);
      texs.push(t); return t;
    };
    const endTex = ft(gl.R32F, gl.RED, end), a = ft(gl.RGBA32F, gl.RGBA, null), b = ft(gl.RG32F, gl.RG, null);
    const fbo = gl.createFramebuffer();
    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, a, 0);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT1, gl.TEXTURE_2D, b, 0);
    if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE) bake = { fbo, endTex, a, b, rows: pr, key: null };
    else gl.deleteFramebuffer(fbo);
    gl.bindFramebuffer(gl.FRAMEBUFFER, null);
    gl.bindTexture(gl.TEXTURE_2D, null);
  }
  // each tube's bounding sphere (centre, radius): its points', its base's radius, and
  // as far as the crop's move and the wind take it
  const tBound = new Float32Array(nt * 4), give = (ts.loadOffsetMax || 0) + ts.swayMax * 0.4 + 0.05;
  for (let i = 0; i < nt; i++) {
    const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
    for (let q = tFirst[i]; q < tFirst[i] + tCount[i]; q++) for (let k = 0; k < 3; k++) { const v = pts[q * 3 + k]; if (v < lo[k]) lo[k] = v; if (v > hi[k]) hi[k] = v; }
    for (let k = 0; k < 3; k++) tBound[i * 4 + k] = (lo[k] + hi[k]) / 2;
    tBound[i * 4 + 3] = Math.hypot(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]) / 2 + tR[i] + give;
  }
  const tg = { texs, bufs, vaos, draws, set: ts, hasLoad: !!ts.loadOffset, loadTex, aoTex, lenTex, all, bake, tBound, tFirst, tCount, tMaxS, tR, tDev, pts, tS: new Uint8Array(nt), tTip: new Uint8Array(nt), tStep: new Uint8Array(nt), view: null, pxAt: 0 };
  tubeLod(tg, null, 0);
  return tg;
}
// Pixels per radian for picking levels of detail, in CSS pixels: a high-DPI screen picks the
// same levels as a standard one, since twice the detail can't be seen at that density.
let perfNoBark = false;   // (the performance report: wood drawn without its bark's pattern)
const lodPxPerRad = (canvas) => (canvas.clientHeight || canvas.height) / (2 * Math.tan(deg2rad(46) / 2));
// Culling: what can't be on screen is left out when the levels of detail are picked
// (tubeLod, the instance sorts), for the view then, widened so it still holds everything
// visible until the next pick: its apex pulled back so an eye moved CULL_MOVE of its
// distance sees nothing new near it, its angles widened by CULL_TURN (radians) for a turn
// (an orbit's turn moves the eye as much). Picked again from VIEW_REPICK of a move (the
// eye, the target, the aspect: viewMoved). Tubes are picked at once; the instance sorts
// run over frames, so what they cull is kept as a sparse coarse stand-in (sortStep)
const CULL_MOVE = 0.3, CULL_TURN = 0.3;
let cullOn = true;   // (off: everything drawn, to compare)
const VIEW_FOV = deg2rad(46);
const viewOf = (eye, target, aspect, dist) => ({ eye: [...eye], target: [...target], aspect, dist });
// how far one view is from another, in the eye's distances (an aspect's change as its log)
const viewMoved = (a, b) => (Math.hypot(a.eye[0] - b.eye[0], a.eye[1] - b.eye[1], a.eye[2] - b.eye[2]) + Math.hypot(a.target[0] - b.target[0], a.target[1] - b.target[1], a.target[2] - b.target[2])) / Math.max(0.05, b.dist) + Math.abs(Math.log(a.aspect / b.aspect));
function cullFrustum(v) {
  if (!cullOn) return null;
  const f = V3.norm(V3.sub(v.target, v.eye)), rt = V3.norm(V3.cross(f, Math.abs(f[1]) > 0.999 ? [1, 0, 0] : [0, 1, 0])), up = V3.cross(rt, f);
  const tv = Math.tan(VIEW_FOV / 2), back = CULL_MOVE * v.dist / Math.min(tv, tv * v.aspect);
  const aV = Math.min(1.5, VIEW_FOV / 2 + CULL_TURN), aH = Math.min(1.5, Math.atan(tv * v.aspect) + CULL_TURN);
  return { o: V3.sub(v.eye, V3.scale(f, back)), f, rt, up, cV: Math.cos(aV), sV: Math.sin(aV), cH: Math.cos(aH), sH: Math.sin(aH) };
}
// a sphere (x, y, z, radius r) at least partly in the frustum
function inFrustum(F, x, y, z, r) {
  if (!F) return true;
  const dx = x - F.o[0], dy = y - F.o[1], dz = z - F.o[2];
  const d = dx * F.f[0] + dy * F.f[1] + dz * F.f[2];
  if (d < -r) return false;
  const h = dx * F.rt[0] + dy * F.rt[1] + dz * F.rt[2], v = dx * F.up[0] + dy * F.up[1] + dz * F.up[2];
  return Math.abs(h) * F.cH - d * F.sH <= r && Math.abs(v) * F.cV - d * F.sV <= r;
}
// Side counts a tube may be drawn with, and the fewest that keep a ring within
// TUBE_ERR_PX of the circle on screen: a polygon of S sides falls short of its circle by
// r (1 - cos(pi / S)), so S sides do for radii up to TUBE_ERR_PX / (1 - cos(pi / S)) px
const TUBE_SIDES = [3, 4, 6, 8, 12, 16, 24, 32, 48], TUBE_ERR_PX = 1;
// a tube drawn with this many sides or more (large on screen) curves between its points
// and fillets into its parent smoothly: its segments of TUBE_CURVE_RINGS rings, not two
const TUBE_CURVE_SIDES = 8, TUBE_CURVE_RINGS = 4;
const PAD_SIDES = 16;
// and the points a segment may span: as many as leave the points it passes within
// TUBE_BEND_PX of it on screen (a straight twig is one piece, a curling one many), where
// its segments are straight (under TUBE_CURVE_SIDES)
const TUBE_STEPS = [1, 2, 4, 8, 16, 32], TUBE_BEND_PX = 0.5;
// a tube under TUBE_CAP_PX in radius is a ribbon facing the eye (TUBE_RIBBON, its "sides");
// one of TUBE_FAR_SIDES or fewer is too small for its bark's pattern (progTubeFar)
const TUBE_RIBBON = 2, TUBE_FAR_SIDES = 3;
// a tube under this many pixels in radius is drawn without the dome over its tip (smaller
// than a pixel), and where it spans several points a segment without its collar's swell
const TUBE_CAP_PX = 1;
// no tube is drawn thinner than this many pixels in radius (a thinner one only flickers),
// and of the tubes thinner than that, the share that covers as much: a tenth as thick, one in ten
const TUBE_THIN_PX = 0.25;
const TUBE_MAX_PX = TUBE_SIDES.map(S => TUBE_ERR_PX / (1 - Math.cos(Math.PI / S)));
// Each tube's side count for the eye (null: the most each may have), and each draw's
// instances: the segments and tips of the tubes at its count, in forming order. Again
// when the eye has moved some way (oak, 280 000 segments: about 15 ms)
function tubeLod(tg, view, pxPerRad) {
  const nt = tg.tS.length, P = tg.pts, eye = view && view.eye, F = view && cullFrustum(view), B = tg.tBound;
  for (let i = 0; i < nt; i++) {
    let S = tg.tMaxS[i];
    if (F && !inFrustum(F, B[i * 4], B[i * 4 + 1], B[i * 4 + 2], B[i * 4 + 3])) { tg.tS[i] = 0; continue; }   // (out of view: in no draw)
    if (eye) {
      // (its nearest point: the base, the tip or the middle)
      let d = Infinity;
      for (let e = 0; e < 3; e++) {
        const q = e === 0 ? tg.tFirst[i] : e === 1 ? tg.tFirst[i] + tg.tCount[i] - 1 : tg.tFirst[i] + (tg.tCount[i] >> 1);
        const dx = P[q * 3] - eye[0], dy = P[q * 3 + 1] - eye[1], dz = P[q * 3 + 2] - eye[2], d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < d) d = d2;
      }
      d = Math.sqrt(d);
      const rPx = tg.tR[i] / Math.max(0.05, d) * pxPerRad;
      // (which of the thin ones: by the tube's number, so the same ones as the eye moves)
      if (rPx < TUBE_THIN_PX && ((Math.imul(i + 1, 0x9e3779b1) >>> 0) / 4294967296) * TUBE_THIN_PX > rPx) { tg.tS[i] = 0; continue; }
      let k = 0;
      while (k < TUBE_SIDES.length - 1 && rPx > TUBE_MAX_PX[k]) k++;
      S = Math.min(S, TUBE_SIDES[k]);
      let st = 0;
      if (S < TUBE_CURVE_SIDES) {
        const bend = TUBE_BEND_PX * Math.max(0.05, d) / pxPerRad, NL = TUBE_STEPS.length - 1;
        for (let l = NL; l > 0; l--) if (tg.tDev[i * NL + l - 1] <= bend) { st = l; break; }
      }
      tg.tStep[i] = TUBE_STEPS[st];
      tg.tTip[i] = rPx < TUBE_CAP_PX ? 0 : 1;
      if (!tg.tTip[i]) S = TUBE_RIBBON;
    } else { tg.tStep[i] = 1; tg.tTip[i] = 1; }
    tg.tS[i] = S;
  }
  // (each piece to its draw in one pass a kind, counted then filled: in forming order)
  const D = tg.draws, slot = new Map(D.map((d, i) => [d.sides * 100 + d.tip * 50 + d.step, i]));
  // (each tube's draw, a kind: -1 not drawn)
  const tk = [new Int16Array(nt), new Int16Array(nt)];
  for (let i = 0; i < nt; i++) { const S = tg.tS[i]; tk[0][i] = S ? slot.get(S * 100 + tg.tStep[i]) : -1; tk[1][i] = S && tg.tTip[i] ? slot.get(S * 100 + 51) : -1; }
  for (const tip of [0, 1]) {
    const src = tg.all[tip], L2 = src.list, n2 = src.formed.length, at = new Int16Array(n2), cnt = new Uint32Array(D.length), T = tk[tip], St = tg.tStep, Fi = tg.tFirst;
    for (let q = 0; q < n2; q++) {
      const tube = L2[q * 2 + 1 - tip];
      let k = T[tube];
      if (k >= 0 && !tip && St[tube] > 1 && (L2[q * 2] - Fi[tube]) % St[tube]) k = -1;
      at[q] = k;
      if (k >= 0) cnt[k]++;
    }
    const lists = D.map((d, i) => (d.tip === tip ? new Uint32Array(cnt[i] * 2) : null)), formed = D.map((d, i) => (d.tip === tip ? new Float32Array(cnt[i]) : null)), m = new Uint32Array(D.length);
    for (let q = 0; q < n2; q++) {
      const k = at[q];
      if (k < 0) continue;
      const w = m[k]++;
      lists[k][w * 2] = src.list[q * 2]; lists[k][w * 2 + 1] = src.list[q * 2 + 1]; formed[k][w] = src.formed[q];
    }
    D.forEach((d, i) => {
      if (d.tip !== tip) return;
      gl.bindBuffer(gl.ARRAY_BUFFER, d.ib);
      gl.bufferData(gl.ARRAY_BUFFER, lists[i], gl.DYNAMIC_DRAW);
      d.instances = cnt[i]; d.formed = formed[i];
    });
  }
  tg.view = view; tg.pxAt = pxPerRad;
}
// OrganSets (VS_ORGAN): each set's organs as a float texture, one row of ORGAN_TEXELS
// texels an organ, and its grid's triangles
function uploadOrgans(sets) {
  return (sets || []).filter(os => os.kind === 'blade' && os.organCount).map(os => {
    const n = os.organCount, W = ORGAN_TEX_ROW * ORGAN_TEXELS, H = Math.ceil(n / ORGAN_TEX_ROW);
    const data = new Float32Array(W * H * 4); data.set(os.organs);
    const tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, W, H, 0, gl.RGBA, gl.FLOAT, data);
    const R = os.rows, C = os.cols, G = (R + 1) * C, under = os.blade.thickness > 0;
    const idx = new Uint16Array(R * (C - 1) * 6 * (under ? 2 : 1));
    let k = 0;
    for (let si = 0; si < R; si++) for (let c = 0; c < C - 1; c++) {
      const a = si * C + c, b = a + C;
      idx[k++] = a; idx[k++] = a + 1; idx[k++] = b; idx[k++] = a + 1; idx[k++] = b + 1; idx[k++] = b;
      // (the underside: wound the other way)
      if (under) { idx[k++] = G + a; idx[k++] = G + b; idx[k++] = G + a + 1; idx[k++] = G + b; idx[k++] = G + b + 1; idx[k++] = G + a + 1; }
    }
    const vao = gl.createVertexArray(), ebo = gl.createBuffer();
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ebo);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, idx, gl.STATIC_DRAW);
    gl.bindVertexArray(null);
    return { set: os, tex, vao, ebo, count: idx.length, n };
  });
}
function deleteOrgans(list) {
  for (const o of list) { gl.deleteTexture(o.tex); gl.deleteBuffer(o.ebo); gl.deleteVertexArray(o.vao); }
}
// FrondOrganSets (VS_FROND): each frond's inputs and draws a texture row; the layout
// (each blade grid, then the stipe and rachis tubes) a texture of two texels an entry
// (type, pinna, side, pinnule; pinnule side, rows, columns, first vertex); the
// triangles of them all
function uploadFronds(sets) {
  const texOf = (w, h, data) => {
    const t = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, t);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA32F, w, h, 0, gl.RGBA, gl.FLOAT, data);
    return t;
  };
  return (sets || []).filter(os => os.kind === 'frond' && os.organCount).map(os => {
    const n = os.organCount, D = os.drawCount, W = FROND_TEXELS + Math.ceil(D / 4), org = new Float32Array(W * 4 * n);
    for (let i = 0; i < n; i++) {
      org.set(os.organs.subarray(i * 40, i * 40 + 40), i * W * 4);
      org.set(os.draws.subarray(i * D, i * D + D), i * W * 4 + FROND_TEXELS * 4);
    }
    const F = os.frond, under = os.blade.thickness > 0, entries = [], idx = [];
    let v = 0;
    const quads = (v0, rows, cols, flip) => {
      for (let si = 0; si < rows; si++) for (let c = 0; c < cols - 1; c++) {
        const a = v0 + si * cols + c, b = a + cols;
        if (flip) idx.push(a, b, a + 1, b, b + 1, a + 1); else idx.push(a, a + 1, b, a + 1, b + 1, b);
      }
    };
    for (const bl of os.blades) {
      entries.push([bl.pinna < 0 ? 1 : 0, bl.pinna, bl.side, bl.sub, bl.subSide, bl.rows, bl.cols, v]);
      const G = (bl.rows + 1) * bl.cols;
      quads(v, bl.rows, bl.cols, false);
      if (under) quads(v + G, bl.rows, bl.cols, true);
      v += G * (under ? 2 : 1);
    }
    for (const [type, pts] of [[2, F.stipeEnd > 0 ? F.stipeEnd + 1 : 0], [3, F.segments - F.stipeEnd + 1]]) {
      if (pts < 2) continue;
      entries.push([type, 0, 0, 0, 0, pts - 1, 6, v]);
      quads(v, pts - 1, 6, false);
      v += pts * 6;
    }
    const lay = new Float32Array(entries.length * 8);
    entries.forEach((e, i) => lay.set(e, i * 8));
    const vao = gl.createVertexArray(), ebo = gl.createBuffer();
    gl.bindVertexArray(vao);
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, ebo);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint32Array(idx), gl.STATIC_DRAW);
    gl.bindVertexArray(null);
    return { set: os, tex: texOf(W, n, org), lay: texOf(2, entries.length, lay), entries: entries.length, vao, ebo, count: idx.length, n, verts: v };
  });
}
function deleteFronds(list) {
  for (const o of list) { gl.deleteTexture(o.tex); gl.deleteTexture(o.lay); gl.deleteBuffer(o.ebo); gl.deleteVertexArray(o.vao); }
}
function bladeUniforms(prog, B) {
  const u = (k) => gl.getUniformLocation(prog, k);
  gl.uniform1f(u('uPeakPow'), B.peakPow); gl.uniform1f(u('uVFold'), B.vFoldRad); gl.uniform1f(u('uNBias'), B.normalBias);
  gl.uniform1f(u('uSag'), B.sag); gl.uniform1f(u('uApex'), B.apexShape); gl.uniform1f(u('uBase'), B.baseShape);
  gl.uniform1f(u('uLobes'), B.lobes); gl.uniform1f(u('uLobeDepth'), B.lobeDepth); gl.uniform1f(u('uSerr'), B.serration);
  gl.uniform1f(u('uTeeth'), B.teeth); gl.uniform1f(u('uRuffleRad'), B.ruffleRad); gl.uniform1f(u('uBendDeg'), B.bendDeg); gl.uniform1f(u('uVarieg'), B.variegation);
  gl.uniform1f(u('uCoil'), B.coil); gl.uniform1f(u('uGrav'), B.gravity); gl.uniform1f(u('uFloor'), B.floor);
  gl.uniform3fv(u('uVarCol'), B.variegationColor); gl.uniform3fv(u('uGravDir'), B.gravityDir); gl.uniform3fv(u('uUp'), B.up);
  gl.uniform1f(u('uThick'), B.thickness); gl.uniform3fv(u('uAbax'), B.abaxialColor);
}
function frondUniforms(prog, F) {
  const u = (k) => gl.getUniformLocation(prog, k);
  gl.uniform1i(u('uPairs'), F.pairs); gl.uniform1i(u('uBip'), F.bipinnate ? 1 : 0); gl.uniform1i(u('uSubPairs'), F.subPairs);
  gl.uniform1i(u('uSegs'), F.segments); gl.uniform1i(u('uStipeEnd'), F.stipeEnd);
  gl.uniform1f(u('uPinLen'), F.pinnaLength); gl.uniform1f(u('uPinAng'), F.angleDeg); gl.uniform1f(u('uSweep'), F.apexSweepDeg);
  gl.uniform1f(u('uDroop'), F.droopDeg); gl.uniform1f(u('uCirc'), F.circinateCoil); gl.uniform1f(u('uRachR'), F.rachisRadius);
  gl.uniform1f(u('uAspect'), F.aspect); gl.uniform1f(u('uStipe'), F.stipe); gl.uniform3fv(u('uStipeCol'), F.stipeColor);
}
// LinearOrganSets (VS_MAIN): the mesh at x = 1, each vertex's rate at location 9
function uploadLinearOrgans(sets) {
  return (sets || []).filter(os => os.kind === 'linear').map(os => {
    const m = uploadMesh(os.mesh);
    if (!m) return null;
    gl.bindVertexArray(m.vao);
    const b = gl.createBuffer(); m.vbos.push(b);
    gl.bindBuffer(gl.ARRAY_BUFFER, b);
    gl.bufferData(gl.ARRAY_BUFFER, os.rate, gl.STATIC_DRAW);
    gl.enableVertexAttribArray(9);
    gl.vertexAttribPointer(9, 3, gl.FLOAT, false, 0, 0);
    gl.bindVertexArray(null);
    m.mat = os.material || 'leaves'; m.years = os.years;
    return m;
  }).filter(Boolean);
}
// RecordedOrganSets (the core's evaluator, on this thread): evaluated into a leaf mesh
// at the organs' time; again when that time moves: each frame if a set evaluates in
// under 25 ms, else at most once in four times what it last took (a set evaluated at
// full age costs less at a younger one); a crown's fronds drawn by VS_FROND meanwhile
// (uploadCrownFronds) only when the next build lands
function evalRecorded(e, x) {
  const t0 = performance.now(), s = e.h.evaluate(x);
  if (e.m) { gl.deleteVertexArray(e.m.vao); e.m.vbos.forEach(v => gl.deleteBuffer(v)); }
  e.m = uploadMesh(s);
  if (e.m) e.m.mat = e.os.material || 'leaves';
  e.x = x; e.at = performance.now(); e.ms = e.at - t0;
}
const recX = (os) => clamp(organNow() / Math.max(0.05, os.years), 0.08, 1);
// (each set's form held by the page's module: e.h)
function uploadRecorded(sets) {
  return (sets || []).filter(os => os.kind === 'recorded').map(os => {
    const h = pageCore && pageCore.form(os.form);
    if (!h) { console.warn('a recorded organ set the page\'s module does not read'); return null; }
    const e = { os, h, m: null, x: -1, ms: 0, at: 0, gpu: null, blades: null };
    try { e.blades = uploadAxisBlades(h); } catch (err) { console.warn(err); }
    if (e.blades) return e;
    evalRecorded(e, recX(os));
    if (e.ms >= 25) try { e.gpu = uploadCrownFronds(h); } catch (err) { console.warn(err); }
    return e;
  }).filter(Boolean);
}
function deleteRecorded(list) {
  for (const e of list) {
    if (e.m) { gl.deleteVertexArray(e.m.vao); e.m.vbos.forEach(v => gl.deleteBuffer(v)); }
    if (e.gpu) deleteFronds(e.gpu);
    if (e.blades) deleteOrgans([e.blades]);
    e.h.free();
  }
}
// A crown's fronds too slow to evaluate each frame (a palm's): drawn by VS_FROND, as
// FrondOrganSets whose rows' places (its base, direction, side, sway and light, round the
// trunk tip at x) are rewritten when x moves. Fronds of one layout share a draw. (Each
// frond lit at its base, not pinna by pinna: the CPU mesh, exact, is drawn at the time it
// was evaluated at.) Null for a set this can't draw: not fronds, or ones that wilt, furl,
// sheathe or fall.
function uploadCrownFronds(h) {
  const sets = h.crown();
  if (!sets) return null;
  return sets.map((set, g) => {
    const [u] = uploadFronds([set]);
    u.h = h; u.g = g; u.count = set.organCount; u.x = -1;
    return u;
  });
}
// Leaves on axes (a recorded blade set whose laminae VS_ORGAN draws): drawn by it at
// every time, exact. When x moves the organs living then are written to the texture's
// first rows, each base from its node's radius keys (organBase) and its light keyed
// (organLight), and that many instances drawn. Null for a set this can't draw: one whose
// leaves bend under a crop, wilt, furl or replay draws.
function uploadAxisBlades(h) {
  const pk = h.axis();
  if (!pk) return null;
  const [u] = uploadOrgans([pk]);
  u.h = h; u.x = -1; u.buf = new Float32Array(pk.organs.length + ORGAN_TEX_ROW * VerdantConstants.ORGAN_STRIDE); u.n = 0;
  return u;
}
function placeAxisBlades(u, x) {
  if (Math.abs(x - u.x) < 1e-7) return;
  const rows = u.h.axisPlace(x), m = rows.length / 44, B = u.buf;
  B.set(rows);
  if (m) {
    const n = Math.ceil(m / ORGAN_TEX_ROW);
    gl.bindTexture(gl.TEXTURE_2D, u.tex);
    gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, ORGAN_TEX_ROW * ORGAN_TEXELS, n, gl.RGBA, gl.FLOAT, B.subarray(0, n * ORGAN_TEX_ROW * VerdantConstants.ORGAN_STRIDE));
  }
  u.n = m; u.x = x;
}
// its fronds' rows at x: texels 0-4 (base0, base1, dir, side, len, arch, tint, wind, light)
function placeCrownFronds(u, x) {
  if (Math.abs(x - u.x) < 1e-7) return;
  const r = u.h.crownPlace(u.g, x, u.count);
  gl.bindTexture(gl.TEXTURE_2D, u.tex);
  gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, 0, 5, u.count, gl.RGBA, gl.FLOAT, r);
  gl.bindTexture(gl.TEXTURE_2D, null);
  u.x = x;
}
// the growth time the organs are drawn at: played back, the plant's; else the Time
// slider's (exact at any time: the foliage follows a drag before the rebuild lands)
const organNow = () => (curPlayback ? growNow() : growYears);

// The tube points' values at growth time t and crop weight cropW (FS_TUBE_BAKE), when
// either has changed: every frame of growth playback, not while the plant stands still
let progTubeBake = null;
function bakeTubes(tg, t, cropW) {
  const bk = tg.bake;
  if (!bk) return;
  const key = t + ',' + cropW;
  if (bk.key === key) return;
  bk.key = key;
  const ts = tg.set, prog = progTubeBake, u = (k) => gl.getUniformLocation(prog, k);
  gl.useProgram(prog);
  [tg.texs[0], tg.texs[1], tg.loadTex, tg.aoTex, bk.endTex].forEach((x, i) => { gl.activeTexture(gl.TEXTURE0 + i); gl.bindTexture(gl.TEXTURE_2D, x); });
  gl.uniform1i(u('uPts0'), 0); gl.uniform1i(u('uPts1'), 1); gl.uniform1i(u('uLoad'), 2); gl.uniform1i(u('uAoK'), 3); gl.uniform1i(u('uEnd'), 4);
  gl.uniform1i(u('uHasLoad'), tg.hasLoad ? 1 : 0); gl.uniform1i(u('uHasAoK'), tg.aoTex ? 1 : 0);
  gl.uniform3fv(u('uPosMin'), ts.positionMin); gl.uniform3fv(u('uPosRange'), ts.positionRange);
  gl.uniform1f(u('uTimeMax'), ts.timeMax); gl.uniform1f(u('uAge'), ts.age); gl.uniform1f(u('uRadiusMax'), ts.radiusMax);
  gl.uniform1f(u('uLoadMax'), ts.loadOffsetMax || 0); gl.uniform1f(u('uCrop'), cropW); gl.uniform1f(u('uGrow'), t);
  gl.bindFramebuffer(gl.FRAMEBUFFER, bk.fbo);
  gl.drawBuffers([gl.COLOR_ATTACHMENT0, gl.COLOR_ATTACHMENT1]);
  gl.viewport(0, 0, TUBE_TEX_W, bk.rows);
  gl.disable(gl.DEPTH_TEST);
  gl.bindVertexArray(null);
  gl.drawArrays(gl.TRIANGLES, 0, 3);
  gl.enable(gl.DEPTH_TEST);
  gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  gl.viewport(0, 0, gl.canvas.width, gl.canvas.height);
  for (let i = 0; i < 5; i++) { gl.activeTexture(gl.TEXTURE0 + i); gl.bindTexture(gl.TEXTURE_2D, null); }
  gl.activeTexture(gl.TEXTURE0);
}

function deleteTubes(t) {
  if (!t) return;
  t.texs.forEach(x => gl.deleteTexture(x)); t.bufs.forEach(b => gl.deleteBuffer(b)); t.vaos.forEach(v => gl.deleteVertexArray(v));
  if (t.bake) gl.deleteFramebuffer(t.bake.fbo);
}

// An InstanceSet's streams as instanced attributes (VS_INST): the 24-byte records
// (7-11), and the optional bend (12), crop move (13) and times (14)
// (from instance `first` on: WebGL 2 has no base instance, so a range that doesn't start
// at 0 is drawn with its streams bound from there)
function bindInstanceStreams(st, first = 0) {
  const attr = (buf, loc, size, type, norm, stride, off) => {
    gl.bindBuffer(gl.ARRAY_BUFFER, buf);
    gl.enableVertexAttribArray(loc);
    gl.vertexAttribPointer(loc, size, type, norm, stride, off + first * stride);
    gl.vertexAttribDivisor(loc, 1);
  };
  attr(st.rec, 7, 3, gl.UNSIGNED_SHORT, true, 24, 0);
  attr(st.rec, 8, 1, gl.HALF_FLOAT, false, 24, 6);
  attr(st.rec, 9, 4, gl.SHORT, true, 24, 8);
  attr(st.rec, 10, 4, gl.UNSIGNED_BYTE, true, 24, 16);
  attr(st.rec, 11, 4, gl.UNSIGNED_BYTE, false, 24, 20);
  if (st.bend) attr(st.bend, 12, 4, gl.UNSIGNED_BYTE, false, 4, 0);
  else if (st.life) attr(st.life, 12, 2, gl.UNSIGNED_SHORT, false, 4, 0);   // (growth playback: lifeMode 1)
  if (st.load) attr(st.load, 13, 3, gl.SHORT, true, 6, 0);
  if (st.time) attr(st.time, 14, 4, gl.UNSIGNED_BYTE, true, 4, 0);
}
// Each stream's buffers for one draw (one level, or the whole set), filled from `data`
// (the set's arrays, or a level's share of them)
function instanceBuffers(m, data, usage) {
  const mk = (a) => { if (!a) return null; const b = gl.createBuffer(); m.vbos.push(b); gl.bindBuffer(gl.ARRAY_BUFFER, b); gl.bufferData(gl.ARRAY_BUFFER, a, usage); return b; };
  m.ib = { rec: mk(data.rec), bend: mk(data.bend), load: mk(data.load), time: mk(data.time), life: mk(data.life) };
  gl.bindVertexArray(m.vao);
  bindInstanceStreams(m.ib);
  gl.bindVertexArray(null);
}
// The set's ranges (uniforms) and, for picking levels, each instance's position and
// scale decoded on the CPU
const halfToFloat = (h) => { const e = (h >>> 10) & 0x1f, f = h & 0x3ff, sg = h & 0x8000 ? -1 : 1; return sg * (e === 0 ? f * 2 ** -24 : e === 31 ? Infinity : (1 + f / 1024) * 2 ** (e - 15)); };
function setUniforms(set) {
  const tm = set.timelineMin || [0, 0, 0, 0], tr = set.timelineRange || [0, 0, 0, 0];
  return { posMin: set.positionMin, posRange: set.positionRange, colRange: set.colorRange, phRange: set.phaseRange,
    swayMax: set.swayMax, normalUp: set.normalUp, bendMax: set.bend ? set.bendMax : 0, loadMax: set.loadOffset ? set.loadOffsetMax : 0, tMin: tm, tRange: tr, tStream: set.timeline ? 1 : 0,
    lifeMode: lifeMode(set), lifeMax: set.lifeMax || 0, foliage: set.tkind === 'leaf', cluster: set.tkind === 'cluster', swells: !!set.swells };   // (a needle instance is a shoot's segment: scaled, its shoot would gap; it keeps its size)
}
// Growth playback (InstanceSet.life) on the GPU: in the bend's slot (lifeMode 1), or for a
// set that bends, its appear year in the record's spare byte (2; flowers and fruit,
// which stay once there)
const lifeMode = (set) => (!set.life || !set.lifeMax ? 0 : set.bend ? 2 : 1);
function withAppearByte(set) {
  if (lifeMode(set) !== 2) return set.instances;
  const rec = set.instances.slice();
  for (let j = 0; j < set.count; j++) rec[j * 24 + 23] = Math.floor(set.life[j * 2] / 65534 * 255);
  return rec;
}
const lifeStream = (set) => (lifeMode(set) === 1 ? set.life : null);
function decodePlaces(set) {
  const n = set.count, P = new Float32Array(n * 3), Sc = new Float32Array(n);
  const dv = new DataView(set.instances.buffer, set.instances.byteOffset, set.instances.byteLength);
  for (let j = 0; j < n; j++) {
    for (let k = 0; k < 3; k++) P[j * 3 + k] = set.positionMin[k] + dv.getUint16(j * 24 + k * 2, true) / 65535 * set.positionRange[k];
    Sc[j] = halfToFloat(dv.getUint16(j * 24 + 6, true));
  }
  return { P, Sc };
}
// A set's LOD meshes (needles, leaves), each with its own instance buffers (filled per view)
function uploadLods(set) {
  const lods = set.lods.map(t => {
    const m = uploadMesh(t);
    if (!m) return null;
    // (empty until the first sort: each level gets its share of every stream)
    instanceBuffers(m, { rec: new Uint8Array(0), bend: set.bend ? new Uint8Array(0) : null, load: set.loadOffset ? new Int16Array(0) : null, time: set.timeline ? new Uint8Array(0) : null, life: lifeStream(set) ? new Uint16Array(0) : null }, gl.DYNAMIC_DRAW);
    if (set.timelineKind) m.kind = set.timelineKind === 'fruit' ? 2 : 1;
    m.instances = 0;
    return m;
  });
  const n = set.count, { P, Sc } = decodePlaces(set);
  // each stream: the set's array, its share per instance, and the sorted copy
  const streams = [['rec', withAppearByte(set), 24], ['bend', set.bend, 4], ['load', set.loadOffset, 3], ['time', set.timeline, 4], ['life', lifeStream(set), 2]]
    .filter(([, a]) => a).map(([k, a, per]) => ({ k, src: a, per, out: new a.constructor(a.length) }));
  // growth playback: each instance's years (la appear, lg gone), and every stream put in
  // the order they appear, so each level's share, filled in this order, is sorted by
  // appear year too: the instances there at a growth time are then one range of it
  // (drawRanges), and moving the time sorts nothing
  let la = null, lg = null, P2 = P, Sc2 = Sc;
  if (set.life && set.lifeMax) {
    const a0 = new Float32Array(n), g0 = new Float32Array(n);
    for (let j = 0; j < n; j++) { a0[j] = set.life[j * 2] / 65534 * set.lifeMax; const g = set.life[j * 2 + 1]; g0[j] = g === 65535 ? Infinity : g / 65534 * set.lifeMax; }
    const ord = new Uint32Array(n);
    for (let j = 0; j < n; j++) ord[j] = j;
    ord.sort((x, y) => a0[x] - a0[y] || x - y);
    la = new Float32Array(n); lg = new Float32Array(n); P2 = new Float32Array(n * 3); Sc2 = new Float32Array(n);
    for (let k = 0; k < n; k++) { const j = ord[k]; la[k] = a0[j]; lg[k] = g0[j]; Sc2[k] = Sc[j]; P2[k * 3] = P[j * 3]; P2[k * 3 + 1] = P[j * 3 + 1]; P2[k * 3 + 2] = P[j * 3 + 2]; }
    for (const st of streams) {
      const o = new st.src.constructor(st.src.length);
      for (let k = 0; k < n; k++) o.set(st.src.subarray(ord[k] * st.per, ord[k] * st.per + st.per), k * st.per);
      st.src = o;
    }
  }
  // (records a whole number of words: copied as words in the sort)
  for (const st of streams) {
    const bytes = st.per * st.src.BYTES_PER_ELEMENT;
    if (bytes % 4 === 0 && st.src.byteOffset % 4 === 0) { st.w32 = bytes / 4; st.s32 = new Uint32Array(st.src.buffer, st.src.byteOffset, st.src.byteLength / 4); st.o32 = new Uint32Array(st.out.buffer, st.out.byteOffset, st.out.byteLength / 4); }
  }
  // (and each instance's lifespan class: LIFE_CLASS)
  let lc = null;
  if (la) { lc = new Uint8Array(n); for (let j = 0; j < n; j++) lc[j] = lifeClass(lg[j] - la[j]); }
  // (for culling: the template's reach from its origin, and as far as the wind, its bend
  // and the crop's move take an instance)
  const t0 = set.lods[0], tp = t0 && (t0.position || t0.positions);
  let reach = 0;
  if (tp) for (let i = 0; i < tp.length; i += 3) reach = Math.max(reach, Math.hypot(tp[i], tp[i + 1], tp[i + 2]));
  const give = (set.loadOffset ? set.loadOffsetMax : 0) + set.swayMax * 0.5 + 0.05;
  // pruning (PRUNE_PX): each level again for each share kept, at nReal + L × PRUNE_STEPS +
  // q - 1 (a leaf or a needle shoot; not a twig cluster, whose foliage is one part of it)
  const nReal = lods.length, prunes = set.tkind !== 'cluster' && set.lodKind !== 'hull' && nReal > 1;
  let last = nReal - 1;
  while (last > 0 && !lods[last]) last--;
  if (prunes) for (let L = 0; L < nReal; L++) for (let q = 1; q <= PRUNE_STEPS; q++) {
    const m = lods[L] && uploadMesh(set.lods[L]);
    if (m) {
      instanceBuffers(m, { rec: new Uint8Array(0), bend: set.bend ? new Uint8Array(0) : null, load: set.loadOffset ? new Int16Array(0) : null, time: set.timeline ? new Uint8Array(0) : null, life: lifeStream(set) ? new Uint16Array(0) : null }, gl.DYNAMIC_DRAW);
      if (set.timelineKind) m.kind = set.timelineKind === 'fruit' ? 2 : 1;
      m.instances = 0; m.prune = Math.SQRT2 ** q;   // (its size: a share of 2^-q keeps the area)
    }
    lods.push(m);
  }
  return { lod: true, set, lods, nReal, prunes, last, P: P2, Sc: Sc2, streams, u: setUniforms(set), lv: new Uint8Array(n), view: null, la, lg, lc, job: null, reach, give };
}
// Each instance drawn at its coarsest level that still reads at this distance
// (pxPerRad: pixels per radian of view): a needle shoot while its widened needles
// are about a pixel across, a leaf while its rows are BLADE_LOD_PX apart, a flower or
// fruit by its size (HULL_LOD_PX, OCTAHEDRON_LOD_PX). Sorted
// again when the eye has moved some way. A sort is a job (sortStart, sortStep): the
// first one runs at once; later ones (the eye moved) a few ms a frame, the levels as
// they were drawn meanwhile (oak: a whole sort is 40 to 100 ms; it stalled a frame).
// Growth playback: each level's share in appear order, with its appear years and the
// latest gone year so far along it; the instances there at the growth time g lie in one
// range of it, [first whose running gone year is past g, first appearing after g),
// found by binary search each frame (drawRanges; per lifespan class, LIFE_CLASS); the vertex shader hides the few in it
// that are gone. Moving the time sorts nothing.
// Within a level, instances in classes by how long they last (a season's leaves, a
// few years' needles, longer, never gone: LIFE_CLASS upper bounds, years), each class a
// range in appear order: a long-lived instance early in the order would otherwise keep
// every later short-lived one in the range drawn; a class wastes at most its own span
// Pruning (stochastic simplification): a needle shoot smaller than PRUNE_PX on screen (its
// length, its reach), or a leaf smaller than LEAF_PRUNE_PX (a blade twice the size shows
// its growing as the eye moves), is one of a share of them drawn, a half, a quarter or an
// eighth (PRUNE_STEPS), each scaled up by the root of the share's inverse so the crown
// covers what it did. Which ones: frac(j × golden ratio) < share, so a quarter's are
// among the half's and spread through the set. Leaves at a few pixels are most of a big
// crown's instances (oak: 334 000 leaves, spruce: 204 000 shoots at the default view)
const PRUNE_PX = 6, LEAF_PRUNE_PX = 3, PRUNE_STEPS = 3, PHI = 0.6180339887498949;
const LIFE_CLASS = [0.6, 1.1, 1.6, 2.5, 4, 8, 16, 32, Infinity], NLC = LIFE_CLASS.length + 1;
const lifeClass = (d) => { let c = 0; while (c < LIFE_CLASS.length && !(d < LIFE_CLASS[c])) c++; return c; };
const SORT_MS = 4;   // a frame's time for sort jobs, over all sets
let jobUntil = 0;    // (this frame's deadline for them)
function sortStart(nm, view, pxPerRad) {
  const NC = nm.lc ? NLC : 1;
  // (one more level after the set's: those out of view, not drawn)
  nm.job = { view, F: cullFrustum(view), pxPerRad, NC, j: 0, phase: 0, cnt: new Array((nm.lods.length + 1) * NC).fill(0), lv: new Uint16Array(nm.set.count), fill: null, at: null };
}
// runs up to `budget` instances of the job; returns how many it ran
function sortStep(nm, budget) {
  const J = nm.job, P = nm.P, Sc = nm.Sc, n = nm.set.count, K = nm.lods.length, KR = nm.nReal, rows = nm.set.lodKind === 'rows' ? nm.set.lodRows : null;
  const eye = J.view.eye, F = J.F, pxPerRad = J.pxPerRad, lv = J.lv, cnt = J.cnt, NC = J.NC, lc = nm.lc;
  let done = 0;
  if (J.phase === 0) {
    for (; J.j < n && done < budget; J.j++, done++) {
      const j = J.j;
      const dx = P[j * 3] - eye[0], dy = P[j * 3 + 1] - eye[1], dz = P[j * 3 + 2] - eye[2], dist = Math.max(0.05, Math.sqrt(dx * dx + dy * dy + dz * dz));
      let L = 0;
      // (out of view: an eighth of them at the coarsest level, scaled to cover, so a view
      // that turns before the next sort lands sees coarse foliage there, not none; where
      // a set doesn't prune, all of them at its coarsest level)
      if (!inFrustum(F, P[j * 3], P[j * 3 + 1], P[j * 3 + 2], Sc[j] * nm.reach + nm.give)) L = !nm.prunes ? nm.last : ((j * PHI) % 1) < 2 ** -PRUNE_STEPS ? KR + nm.last * PRUNE_STEPS + PRUNE_STEPS - 1 : K;
      else {
      // (small: one of a share kept, scaled up, or not drawn)
      let q = 0;
      if (nm.prunes) {
        const share = ((Sc[j] * nm.reach / dist) * pxPerRad / (nm.set.tkind === 'leaf' ? LEAF_PRUNE_PX : PRUNE_PX)) ** 2;
        while (q < PRUNE_STEPS && share < 2 ** -(q + 1)) q++;
      }
      const grow = Math.SQRT2 ** q;
      if (q && ((j * PHI) % 1) >= 2 ** -q) L = K;
      else {
      // a cluster's foliage: one leaf (or needle) is lodSize of the instance's scale
      const unit = nm.set.perScale ? Sc[j] : 1;
      if (nm.set.lodKind === 'hull') {
        const px = (Sc[j] * nm.set.lodSize / dist) * pxPerRad;
        if (nm.lods[2] && px < OCTAHEDRON_LOD_PX) L = 2;
        else if (nm.lods[1] && px < HULL_LOD_PX) L = 1;
      } else if (rows) {
        const px = (Sc[j] * grow * (nm.set.perScale ? nm.set.lodSize : 1) / dist) * pxPerRad;
        L = KR - 1;
        while (L > 0 && (!nm.lods[L] || rows[L] * BLADE_LOD_PX < px)) L--;
      } else {
        const px = (nm.set.needleWidth * grow * unit / dist) * pxPerRad;
        while (L < KR - 1 && px * NEEDLE_LOD_STEPS[L] < 1) L++;
        while (L > 0 && !nm.lods[L]) L--;
      }
      if (q) L = KR + L * PRUNE_STEPS + q - 1;
      }
      }
      const key = lc ? L * NC + lc[j] : L;
      lv[j] = key; cnt[key]++;
    }
    if (J.j < n) return done;
    J.at = [0];
    for (let q = 1; q < (K + 1) * NC; q++) J.at.push(J.at[q - 1] + cnt[q - 1]);
    J.fill = J.at.slice(); J.phase = 1; J.j = 0;
    if (nm.la) { J.app = new Float32Array(n); J.gone = new Float32Array(n); }
  }
  const S = nm.streams;
  for (; J.j < n && done < budget; J.j++, done++) {
    const j = J.j, to = J.fill[lv[j]]++;
    // (whole words where a record is: no subarray an instance)
    for (let k = 0; k < S.length; k++) {
      const s = S[k], a = s.w32 ? s.s32 : s.src, b = s.w32 ? s.o32 : s.out, per = s.w32 || s.per, f = j * per, t = to * per;
      for (let e = 0; e < per; e++) b[t + e] = a[f + e];
    }
    if (J.app) { J.app[to] = nm.la[j]; J.gone[to] = nm.lg[j]; }
  }
  if (J.j < n) return done;
  nm.lods.forEach((m, L) => {
    if (!m) return;
    const a0 = J.at[L * NC], nL = J.at[L * NC + NC - 1] + cnt[L * NC + NC - 1] - a0;   // (the level's classes: one run)
    for (const s of nm.streams) {
      gl.bindBuffer(gl.ARRAY_BUFFER, m.ib[s.k]);
      gl.bufferData(gl.ARRAY_BUFFER, s.out.subarray(a0 * s.per, (a0 + nL) * s.per), gl.DYNAMIC_DRAW);
    }
    m.instances = nL;
    if (J.app) {
      // each class: where it starts in the level, its appear years, and the latest gone
      // year up to each place (both never fall)
      m.parts = [];
      for (let c = 0; c < NC; c++) {
        const q = L * NC + c, from = J.at[q], k = cnt[q];
        if (!k) continue;
        const app = J.app.slice(from, from + k), gmax = J.gone.slice(from, from + k);
        for (let i = 1; i < k; i++) if (gmax[i] < gmax[i - 1]) gmax[i] = gmax[i - 1];
        m.parts.push({ off: from - a0, app, gmax });
      }
    } else m.parts = null;
    m.first = -1;   // (its streams to bind again: drawRanges)
  });
  nm.lv = lv; nm.view = J.view;
  nm.job = null;
  return done;
}
// A level's instances to draw at growth time g: a [first, end) range of its share per
// lifespan class (one range of all without years)
function drawRanges(m, g) {
  if (!m.parts) return [[0, m.instances]];
  const out = [];
  for (const { off, app: a, gmax: gm } of m.parts) {
    let lo = 0, hi = a.length;
    while (lo < hi) { const mid = (lo + hi) >> 1; if (a[mid] <= g) lo = mid + 1; else hi = mid; }
    const end = lo;
    lo = 0; hi = end;
    while (lo < hi) { const mid = (lo + hi) >> 1; if (gm[mid] > g) hi = mid; else lo = mid + 1; }
    if (end > lo) out.push([off + lo, off + end]);
  }
  return out;
}
// the view: sorted again once it has moved `moved` (viewMoved; the first sort at once,
// later ones as a job, a share each frame); returns the instances sorted this frame.
// (What it culled is drawn sparse and coarse meanwhile: never a stall to catch up)
function bucketLods(nm, view, pxPerRad, moved) {
  if (!nm.view) { sortStart(nm, view, pxPerRad); return sortStep(nm, Infinity); }
  if (!nm.job && viewMoved(view, nm.view) >= moved) sortStart(nm, view, pxPerRad);
  let k = 0;
  while (nm.job && performance.now() < jobUntil) k += sortStep(nm, 4096);
  return k;
}
// A template drawn at one level with all its instances (InstanceSet's streams)
function uploadInstanced(set) {
  if (set.lods.length > 1 && set.count > 0) return uploadLods(set);
  const m = uploadMesh(set.lods[0]);
  if (!m || set.count === 0) return m;
  // growth playback: in the order they appear, so those there by the growth time are a
  // prefix, drawn alone (the vertex shader hides the gone among them)
  let data = { rec: withAppearByte(set), bend: set.bend, load: set.loadOffset, time: set.timeline, life: set.life };
  if (lifeMode(set)) {
    const n = set.count, ord = Array.from({ length: n }, (_, j) => j), a = (j) => set.life[j * 2];
    ord.sort((x, y) => a(x) - a(y));
    const perm = (arr, per) => { if (!arr) return arr; const o = new arr.constructor(arr.length); ord.forEach((j, k) => o.set(arr.subarray(j * per, j * per + per), k * per)); return o; };
    data = { rec: perm(data.rec, 24), bend: perm(data.bend, 4), load: perm(data.load, 3), time: perm(data.time, 4), life: perm(data.life, 2), anchor: perm(set.anchorTube, 1) };
    m.appear = Float32Array.from(ord, (j) => a(j) / 65534 * set.lifeMax);
  }
  if (lifeMode(set) !== 1) data.life = null;
  // flowers and fruit at an axis's apex ride its growing tip (InstanceSet.anchorTube): their
  // places kept here, over a range that holds the tips' paths too, and moved when the
  // growth time does (moveAnchored)
  if (set.anchorTube && set.tubes && set.tubes.tubeCount) {
    const ts = set.tubes, n = set.count, rec = data.rec === set.instances ? data.rec.slice() : data.rec;
    const lo = [0, 1, 2].map(k => Math.min(set.positionMin[k], ts.positionMin[k])), hi = [0, 1, 2].map(k => Math.max(set.positionMin[k] + set.positionRange[k], ts.positionMin[k] + ts.positionRange[k]));
    const rng = [0, 1, 2].map(k => Math.max(1e-9, hi[k] - lo[k])), dv = new DataView(rec.buffer, rec.byteOffset, rec.byteLength);
    const anchors = [], phaseSpan = set.phaseRange[1] - set.phaseRange[0];
    for (let k = 0; k < n; k++) {
      const p = [0, 1, 2].map(a => set.positionMin[a] + dv.getUint16(k * 24 + a * 2, true) / 65535 * set.positionRange[a]);
      for (let a = 0; a < 3; a++) dv.setUint16(k * 24 + a * 2, Math.round((p[a] - lo[a]) / rng[a] * 65535), true);
      // and its wind: it sways as the tip it rides does
      p.push(dv.getUint8(k * 24 + 18) / 255 * set.swayMax, set.phaseRange[0] + dv.getUint16(k * 24 + 20, true) / 65535 * phaseSpan);
      anchors.push(p);
    }
    data.rec = rec;
    m.anch = { rec, dv, lo, rng, base: anchors, tube: data.anchor || set.anchorTube, ts, at: null, swayMax: set.swayMax, phaseRange: set.phaseRange };
  }
  instanceBuffers(m, data, gl.STATIC_DRAW);
  // flowers, fruit and leaves: their times (a fruit's ripe colour is its second key, 6)
  if (set.timelineKind) m.kind = set.timelineKind === 'fruit' ? 2 : 1;
  m.u = setUniforms(set);
  if (m.anch) { m.u = { ...m.u, posMin: m.anch.lo, posRange: m.anch.rng }; }
  m.instances = set.count;
  return m;
}
// A tube's growing tip at time t (TubeSet's rule 3), from its records (each tube's
// points' formed times, places, wind sway and phase decoded once, kept on the TubeSet)
function tubePath(ts, ti) {
  const C = ts._paths || (ts._paths = new Map());
  let c = C.get(ti);
  if (c) return c;
  const tv = new DataView(ts.tubes.buffer, ts.tubes.byteOffset), pv = new DataView(ts.points.buffer, ts.points.byteOffset);
  const first = tv.getUint32(ti * 16, true), cnt = tv.getUint16(ti * 16 + 4, true);
  c = { f: new Float64Array(cnt), p: new Float64Array(cnt * 3), w: new Float64Array(cnt * 2) };
  for (let i = 0; i < cnt; i++) {
    c.f[i] = pv.getUint16((first + i) * 28 + 8, true) / 65535 * ts.timeMax;
    c.w[i * 2] = pv.getUint8((first + i) * 28 + 24) / 255 * ts.swayMax;
    c.w[i * 2 + 1] = ts.phaseRange[0] + pv.getUint8((first + i) * 28 + 26) / 255 * (ts.phaseRange[1] - ts.phaseRange[0]);
    for (let k = 0; k < 3; k++) c.p[i * 3 + k] = ts.positionMin[k] + pv.getUint16((first + i) * 28 + k * 2, true) / 65535 * ts.positionRange[k];
  }
  C.set(ti, c);
  return c;
}
// (out: x, y, z, then the wind sway and phase there)
function tubeTip(ts, ti, t, out = [0, 0, 0, 0, 0]) {
  const { f, p, w } = tubePath(ts, ti), n = f.length;
  let lo = 0, hi = n - 1;
  while (lo < hi) { const mid = (lo + hi + 1) >> 1; if (f[mid] <= t) lo = mid; else hi = mid - 1; }
  const g = lo + 1 >= n || f[lo] > t ? 0 : f[lo + 1] > f[lo] ? clamp((t - f[lo]) / (f[lo + 1] - f[lo]), 0, 1) : 1, next = Math.min(lo + 1, n - 1);
  for (let k = 0; k < 3; k++) out[k] = p[lo * 3 + k] + (p[next * 3 + k] - p[lo * 3 + k]) * g;
  for (let k = 0; k < 2; k++) out[3 + k] = w[lo * 2 + k] + (w[next * 2 + k] - w[lo * 2 + k]) * g;
  return out;
}
// The anchored instances of a set moved to growth time g: by tip(g) - tip(age), their
// wind sway and phase by the tip's change too (each tube's shift once; the tip at the age kept)
function moveAnchored(m, g) {
  const A = m.anch;
  if (!A || A.at === g) return;
  A.at = g;
  const top = A.ts.age;
  if (!A.topTip) A.topTip = new Map();
  const shifts = new Map(), a = [0, 0, 0, 0, 0], ZERO = [0, 0, 0, 0, 0];
  const shift = (ti) => {
    let d = shifts.get(ti);
    if (d) return d;
    let b = A.topTip.get(ti);
    if (!b) { b = tubeTip(A.ts, ti, top); A.topTip.set(ti, b); }
    tubeTip(A.ts, ti, g, a);
    d = a.map((v, q) => v - b[q]);
    shifts.set(ti, d);
    return d;
  };
  const dv = A.dv, lo = A.lo, rng = A.rng, base = A.base, tube = A.tube;
  for (let k = 0; k < base.length; k++) {
    const ti = tube[k], d = ti === 0xffffffff ? ZERO : shift(ti), bk = base[k];
    for (let q = 0; q < 3; q++) {
      const v = (bk[q] + d[q] - lo[q]) / rng[q];
      dv.setUint16(k * 24 + q * 2, Math.round((v < 0 ? 0 : v > 1 ? 1 : v) * 65535), true);
    }
    if (A.swayMax > 0) dv.setUint8(k * 24 + 18, Math.round(clamp((bk[3] + d[3]) / A.swayMax, 0, 1) * 255));
    const phaseSpan = A.phaseRange[1] - A.phaseRange[0];
    if (phaseSpan > 0) dv.setUint16(k * 24 + 20, Math.round(clamp((bk[4] + d[4] - A.phaseRange[0]) / phaseSpan, 0, 1) * 65535), true);
  }
  gl.bindBuffer(gl.ARRAY_BUFFER, m.ib.rec);
  gl.bufferSubData(gl.ARRAY_BUFFER, 0, A.rec);
}

function buildLines(lightDir, collider) {
  const lp = [], lc = [];
  const seg = (a, b, c) => { lp.push(...a, ...b); lc.push(...c, ...c); };
  // the soil's surface as a grid; out of soil only the holder's ring round the collar
  if (state.rootMedium === 'soil') {
    for (let i = -6; i <= 6; i++) {
      const c = i === 0 ? [0.22, 0.30, 0.42] : [0.13, 0.18, 0.26];
      seg([i, 0, -6], [i, 0, 6], c); seg([-6, 0, i], [6, 0, i], c);
    }
  }
  if (state.showLightDirection) {
    const lo = [cam.panX, Math.max(1.5, cam.targetY), cam.panZ];
    seg(lo, V3.addS(lo, lightDir, 2.2), [1.0, 0.86, 0.25]);
  }

  const circle = (cx, y, cz, r, c, segs = 24) => {
    for (let i = 0; i < segs; i++) {
      const a0 = (i / segs) * Math.PI * 2, a1 = ((i + 1) / segs) * Math.PI * 2;
      seg([cx + Math.cos(a0) * r, y, cz + Math.sin(a0) * r], [cx + Math.cos(a1) * r, y, cz + Math.sin(a1) * r], c);
    }
  };

  if (state.rootMedium !== 'soil') {
    const holderRadius = Math.max(0.08, 1.2 * state.crownRadius, 0.04 * state.camDist);
    circle(0, 0, 0, holderRadius, [0.22, 0.30, 0.42], 32);
    circle(0, 0, 0, holderRadius * 1.5, [0.13, 0.18, 0.26], 32);
  }
  const oc = [0.25, 0.72, 0.95];
  if (state.waterLevel > 0.02) {
    const wc = [0.16, 0.72, 0.88];
    circle(0, state.waterLevel, 0, 2.2, wc, 32);
    circle(0, state.waterLevel, 0, 1.1, wc, 24);
    seg([-2.2, state.waterLevel, 0], [2.2, state.waterLevel, 0], wc);
    seg([0, state.waterLevel, -2.2], [0, state.waterLevel, 2.2], wc);
  }
  // posts, wires and walls are drawn as the support mesh; only the pod stays a wireframe
  if (state.supportMode === 'pod') {
    for (let k = -2; k <= 2; k++) {
      const y = 2.2 + k * 0.75, r = Math.sqrt(Math.max(0.01, 2.2 * 2.2 - (k * 0.75) ** 2));
      circle(0, y, 0, r, oc, 28);
    }
  }

  if (state.showCollider && collider) {
    const cc = [0.22, 0.95, 0.55];
    circle(0, 0.02, 0, collider.radius, cc);
    circle(0, collider.height, 0, collider.radius, cc);
    for (let k = 0; k < 4; k++) {
      const a = (k / 4) * Math.PI * 2;
      seg([Math.cos(a) * collider.radius, 0.02, Math.sin(a) * collider.radius], [Math.cos(a) * collider.radius, collider.height, Math.sin(a) * collider.radius], cc);
    }
  }

  if (lineVAO) gl.deleteVertexArray(lineVAO);
  lineVAO = gl.createVertexArray(); gl.bindVertexArray(lineVAO);
  const b0 = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, b0);
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(lp), gl.STATIC_DRAW);
  gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, 0, 0);
  const b1 = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, b1);
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(lc), gl.STATIC_DRAW);
  gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, 0, 0);
  gl.bindVertexArray(null);
  lineCount = lp.length / 3;
}

let curLightDir = [0.5, 0.8, 0.3];
let curSeasonKeys = [0, 1 / 2.2, 0.42, 0.78];   // the plant's (PlantOutput.seasonKeys)
let curMaterials = null;                        // the plant's (PlantOutput.materials)
let curCropLoad = null;                         // the crop's weight over the year (PlantOutput.cropLoad: meshes and instances move by it in the shaders)
// Plants are built by the worker (in a standalone copy, from a Blob of its inlined blocks).
// Without workers (an old browser, or a page opened from a file) the page builds on its own
// thread.
let verdant = null, lastRequested = '';
// A worker that fails before saying anything can't load here (a sandbox, a host without the
// file): build on the page from then on, and hand the client inert workers so it stops
// making new ones
let workerBroken = false;
function makeVerdantWorker() {
  if (workerBroken) return { postMessage() {}, terminate() {}, onmessage: null, onerror: null };
  const inl = document.getElementById('VerdantWorker');
  let w;
  if (inl && inl.textContent) {   // a standalone copy
    if (!makeVerdantWorker.url) {
      const bin = document.getElementById('verdant-wasm-bin');
      const pre = bin ? 'self.VERDANT_WASM_BASE64 = ' + JSON.stringify(bin.textContent.trim()) + ';\n' : '';
      const ids = ['VerdantConstants', 'VerdantParams', 'VerdantOutput', 'VerdantWasm', 'ParamsPack', 'VerdantWorker'];
      const src = pre + ids.map(id => document.getElementById(id).textContent).join('\n;\n');
      makeVerdantWorker.url = URL.createObjectURL(new Blob([src], { type: 'text/javascript' }));
    }
    w = new Worker(makeVerdantWorker.url);
  } else {
    if (location.protocol === 'file:') throw new Error('a page opened from a file runs no worker');
    w = new Worker('src/VerdantWorker.js');
  }
  let heard = false;
  w.addEventListener('message', () => { heard = true; });
  w.addEventListener('error', () => {
    if (heard || workerBroken) return;
    workerBroken = true;
    console.warn('the generator worker did not load; building on the page');
    setTimeout(() => { verdant = false; lastRequested = ''; regenerate(); }, 0);
  });
  return w;
}
function verdantClient() {
  if (verdant === null) {
    try { verdant = new VerdantClient(makeVerdantWorker); }
    catch (err) { verdant = false; console.warn('no generator worker; building on the page:', err.message); }
  }
  return verdant;
}
// Everything a build depends on. Not the season, which is drawn live, so moving Time within
// a year never rebuilds; and when playing growth back, not the age either.
const buildKey = () => JSON.stringify({ ...state, season: 0, ...(playbackOn() ? { ontogenyAge: 1, clusterSizeRatio: 0 } : {}) });
function regenerateLive() { if (buildKey() !== lastRequested) regenerate(); }
// a control let go: build only if its last value wasn't already asked for
function regenerateIfPending() { if (buildKey() !== lastRequested) regenerate(); }
function regenerate() {
  lastRequested = buildKey();
  refreshApplies();
  const params = presetParams();
  // growth playback: the plant at full age, played back to the Time (no rebuild as it moves)
  // (and no twig clusters: each twig plays back on its own, leaf by leaf; drawn, clusters
  // saved nothing here: the oak 5.4M triangles without, 5.6M with)
  const pb = playbackOn();
  if (pb) { params.age01 = 1; params.habit = { ...(params.habit || {}), clusterMaxSizeRatio: 0 }; }
  const client = verdantClient();
  const msEl = document.getElementById('st-ms');
  if (!client) {
    try { applyPlant(localPlant(params), pb); } catch (err) { showError('Generation Error: ' + err.message); }
    return;
  }
  msEl.textContent = 'building';
  client.generate({ params, onProgress: (pass, f) => { msEl.textContent = pass + ' ' + Math.round(f * 100) + '%'; } })
    .then((p) => applyPlant(p, pb), (err) => { if (err.name !== 'VerdantCancelled' && !workerBroken) showError('Generation Error: ' + err.message); });
}
// the page's own build (no worker): packed as the worker packs it, its templates
// kept here as the client keeps them
const localTemplates = new Map(), localSent = new Set();
// parameter structs (a request's) as the core's flat parameters, onto the defaults
const flatOf = (params) => ({ ...DEFAULTS, ...paramsToFlat(mergeParams(DEFAULT_PARAMS, params)) });
function localPlant(params) {
  if (!pageCore) throw new Error('the core\'s module did not load');
  const { plant, templates } = pageCore.generate(flatOf(params), localSent);
  for (const t of templates) localTemplates.set(t.id, t);
  return plant;
}
// where the templates live: the client's, or the page's own
const templateOf = (id) => (verdant ? verdant.template(id) : localTemplates.get(id));
// templates the shown plant doesn't use are dropped (each build of a changed leaf
// makes new ones)
function forgetUnused(plant) {
  const used = new Set(plant.instanceSets.map(s => s.template));
  if (verdant) verdant.forget([...verdant.templates.keys()].filter(id => !used.has(id)));
  else for (const id of [...localTemplates.keys()]) if (!used.has(id)) { localTemplates.delete(id); localSent.delete(id); }
}
function applyPlant(plant, playback = false) {
  try {
    curPlayback = playback && !!(plant.tubes && plant.tubes.tubeCount);
    curTop = plant.tubes ? plant.tubes.age : 0; curYears = plant.tubes ? plant.tubes.years : 1;
    for (const m of [supportGL, ...instMeshes.flatMap(im => im && im.lod ? im.lods : [im])]) { if (!m) continue; gl.deleteVertexArray(m.vao); m.vbos.forEach(b => gl.deleteBuffer(b)); }
    supportGL = uploadMesh(VerdantMesh.supportMesh(plant.supports));
    if (supportGL) supportGL.mat = 'support';
    deleteTubes(tubeGL); tubeGL = uploadTubes(plant.tubes);
    deleteOrgans(organGL); organGL = uploadOrgans(plant.organSets);
    deleteFronds(frondGL); frondGL = uploadFronds(plant.organSets);
    for (const m of linearGL) { gl.deleteVertexArray(m.vao); m.vbos.forEach(b => gl.deleteBuffer(b)); }
    linearGL = uploadLinearOrgans(plant.organSets);
    deleteRecorded(recGL); recGL = uploadRecorded(plant.organSets);
    const tagged = (im, mat) => { if (im) im.mat = mat; return im; };
    // each set with its template's levels and settings (the renderer's form)
    // (a twig cluster: its foliage at the level its leaves or needles read at, lodSize
    // times the instance's scale, and its wood at the same level)
    instMeshes = plant.instanceSets.flatMap(set0 => {
      const t = templateOf(set0.template);
      const set = { ...set0, tkind: t ? t.kind : null, tubes: plant.tubes };
      if (!t) throw new Error('template ' + set.template + ' missing');
      if (t.kind === 'cluster') return t.parts.map(part => tagged(uploadInstanced({ ...set, lods: part.lods, lodKind: t.lodKind, lodRows: t.lodRows, needleWidth: t.lodSize, lodSize: t.lodSize, perScale: true }), part.material));
      if (t.kind === 'flower' || t.kind === 'fruit') return [tagged(uploadInstanced({ ...set, lods: t.parts[0].lods, lodKind: t.lodKind, lodSize: t.lodSize, timelineKind: t.timeline }), t.parts[0].material)];
      return [tagged(uploadInstanced({ ...set, lods: t.parts[0].lods, lodKind: t.lodKind, lodRows: t.lodRows, needleWidth: t.needleWidth, lodSize: t.lodSize, perScale: t.lodSize != null, timelineKind: t.timeline ? 'leaf' : null }), t.parts[0].material)];
    });
    forgetUnused(plant);
    curLightDir = plant.lightDir;
    curSeasonKeys = plant.seasonKeys;
    curMaterials = plant.materials;
    curCropLoad = plant.cropLoad || null;
    buildLines(plant.lightDir, plant.collider);
    document.getElementById('st-tris').textContent = Math.round(plant.stats.triangles).toLocaleString();
    document.getElementById('st-br').textContent = plant.stats.branches;
    document.getElementById('st-lf').textContent = plant.stats.leaves;
    document.getElementById('st-vg').textContent = plant.site.vigor.toFixed(2) + (plant.site.limitedBy ? ' (' + plant.site.limitedBy + (plant.site.dead ? ', dead' : '') + ')' : '');
    document.getElementById('st-ms').textContent = plant.stats.ms.toFixed(1) + 'ms';
  } catch (err) {
    showError('Display Error: ' + err.message);
  }
}

// The presets by kind of plant, as the drawer groups them (each preset in one group)
const PRESET_GROUPS = [
  ['Broadleaf trees', [
    ['oak', 'Oak'], ['willow', 'Willow'], ['birch', 'Birch'], ['poplar', 'Lombardy Poplar'], ['maple', 'Japanese Maple'],
    ['aspen', 'Aspen'], ['rowan', 'Rowan'], ['beech', 'Beech'], ['hornbeam', 'Hornbeam'], ['lime', 'Lime'],
    ['ash', 'Ash'], ['alder', 'Alder'], ['elder', 'Black Elder'], ['holmoak', 'Holm oak'], ['corkoak', 'Cork oak'],
    ['baobab', 'Baobab'], ['banyan', 'Banyan'], ['acacia', 'Umbrella Thorn'], ['marula', 'Marula'], ['fevertree', 'Fever tree'],
    ['kapok', 'Kapok'], ['canopytree', 'Canopy tree'], ['mangrove', 'Mangrove']
  ]],
  ['Conifers', [
    ['spruce', 'Spruce'], ['pine', 'Scots Pine'], ['larch', 'Larch'], ['silverfir', 'Silver fir'], ['mountainpine', 'Mountain pine'],
    ['stonepine', 'Stone pine'], ['juniper', 'Juniper'], ['cypress', 'Cypress'], ['araucaria', 'Monkey Puzzle']
  ]],
  ['Fruit trees', [
    ['apple', 'Apple'], ['pear', 'Pear'], ['cherry', 'Cherry'], ['plum', 'Plum'], ['peach', 'Peach'],
    ['fig', 'Fig'], ['pomegranate', 'Pomegranate'], ['olive', 'Olive'], ['orange', 'Orange'], ['lemon', 'Lemon'],
    ['mango', 'Mango'], ['avocado', 'Avocado'], ['papaya', 'Papaya'], ['banana', 'Banana'], ['cocoa', 'Cocoa'],
    ['coffee', 'Coffee']
  ]],
  ['Soft fruit and vines', [
    ['strawberry', 'Strawberry'], ['raspberry', 'Raspberry'], ['blackcurrant', 'Blackcurrant'], ['gooseberry', 'Gooseberry'], ['blueberry', 'Blueberry'],
    ['grape', 'Grape'], ['kiwi', 'Kiwifruit'], ['pineapple', 'Pineapple']
  ]],
  ['Fruiting vegetables', [
    ['tomato', 'Tomato (Staked)'], ['chilli', 'Chilli'], ['bellpepper', 'Bell pepper'], ['aubergine', 'Aubergine'], ['cucumber', 'Cucumber'],
    ['courgette', 'Courgette'], ['pumpkin', 'Pumpkin'], ['watermelon', 'Watermelon'], ['melon', 'Melon'], ['bean', 'Runner Bean'],
    ['pea', 'Pea']
  ]],
  ['Roots, leaves and heads', [
    ['potato', 'Potato'], ['sweetpotato', 'Sweet potato'], ['cassava', 'Cassava'], ['carrot', 'Carrot'], ['beetroot', 'Beetroot'],
    ['sugarbeet', 'Sugar beet'], ['radish', 'Radish'], ['onion', 'Onion'], ['leek', 'Leek'], ['lettuce', 'Lettuce'],
    ['cabbage', 'Cabbage'], ['spinach', 'Spinach'], ['kale', 'Kale'], ['chard', 'Chard'], ['celery', 'Celery'],
    ['rhubarb', 'Rhubarb'], ['cauliflower', 'Cauliflower'], ['broccoli', 'Broccoli'], ['artichoke', 'Artichoke']
  ]],
  ['Cereals and field crops', [
    ['wheat', 'Wheat'], ['barley', 'Barley'], ['oats', 'Oats'], ['rye', 'Rye'], ['rice', 'Rice'],
    ['maize', 'Maize'], ['sorghum', 'Sorghum'], ['millet', 'Pearl millet'], ['sugarcane', 'Sugarcane'], ['soybean', 'Soybean'],
    ['peanut', 'Peanut'], ['rapeseed', 'Rapeseed'], ['sunflower', 'Sunflower'], ['tea', 'Tea'], ['hops', 'Hops']
  ]],
  ['Shrubs', [
    ['bush', 'Shrub'], ['rose', 'Dog Rose'], ['hazel', 'Hazel'], ['holly', 'Holly'], ['hedgerow', 'Hawthorn Hedgerow'],
    ['greenalder', 'Green alder'], ['heather', 'Heather'], ['bilberry', 'Bilberry'], ['gorse', 'Gorse'], ['lentisk', 'Lentisk'],
    ['tamarisk', 'Tamarisk'], ['creosote', 'Creosote bush'], ['sagebrush', 'Sagebrush'], ['dwarfbirch', 'Dwarf birch'], ['dwarfwillow', 'Dwarf willow']
  ]],
  ['Palms and succulents', [
    ['palm', 'Palm'], ['datepalm', 'Date palm'], ['doumpalm', 'Doum palm'], ['dragon', 'Dragon Tree'], ['cactus', 'Cactus'],
    ['opuntia', 'Prickly Pear'], ['agave', 'Agave (Mast)'], ['aloe', 'Aloe'], ['echeveria', 'Echeveria']
  ]],
  ['Grasses, reeds and water plants', [
    ['grass', 'Grass'], ['savannagrass', 'Savanna grass'], ['feathergrass', 'Feather grass'], ['cottongrass', 'Cottongrass'], ['bamboo', 'Bamboo'],
    ['reed', 'Reed'], ['bulrush', 'Bulrush'], ['lotus', 'Lotus'], ['kelp', 'Bull Kelp']
  ]],
  ['Ferns, climbers and flowers', [
    ['fern', 'Fern'], ['treefern', 'Tree fern'], ['ivy', 'Ivy (Wall)'], ['liana', 'Liana'], ['monstera', 'Monstera (Moss Pole)'],
    ['orchid', 'Orchid'], ['pitcher', 'Pitcher'], ['tulip', 'Tulip'], ['dahlia', "Dahlia 'Yellow Hammer'"], ['bonsai', 'Bonsai (Trident Maple)'],
    ['orbital', '0g Vine']
  ]]
];
const PRESET_LIST = PRESET_GROUPS.flatMap(([, list]) => list);

// the surface sliders change only how the plant is drawn: no rebuild
function liveMaterials() { if (pageCore) curMaterials = pageCore.materials(flatOf(presetParams())); return false; }
const SECTIONS = [
  {
    title: 'Environment', gravButtons: true, items: [
      { type: 'head', lbl: 'Gravity' },
      { type: 'range', k: 'gravity', lbl: 'Gravity (m/s²)', min: 0, max: 15, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Light' },
      { type: 'range', k: 'lightAz', lbl: 'Light Azimuth', min: 0, max: 360, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'lightEl', lbl: 'Light Elevation', min: -20, max: 90, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'skyLightFraction', lbl: 'Sky Light Share (vs Sun Only)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Wind' },
      { type: 'range', k: 'wind', lbl: 'Wind Strength', min: 0, max: 1, step: 0.02, regen: false, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'windRefSpeed', lbl: 'Wind Speed at Wind 1', min: 1, max: 20, step: 0.5, fmt: v => v.toFixed(1) + ' m/s' },
      { type: 'head', lbl: 'Water' },
      { type: 'range', k: 'waterLevel', lbl: 'Water Surface Y (m)', min: 0, max: 8, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'fluidCurrent', lbl: 'Fluid Current', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'buoyancy', lbl: 'Aquatic Buoyancy at 1 g', min: -1, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Ground & Substrate' },
      { type: 'select', k: 'rootMedium', lbl: 'Root Medium', opts: [['soil', 'Soil'], ['water_culture', 'Water Culture (Hydroponic)'], ['mist', 'Mist (Aeroponic)'], ['none', 'None (Bare-Rooted, Dry)']] },
      { type: 'range', k: 'groundSlope', lbl: 'Ground Slope (roots)', min: 0, max: 60, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'groundAspect', lbl: 'Ground Aspect (downhill)', min: 0, max: 360, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'head', lbl: 'Site (not given until moved)' },
      { type: 'range', k: 'warmestMonthC', lbl: 'Warmest Month Mean', min: 0, max: 40, step: 0.5, fmt: v => v == null ? 'not given' : v.toFixed(1) + ' °C' },
      { type: 'range', k: 'coldestMonthC', lbl: 'Coldest Month Mean', min: -50, max: 30, step: 0.5, fmt: v => v == null ? 'not given' : v.toFixed(1) + ' °C' },
      { type: 'range', k: 'soilMoisture', lbl: 'Soil Moisture (0 Dry .. 1 Waterlogged)', min: 0, max: 1, step: 0.01, fmt: v => v == null ? 'not given' : v.toFixed(2) },
      { type: 'range', k: 'soilDepth', lbl: 'Soil Depth', min: 0, max: 3, step: 0.05, fmt: v => v == null ? 'not given' : v.toFixed(2) + ' m' },
      { type: 'range', k: 'soilFertility', lbl: 'Soil Fertility (0 Barren .. 1 Rich)', min: 0, max: 1, step: 0.01, fmt: v => v == null ? 'not given' : v.toFixed(2) },
      { type: 'range', k: 'soilPH', lbl: 'Soil pH', min: 3, max: 9, step: 0.1, fmt: v => v == null ? 'not given' : v.toFixed(1) },
      { type: 'range', k: 'substrateTilt', lbl: 'Epiphyte Substrate Tilt', min: 0, max: 90, step: 1, fmt: v => Math.round(v) + '°' }
    ]
  },
  {
    title: 'Ontogeny & Phenology', items: [
      { type: 'head', lbl: 'Time & Age' },
      // Time (the page's, not a parameter): years since germination; it sets Age (of
      // the years to maturity) and Season (the time of year), and Play runs it
      { type: 'range', k: 'timeYears', lbl: 'Time (Years: drives Age and Season)', min: 0, max: 2, step: 0.01, playBtn: true,
        get: () => timeYears, set: setTime, maxFn: () => Math.max(1, state.yearsToMaturity) + 1, fmt: v => v.toFixed(2) + ' y' },
      { type: 'range', k: 'ontogenyAge', lbl: 'Ontogenetic Age', min: 0.08, max: 1, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'check', k: 'playbackGrowth', lbl: 'Time Plays One Plant Back (off: rebuild at each age)' },
      { type: 'range', k: 'yearsToMaturity', lbl: 'Years To Maturity', min: 1, max: 200, step: 1, fmt: v => v.toFixed(0) + ' yr' },
      { type: 'range', k: 'season', lbl: 'Season (0 Spring .. 1 End of Winter)', min: 0, max: 1, step: 0.01, regen: false, fmt: v => v.toFixed(2) },   // (live: leaves, flowers, fruit)
      { type: 'head', lbl: 'Leaf Phenology' },
      { type: 'range', k: 'foliageSeasons', lbl: 'Leaf Longevity (Years on the Shoot)', min: 0.5, max: 40, step: 0.5, fmt: v => v.toFixed(1) + ' yr' },
      { type: 'range', k: 'abscission', lbl: 'Deciduousness (Share of Leaves Shed Each Year)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'leafOutTime', lbl: 'Leaf Flush (Bud Burst, Time of Year)', min: 0, max: 1, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'leafAutumnTime', lbl: 'Autumn Senescence (Time of Year)', min: 0, max: 1, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'leafFallTime', lbl: 'Leaf Fall (Abscission, Time of Year)', min: 0, max: 1, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'shootDieDownTime', lbl: 'Shoots Die Down (Herbaceous; null = Never)', min: 0, max: 1, step: 0.01, regen: true, fmt: v => v == null ? 'never' : v.toFixed(2) },
      { type: 'head', lbl: 'Flowering & Fruiting' },
      // the plant's year (season units; past 1 is next year): flowers and fruit follow
      // the Season slider by these
      { type: 'range', k: 'bloomTime', lbl: 'Anthesis (Full Bloom, Time of Year)', min: 0, max: 1, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'floweringTime', lbl: 'Flower Lasts (Bud to Wilted, Years)', min: 0.01, max: 0.4, step: 0.005, fmt: v => v.toFixed(3) },
      { type: 'range', k: 'phenologySpread', lbl: 'Flowering Asynchrony (Phenology Spread)', min: 0, max: 0.5, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'ripeTime', lbl: 'Fruit Ripe (Time of Year; > 1 Next Year)', min: 0, max: 2, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'fruitFallTime', lbl: 'Fruit Falls (null = a Quarter Year after Ripe)', min: 0, max: 2.5, step: 0.01, fmt: v => v == null ? 'default' : v.toFixed(2) }
    ]
  },
  {
    title: 'Habit & Architecture', items: [
      { type: 'head', lbl: 'Growth Form' },
      { type: 'select', k: 'meristemLayout', lbl: 'Growth Form', opts: [['branching_axes', 'Branching Axes'], ['basal_rosette', 'Basal Rosette'], ['apical_rosette', 'Apical Rosette'], ['caespitose_tussock', 'Caespitose Tussock']] },
      { type: 'range', k: 'orders', lbl: 'Branch Orders', min: 1, max: 8, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'stemCount', lbl: 'Basal Stems', min: 1, max: 60, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'stemRowLength', lbl: 'Stems Planted in a Row (m; 0 = Ring)', min: 0, max: 30, step: 0.1, fmt: v => v.toFixed(1) },
      { type: 'range', k: 'basalSpread', lbl: 'Basal Spread', min: 0, max: 78, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'prostrate', lbl: 'Prostrate (Procumbent) Habit at 1 g', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Branching' },
      { type: 'select', k: 'habit', lbl: 'Branching Pattern', opts: [['monopodial', 'Monopodial'], ['sympodial', 'Sympodial'], ['dichotomous', 'Dichotomous']] },
      { type: 'range', k: 'forkCount', lbl: 'Shoots at a Fork (0 auto)', min: 0, max: 3, step: 1, fmt: v => v > 0 ? String(v) : 'auto' },
      { type: 'check', k: 'forkContinuesAxis', lbl: 'Fork Shoots Continue the Axis' },
      { type: 'range', k: 'apical', lbl: 'Apical Dominance', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'acrotony', lbl: 'Basitony ↔ Acrotony (Shrub ↔ Tree)', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'lateralLengthTaper', lbl: 'Lateral Length Taper to Tip (in Full at Acrotony 0)', min: 0, max: 1.05, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'branchComplement', lbl: 'Shoots per Breaking Bud (Complement)', min: 1, max: 9, step: 1, fmt: v => String(Math.round(v)) },
      { type: 'range', k: 'complementSpreadDeg', lbl: 'Complement Spread', min: 0, max: 180, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'head', lbl: 'Phyllotaxis' },
      { type: 'select', k: 'phyllo', lbl: 'Phyllotaxis', opts: [['spiral', 'Spiral'], ['distichous', 'Distichous (2 ranks)'], ['decussate', 'Decussate (pairs)'], ['whorled', 'Whorled']] },
      { type: 'range', k: 'divAngle', lbl: 'Divergence Angle', min: 30, max: 180, step: 0.5, fmt: v => v.toFixed(1) + '°' },
      { type: 'select', k: 'distichousPlane', lbl: 'Distichous Ranks Plane', opts: [['random', 'Any (Random)'], ['horizontal', 'Horizontal (Flat Sprays)']] },
      { type: 'range', k: 'pairTwist', lbl: 'Pair Twist (Decussate)', min: 0, max: 180, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'whorlCount', lbl: 'Whorl Count (Whorled)', min: 2, max: 8, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'whorlTwist', lbl: 'Whorl Twist (Whorled; null = Alternating)', min: 0, max: 180, step: 1, fmt: v => v == null ? 'alternating' : Math.round(v) + '°' },
      { type: 'head', lbl: 'Nodes & Internodes' },
      { type: 'range', k: 'internodeLength', lbl: 'Internode Length (0 = auto)', min: 0, max: 0.6, step: 0.005, fmt: v => (v > 0 ? v.toFixed(3) + ' m' : 'auto') },
      { type: 'range', k: 'minNodesPerAxis', lbl: 'Min Nodes per Axis (auto)', min: 2, max: 12, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'nodeDeflectionDeg', lbl: 'Flexuous Axis (Zig-Zag at Nodes)', min: 0, max: 40, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'head', lbl: 'Short Shoots (Brachyblasts)' },
      { type: 'range', k: 'shortShootFraction', lbl: 'Short Shoots (Share of Buds)', min: 0, max: 1, step: 0.01, fmt: v => Math.round(v * 100) + '%' },
      { type: 'range', k: 'shortShootLeaves', lbl: 'Leaves per Short Shoot', min: 1, max: 40, step: 1, fmt: v => String(Math.round(v)) },
      { type: 'range', k: 'shortShootLengthFrac', lbl: 'Short Shoot Length (of Leaf)', min: 0.02, max: 1, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'shortShootAngleDeg', lbl: 'Short Shoot Angle to Axis', min: 10, max: 90, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'shortShootLeafAngleDeg', lbl: 'Spur Leaf Spread', min: 10, max: 110, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'head', lbl: 'Canopy Light & Crown Shaping' },
      { type: 'range', k: 'shadeTol', lbl: 'Shade Tolerance', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'lightExtinction', lbl: 'Light Extinction by Foliage (k)', min: 0, max: 1.5, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'clumpingIndex', lbl: 'Foliage Clumping Index (shade share)', min: 0.05, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'spaceComp', lbl: 'Space Competition', min: 0, max: 1.5, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'windFlagging', lbl: 'Wind Flagging (Krummholz)', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'dieback', lbl: 'Crown Dieback', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Clonal Growth (Suckers & Stolons)' },
      { type: 'range', k: 'suckerCount', lbl: 'Suckers (Shoots from the Corm)', min: 0, max: 6, step: 1, fmt: v => v.toFixed(0) },
      { type: 'range', k: 'suckerEmergence', lbl: 'First Sucker Emerges (x Time to Maturity)', min: 0, max: 0.92, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'suckerInterval', lbl: 'Between Suckers (x Time to Maturity)', min: 0, max: 0.5, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'suckerSpacing', lbl: 'Sucker Spacing (x Stem Radius)', min: 0.5, max: 6, step: 0.1, fmt: v => v.toFixed(1) },
      { type: 'range', k: 'suckerLeanDeg', lbl: 'Sucker Lean (deg)', min: 0, max: 45, step: 1, fmt: v => v.toFixed(0) },
      { type: 'range', k: 'stolonCount', lbl: 'Stolons (Runners)', min: 0, max: 12, step: 1, fmt: v => v.toFixed(0) },
      { type: 'range', k: 'stolonLength', lbl: 'Stolon Length (m)', min: 0.05, max: 2, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'stolonEmergence', lbl: 'First Stolon Emerges (x Time to Maturity)', min: 0, max: 0.95, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'stolonInterval', lbl: 'Between Stolons (x Time to Maturity)', min: 0, max: 0.5, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'stolonRadius', lbl: 'Stolon Radius (m)', min: 0.0005, max: 0.01, step: 0.0005, fmt: v => v.toFixed(4) }
    ]
  },
  {
    title: 'Tropisms & Biomechanics', items: [
      { type: 'head', lbl: 'Gravity Sensing & Gravimorphism' },
      { type: 'range', k: 'gravSenseHalfG', lbl: 'Gravity Sensing: Half Response At (g; 0 = linear in g)', min: 0, max: 1, step: 0.005, fmt: v => v > 0 ? v.toFixed(3) + ' g' : 'linear' },
      { type: 'range', k: 'gravimorphism', lbl: 'Gravimorphism: Build Adapts to Gravity (1 = as Seedlings in Orbit)', min: 0, max: 4, step: 0.05, fmt: v => v > 0 ? v.toFixed(2) : 'off' },
      { type: 'range', k: 'gravimorphFloorG', lbl: 'Gravimorphism: Built as in 0 g Below', min: 0.01, max: 1, step: 0.01, fmt: v => v.toFixed(2) + ' g' },
      { type: 'head', lbl: 'Tropisms' },
      { type: 'range', k: 'gravTrop', lbl: 'Gravitropism at 1 g (-Up/+Down)', min: -4, max: 10, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'gravTropOnset', lbl: 'Gravitropism Onset (Elbow)', min: 0, max: 2, step: 0.02, fmt: v => v.toFixed(2) + ' m' },
      { type: 'range', k: 'photo', lbl: 'Phototropism', min: -0.5, max: 1.5, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'auto', lbl: 'Autotropism', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Nutation & Torsion' },
      { type: 'range', k: 'nutationDegPerM', lbl: 'Nutation Imprint (°/m, left = auto)', min: -1, max: 120, step: 1, fmt: v => (v < 0 ? 'auto' : Math.round(v) + '°/m') },
      { type: 'range', k: 'nutationWavelength', lbl: 'Nutation Wavelength', min: 0.1, max: 3, step: 0.05, fmt: v => (v == null ? 'auto' : v.toFixed(2) + ' m') },
      { type: 'range', k: 'torsion', lbl: 'Axis Torsion (Twist, °/m)', min: -40, max: 40, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'head', lbl: 'Biomechanics' },
      { type: 'range', k: 'sag', lbl: 'Self-Weight Sag at 1 g', min: 0, max: 2, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'stemModulusGPa', lbl: 'Stem Stiffness E (Wind Sway)', min: 0.2, max: 20, step: 0.1, fmt: v => v.toFixed(1) + ' GPa' }
    ]
  },
  {
    title: 'Climbing & Support', items: [
      { type: 'head', lbl: 'Climbing Habit' },
      { type: 'select', k: 'climbingMode', lbl: 'Climbing Mechanism', opts: [['none', 'None'], ['twining', 'Twining'], ['adventitious_cling', 'Root Climber (Adventitious Roots)'], ['tied', 'Tied (trained)']] },
      { type: 'range', k: 'circumnutationRadius', lbl: 'Circumnutation Sweep Radius (m, 0 = reach 1.8 m)', min: 0, max: 1, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'thigmoWeight', lbl: 'Thigmotropism Weight', min: 0, max: 4, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'selfSupportLength', lbl: 'Self-Support Length (m beyond a support, 0 = any)', min: 0, max: 3, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Tendrils' },
      { type: 'range', k: 'tendrilProb', lbl: 'Tendril per Node (Probability)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'tendrilLength', lbl: 'Tendril Length (x Leaf Size)', min: 0.1, max: 2, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'tendrilCoils', lbl: 'Tendril Coil Turns', min: 0.5, max: 12, step: 0.5, fmt: v => v.toFixed(1) },
      { type: 'head', lbl: 'Support Structure' },
      { type: 'select', k: 'supportMode', lbl: 'Support / Obstacle', opts: [['none', 'None'], ['stake', 'Stake'], ['trellis', 'Wire Trellis'], ['mesh', 'Mesh Fence'], ['pergola', 'Pergola'], ['pillar', 'Pillar'], ['wall', 'Wall'], ['pod', '0g Habitat Pod']] },
      { type: 'range', k: 'supportHeight', lbl: 'Support Height', min: 0.3, max: 5, step: 0.05, fmt: v => v.toFixed(2) + ' m' },
      { type: 'range', k: 'supportOffset', lbl: 'Support Offset', min: 0, max: 1, step: 0.01, fmt: v => v.toFixed(2) + ' m' },
      { type: 'range', k: 'supportSpan', lbl: 'Support Span', min: 0.3, max: 5, step: 0.05, fmt: v => v.toFixed(2) + ' m' },
      { type: 'range', k: 'supportWireSpacing', lbl: 'Wire / Rafter Spacing', min: 0.05, max: 1, step: 0.01, fmt: v => v.toFixed(2) + ' m' },
      { type: 'range', k: 'supportWireStart', lbl: 'Lowest Wire', min: 0, max: 2, step: 0.05, fmt: v => v.toFixed(2) + ' m' },
      { type: 'range', k: 'supportRadius', lbl: 'Post Radius', min: 0.005, max: 0.1, step: 0.001, fmt: v => (v * 100).toFixed(1) + ' cm' },
      { type: 'colors', lbl: 'Support Colour', k0: 'supportColor' }
    ]
  },
  {
    title: 'Stem', items: [
      { type: 'head', lbl: 'Stem Thickness (Pipe Model)' },
      { type: 'select', k: 'pipeModel', lbl: 'Pipe Model', opts: [['tips', 'From Tip Radii'], ['leaf_area', 'From Leaf Area (Shinozaki)']] },
      { type: 'range', k: 'pipeExp', lbl: 'Pipe Model Exponent', min: 1.8, max: 3.0, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'woodAreaPerLeafArea', lbl: 'Wood Area per Leaf Area', min: 0.00002, max: 0.004, step: 0.00001, fmt: v => v.toFixed(5) },
      { type: 'range', k: 'disusedPipesPerYear', lbl: 'Disused Pipes per Year of Wood Age', min: 0, max: 2, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Cross-Section & Succulent Stems' },
      { type: 'select', k: 'crossSectionMode', lbl: 'Cross-Section', opts: [['circular', 'Circular'], ['ribbed', 'Ribbed / Fluted'], ['cladode_flat', 'Flattened (Cladode / Phylloclade)']] },
      { type: 'range', k: 'ribCount', lbl: 'Rib Count', min: 4, max: 18, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'ribDepth', lbl: 'Rib Depth', min: 0, max: 0.4, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'cladodeWidth', lbl: 'Cladode Width (x Radius)', min: 0.5, max: 8, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'cladodeThickness', lbl: 'Cladode Thickness (x Radius)', min: 0.1, max: 1.5, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'cladodeProfile', lbl: 'Cladode Pad Profile (0 = Even, 1 = Oval Pads)', min: 0, max: 1, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'jointConstriction', lbl: 'Constriction at Articulations (Ribbed / Cladode)', min: 0, max: 0.8, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'stemChlorophyll', lbl: 'Photosynthetic (Green) Stem', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Caudex' },
      { type: 'range', k: 'caudexSwelling', lbl: 'Caudex Swelling (Pachycaul)', min: 0, max: 1.4, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'caudexPeak', lbl: 'Caudex Peak Height', min: 0.15, max: 0.85, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Nodal Rings & Constrictions (Culm)' },
      { type: 'range', k: 'nodalRingBulge', lbl: 'Nodal Ring Bulge (Culm)', min: 0, max: 0.5, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'internodeConstriction', lbl: 'Internode Constriction (Waist Between Nodes)', min: 0, max: 0.85, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Branch Junctions, Knots & Burls' },
      { type: 'range', k: 'branchCollar', lbl: 'Branch Collar Swelling', min: 0, max: 1, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'junctionBlend', lbl: 'Junction Weld (Shading Blend)', min: 0, max: 3, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'radiusSmoothing', lbl: 'Radius Smoothing at Junctions', min: 0, max: 4, step: 0.1, fmt: v => v.toFixed(1) },
      { type: 'range', k: 'knotSize', lbl: 'Knots / Branch Scars (Shed Branches)', min: 0, max: 1.5, step: 0.05, fmt: v => (v > 0 ? v.toFixed(2) : 'none') },
      { type: 'range', k: 'burlDensity', lbl: 'Burls (per m of Trunk and Limbs)', min: 0, max: 4, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'burlSize', lbl: 'Burl Size (x Stem Radius)', min: 0.1, max: 1.2, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Armature (Stipular Spines & Prickles)' },
      { type: 'range', k: 'stipularSpineLength', lbl: 'Stipular Spines (a pair a node; 0 none)', min: 0, max: 0.12, step: 0.002, fmt: v => v > 0 ? (v * 100).toFixed(1) + ' cm' : 'none' },
      { type: 'range', k: 'stipularSpineAngleDeg', lbl: 'Stipular Spine Angle to the Stem', min: 10, max: 90, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'prickleDensity', lbl: 'Prickles per Metre of Stem (0 none)', min: 0, max: 200, step: 1, fmt: v => Math.round(v) + ' /m' },
      { type: 'range', k: 'prickleLength', lbl: 'Prickle Length', min: 0.001, max: 0.03, step: 0.0005, fmt: v => (v * 1000).toFixed(1) + ' mm' },
      { type: 'range', k: 'prickleAngleDeg', lbl: 'Prickle Angle to the Stem Tip (over 90° hooked)', min: 30, max: 160, step: 1, fmt: v => Math.round(v) + '°' }
    ]
  },
  {
    title: 'Roots', items: [
      { type: 'head', lbl: 'Taproot & Lateral Roots' },
      { type: 'select', k: 'subterranean', lbl: 'Storage Organ', opts: [['none', 'None'], ['taproot', 'Taproot'], ['stolon_tubers', 'Stolons with Tubers']] },
      { type: 'range', k: 'lateralRootCount', lbl: 'Lateral Roots', min: -1, max: 24, step: 1, fmt: v => (v < 0 ? 'Auto' : Math.round(v)) },
      { type: 'range', k: 'lateralRootLength', lbl: 'Lateral Root Reach (m)', min: -1, max: 20, step: 0.05, fmt: v => (v < 0 ? 'Auto' : v.toFixed(2)) },
      { type: 'range', k: 'lateralRootDipDeg', lbl: 'Lateral Root Dip (deg)', min: -1, max: 80, step: 1, fmt: v => (v < 0 ? 'Auto' : v.toFixed(0)) },
      { type: 'head', lbl: 'Tolerance of Rooting Media' },
      { type: 'range', k: 'vigorInSoil', lbl: 'Vigor in Soil (0 Dies, 1 Thrives)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'vigorInWaterCulture', lbl: 'Vigor in Water Culture', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'vigorInMist', lbl: 'Vigor in Mist', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'stemWaterStorage', lbl: 'Stem Water Storage (Succulence)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'vigorBareRooted', lbl: 'Vigor Bare-Rooted (No Medium, Dry)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Tolerance of the Site' },
      { type: 'range', k: 'warmestMonthMin', lbl: 'Warmest Month: Coolest It Lives In', min: 0, max: 30, step: 0.5, fmt: v => v == null ? 'no limit' : v.toFixed(1) + ' °C' },
      { type: 'range', k: 'warmestMonthMax', lbl: 'Warmest Month: Hottest It Lives In', min: 10, max: 45, step: 0.5, fmt: v => v == null ? 'no limit' : v.toFixed(1) + ' °C' },
      { type: 'range', k: 'coldestMonthMin', lbl: 'Coldest Month: Coldest It Lives In', min: -50, max: 25, step: 0.5, fmt: v => v == null ? 'no limit' : v.toFixed(1) + ' °C' },
      { type: 'range', k: 'coldestMonthMax', lbl: 'Coldest Month: Mildest It Lives In', min: -20, max: 30, step: 0.5, fmt: v => v == null ? 'no limit' : v.toFixed(1) + ' °C' },
      { type: 'range', k: 'soilMoistureMin', lbl: 'Driest Soil It Lives In', min: 0, max: 1, step: 0.01, fmt: v => v == null ? 'no limit' : v.toFixed(2) },
      { type: 'range', k: 'soilMoistureMax', lbl: 'Wettest Soil It Lives In', min: 0, max: 1, step: 0.01, fmt: v => v == null ? 'no limit' : v.toFixed(2) },
      { type: 'range', k: 'soilDepthNeeded', lbl: 'Soil Depth Needed', min: 0, max: 3, step: 0.05, fmt: v => v.toFixed(2) + ' m' },
      { type: 'range', k: 'soilFertilityNeeded', lbl: 'Soil Fertility Needed', min: 0, max: 1, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'soilPHMin', lbl: 'Most Acid Soil It Lives In (pH)', min: 3, max: 9, step: 0.1, fmt: v => v == null ? 'no limit' : v.toFixed(2) },
      { type: 'range', k: 'soilPHMax', lbl: 'Most Alkaline Soil It Lives In (pH)', min: 3, max: 9, step: 0.1, fmt: v => v == null ? 'no limit' : v.toFixed(2) },
      { type: 'head', lbl: 'Stolons & Tubers' },
      { type: 'range', k: 'tuberCount', lbl: 'Tubers (One per Stolon, Whole Plant)', min: 1, max: 40, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'tuberStolonLength', lbl: 'Stolon Length', min: 0.02, max: 0.6, step: 0.01, fmt: v => (v * 100).toFixed(0) + ' cm' },
      { type: 'range', k: 'tuberDepth', lbl: 'Stolon Depth (at 1 g)', min: 0.02, max: 0.4, step: 0.01, fmt: v => (v * 100).toFixed(0) + ' cm' },
      { type: 'range', k: 'tuberLength', lbl: 'Tuber Length (the Largest, at Maturity)', min: 0.01, max: 0.3, step: 0.005, fmt: v => (v * 100).toFixed(1) + ' cm' },
      { type: 'range', k: 'tuberElongation', lbl: 'Tuber Elongation (Length / Width)', min: 0.6, max: 4, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'tuberInitiation', lbl: 'Tuber Initiation (of Time to Maturity)', min: 0, max: 0.95, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Buttress Roots' },
      { type: 'range', k: 'buttressCount', lbl: 'Plank Buttress Flanges', min: 0, max: 10, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'buttressReach', lbl: 'Buttress Reach', min: 0, max: 1.4, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Aerial Roots' },
      { type: 'range', k: 'aerialRootDensity', lbl: 'Aerial Root Density', min: 0, max: 3.5, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'aerialRootSpread', lbl: 'Aerial Roots Far Out on Limbs (null = First Found)', min: 0, max: 1, step: 0.05, fmt: v => v == null ? 'first found' : v.toFixed(2) }
    ]
  },
  {
    title: 'Leaf', items: [
      { type: 'head', lbl: 'Leaf Type & Display' },
      { type: 'select', k: 'leafComplexity', lbl: 'Leaf Type', opts: [['simple', 'Simple'], ['pinnate', 'Pinnately Compound'], ['palmate', 'Palmate (Lobes / Leaflets)'], ['needle', 'Needles'], ['spine_cluster', 'Areole Spines']] },
      { type: 'range', k: 'leafDensity', lbl: 'Leaf Density', min: 0, max: 8, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'leafSizeApical', lbl: 'Leaf Size at Axis Tip (x Base)', min: 0.1, max: 2, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'leafAngleJitterDeg', lbl: 'Leaf Angle Jitter', min: 0, max: 45, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'head', lbl: 'Petiole & Sheath' },
      { type: 'range', k: 'petioleRatio', lbl: 'Petiole Ratio', min: 0, max: 0.8, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'petioleThickness', lbl: 'Petiole Thickness', min: 0, max: 0.06, step: 0.002, fmt: v => v.toFixed(3) },
      { type: 'range', k: 'petioleInsertion', lbl: 'Petiole Insertion (Basal ↔ Peltate above 0.32)', min: 0, max: 0.5, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'laminaBendDeg', lbl: 'Lamina Bend at Petiole', min: 0, max: 120, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'nodeSheathLength', lbl: 'Leaf Sheath at Nodes (Culm Sheath, x Internode)', min: 0, max: 1.5, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'nodeSheathExtent', lbl: 'Node Sheaths up to (Fraction of Axis)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'leafSheathLength', lbl: 'Leaf Sheath (Pseudostem, x Leaf Size)', min: 0, max: 1.5, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Lamina Shape' },
      { type: 'range', k: 'laminaAspect', lbl: 'Lamina Aspect (W/L)', min: 0.01, max: 1.6, step: 0.002, fmt: v => v.toFixed(3) },
      { type: 'range', k: 'laminaPeak', lbl: 'Widest Point along Lamina (Ovate ↔ Obovate)', min: 0.15, max: 0.85, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'laminaApexShape', lbl: 'Lamina Apex (0 Acute .. 1 Blunt)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'laminaBaseShape', lbl: 'Lamina Base (0 Tapered .. 1 Rounded)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'laminaThickness', lbl: 'Lamina Thickness (Succulence)', min: 0, max: 0.08, step: 0.002, fmt: v => v.toFixed(3) },
      { type: 'range', k: 'laminaClosure', lbl: 'Lamina Closure (Flat ↔ Tubular / Ascidiate)', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Lamina Curvature & Posture' },
      { type: 'range', k: 'bladeArch', lbl: 'Lamina Arch', min: -2.2, max: 1.8, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'bladeVFold', lbl: 'Lamina Fold (Conduplicate)', min: 0, max: 65, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'laminaCamber', lbl: 'Lamina Camber (U-Cup)', min: -0.8, max: 1.2, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'laminaSag', lbl: 'Lamina Sag at 1 g (null = Self-Weight Sag)', min: 0, max: 2, step: 0.05, fmt: v => v == null ? 'as the stem' : v.toFixed(2) },
      { type: 'range', k: 'leafDroopDeg', lbl: 'Leaf Droop at 1 g', min: 0, max: 120, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'head', lbl: 'Margin' },
      { type: 'range', k: 'marginSerration', lbl: 'Serration Depth', min: 0, max: 0.5, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'marginTeeth', lbl: 'Margin Teeth Count (null = 10)', min: 2, max: 60, step: 1, fmt: v => v == null ? 'default' : String(v) },
      { type: 'range', k: 'marginLobes', lbl: 'Margin Lobes (per Side)', min: 0, max: 12, step: 1, fmt: v => String(v) },
      { type: 'range', k: 'marginLobeDepth', lbl: 'Lobe Sinus Depth (to Midrib)', min: 0, max: 0.95, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'marginRuffle', lbl: 'Margin Undulation', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'marginRuffleCycles', lbl: 'Undulation Waves Along Lamina (null = Default)', min: 1, max: 40, step: 0.5, fmt: v => v == null ? 'default' : v.toFixed(1) },
      { type: 'head', lbl: 'Midrib, Fenestrations & Tears' },
      { type: 'range', k: 'midribRadius', lbl: 'Midrib Radius (x Leaf Length)', min: 0, max: 0.03, step: 0.001, fmt: v => v.toFixed(3) },
      { type: 'range', k: 'laminaHoles', lbl: 'Fenestrations (per Side)', min: 0, max: 8, step: 1, fmt: v => String(v) },
      { type: 'range', k: 'laminaHolePosition', lbl: 'Fenestration Position (Midrib to Margin)', min: 0.1, max: 0.9, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'laminaHoleSize', lbl: 'Fenestration Size', min: 0.05, max: 0.95, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'laminaTears', lbl: 'Tears Along Veins (per Side)', min: 0, max: 16, step: 1, fmt: v => String(v) },
      { type: 'range', k: 'laminaTearDepth', lbl: 'Tear Depth (Fraction to Midrib)', min: 0.05, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'laminaTearDroop', lbl: 'Torn Strip Droop', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'laminaTearGap', lbl: 'Tear Gap', min: 0, max: 0.9, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Compound Leaves' },
      { type: 'range', k: 'compoundOrder', lbl: 'Degree of Division (1 Pinnate, 2 Bipinnate)', min: 1, max: 2, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'pinnaePairs', lbl: 'Pinna Pairs / Lobes (Palmate: at Least 3)', min: 1, max: 60, step: 1, fmt: v => Math.round(v) },
      { type: 'check', k: 'pinnaTerminal', lbl: 'Terminal Leaflet (Imparipinnate)' },
      { type: 'range', k: 'subPinnaePairs', lbl: 'Pinnule Pairs (Bipinnate)', min: 1, max: 12, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'pinnaLengthFrac', lbl: 'Pinna Length (of Frond; left = auto)', min: 0, max: 0.5, step: 0.005, fmt: v => (v > 0 ? v.toFixed(3) : 'auto') },
      { type: 'range', k: 'interjectedLeafletRatio', lbl: 'Interjected Leaflets (of the Pinnae There; 0 none)', min: 0, max: 0.6, step: 0.01, fmt: v => (v > 0 ? v.toFixed(2) : 'none') },
      { type: 'range', k: 'pinnaAngleDeg', lbl: 'Pinna Angle to Rachis', min: 10, max: 90, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'pinnaApexSweepDeg', lbl: 'Pinna Sweep toward Apex', min: 0, max: 60, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'pinnaDroopDeg', lbl: 'Pinna Droop below Frond', min: -40, max: 70, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'rachisRadiusFrac', lbl: 'Rachis / Stipe Radius (of Frond)', min: 0.001, max: 0.02, step: 0.0005, fmt: v => v.toFixed(4) },
      { type: 'range', k: 'palmateSpreadDeg', lbl: 'Palmate Fan Half-Spread', min: 15, max: 175, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'head', lbl: 'Needles' },
      { type: 'range', k: 'needlesPerM', lbl: 'Needles per Metre of Shoot', min: 50, max: 3000, step: 10, fmt: v => String(Math.round(v)) },
      { type: 'range', k: 'needleAngleDeg', lbl: 'Needle Angle to Shoot', min: 10, max: 90, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'fascicleSize', lbl: 'Needles per Fascicle', min: 1, max: 5, step: 1, fmt: v => String(Math.round(v)) },
      { type: 'head', lbl: 'Areoles & Spines' },
      { type: 'range', k: 'spineCount', lbl: 'Radial Spines per Areole', min: 1, max: 24, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'spineSpreadDeg', lbl: 'Radial Spine Spread', min: 0, max: 90, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'centralSpineCount', lbl: 'Central Spines', min: 0, max: 8, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'centralSpineSpreadDeg', lbl: 'Central Spine Spread', min: 0, max: 60, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'centralSpineLength', lbl: 'Central Spine Length (x Radial)', min: 0.5, max: 4, step: 0.05, fmt: v => v.toFixed(2) + '×' },
      { type: 'range', k: 'spineLengthJitter', lbl: 'Spine Length Variation', min: 0, max: 1, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'spineWidth', lbl: 'Spine Base Width (of length)', min: 0.01, max: 0.2, step: 0.005, fmt: v => v.toFixed(3) },
      { type: 'range', k: 'areoleSize', lbl: 'Areole Felt Pad (of spine length)', min: 0, max: 0.5, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Pitcher (Ascidiate) Leaves' },
      { type: 'range', k: 'pitcherHood', lbl: 'Pitcher Hood (x Mouth Width)', min: 0, max: 2, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'pitcherWing', lbl: 'Pitcher Wing (x Tube Radius)', min: 0, max: 2, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'pitcherLip', lbl: 'Pitcher Lip Roll (x Mouth Radius)', min: 0, max: 0.4, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'pitcherMouthSlope', lbl: 'Pitcher Mouth Slope (x Mouth Width)', min: 0, max: 1.5, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Rosette & Head' },
      { type: 'range', k: 'rosetteHeading', lbl: 'Rosette Heading (Bulb)', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'headLeaves', lbl: 'Head Leaves (Fraction Closing into a Head)', min: 0, max: 0.9, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'headElongation', lbl: 'Head Elongation (Height / Width)', min: 0.5, max: 3, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'headWrapDeg', lbl: 'Head Leaf Wrap', min: 60, max: 176, step: 5, fmt: v => v + '°' },
      { type: 'range', k: 'headPeel', lbl: 'Head Outer Leaves Peel Open', min: 0, max: 1.5, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'headBlanch', lbl: 'Head Blanching (Pale Inner Leaves)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Vernation & Marcescence' },
      { type: 'range', k: 'circinateCoil', lbl: 'Circinate Vernation (Crozier Coil, Young Fronds)', min: 0, max: 14, step: 0.1, fmt: v => v.toFixed(1) },
      { type: 'range', k: 'furledLeaves', lbl: 'Furled Leaves (Convolute Vernation)', min: 0, max: 3, step: 1, fmt: v => v.toFixed(0) },
      { type: 'range', k: 'rosetteYoungFraction', lbl: 'Rosette: Emerging Leaves (Inner)', min: 0, max: 0.6, step: 0.01, fmt: v => Math.round(v * 100) + '%' },
      { type: 'range', k: 'rosetteDeadFraction', lbl: 'Rosette: Marcescent (Dead, Retained) Leaves', min: 0, max: 0.6, step: 0.01, fmt: v => Math.round(v * 100) + '%' },
      { type: 'range', k: 'deadLeafCollapse', lbl: 'Marcescent Leaf Collapse', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Variation' },
      { type: 'range', k: 'leafVariants', lbl: 'Leaf Variants (templates per leaf kind)', min: 1, max: 16, step: 1, fmt: v => String(Math.round(v)) },
      { type: 'range', k: 'leafOutlineJitter', lbl: 'Leaf Outline Jitter (between variants)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) }
    ]
  },
  {
    title: 'Inflorescence', items: [
      { type: 'head', lbl: 'Type & Position' },
      { type: 'select', k: 'inflorescenceType', lbl: 'Inflorescence Type', opts: [['none', 'None'], ['solitary', 'Solitary'], ['raceme', 'Raceme'], ['tiered_whorl', 'Tiered Whorl (Hands)'], ['panicle', 'Panicle (Cluster)'], ['umbel', 'Umbel'], ['capitulum', 'Capitulum'], ['strobilus', 'Strobilus (Cone)'], ['spike', 'Spike (Ear, Catkin)']] },
      { type: 'select', k: 'inflPos', lbl: 'Inflorescence Position', opts: [['terminal', 'Terminal'], ['axillary', 'Axillary (Forks)'], ['cauliflorous', 'Cauliflorous (Trunk)']] },
      { type: 'range', k: 'inflHeightBias', lbl: 'Borne Low .. High in Crown (null = First Found)', min: -1, max: 1, step: 0.05, fmt: v => v == null ? 'first found' : v.toFixed(2) },
      { type: 'range', k: 'inflHeightMin', lbl: 'Borne Only Above (Fraction of Crown)', min: 0, max: 0.95, step: 0.05, fmt: v => Math.round(v * 100) + '%' },
      { type: 'head', lbl: 'Peduncle & Scape' },
      { type: 'range', k: 'peduncleGrav', lbl: 'Peduncle Gravitropism at 1 g', min: -1, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'scapeCount', lbl: 'Scapes (null = Auto)', min: 1, max: 80, step: 1, fmt: v => v == null ? 'auto' : String(Math.round(v)) },
      { type: 'range', k: 'scapeHeightRatio', lbl: 'Scape Height (x Leaf Size; null = Auto)', min: 0.1, max: 5, step: 0.05, fmt: v => v == null ? 'auto' : v.toFixed(2) },
      { type: 'range', k: 'scapeRadius', lbl: 'Scape Radius (m)', min: 0.0005, max: 0.08, step: 0.0005, fmt: v => v.toFixed(4) },
      { type: 'head', lbl: 'Bracts & Terminal Organ' },
      { type: 'range', k: 'spatheWrap', lbl: 'Spathe Wrap', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'select', k: 'terminalOrgan', lbl: 'Terminal Organ', opts: [['none', 'None'], ['bract_bud', 'Bract Bud'], ['vegetative_crown', 'Vegetative Crown']] },
      { type: 'head', lbl: 'Tiers & Clusters' },
      { type: 'range', k: 'whorlTiers', lbl: 'Tiers along the Rachis', min: 1, max: 16, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'unitsPerTier', lbl: 'Flowers / Branches / Rays per Tier', min: 1, max: 20, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'panicleClusterSize', lbl: 'Flowers per Cluster (Branch or Spoke Tip)', min: 1, max: 40, step: 1, fmt: v => Math.round(v) },
      { type: 'head', lbl: 'Spike' },
      { type: 'range', k: 'spikeLength', lbl: 'Spike Length (m)', min: 0.005, max: 0.6, step: 0.005, fmt: v => v.toFixed(3) },
      { type: 'range', k: 'spikeRadius', lbl: 'Spike Radius (m)', min: 0.001, max: 0.06, step: 0.0005, fmt: v => v.toFixed(4) },
      { type: 'range', k: 'spikeFloretsPerM', lbl: 'Florets per Metre of Spike', min: 20, max: 3000, step: 10, fmt: v => Math.round(v) },
      { type: 'range', k: 'spikeTaper', lbl: 'Spike Taper (0 Cylinder .. 1 Point)', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'select', k: 'spikeFloret', lbl: 'Spike Floret', opts: [['scale', 'Scale (Catkin, Cattail)'], ['spikelet', 'Spikelet (Cereal Ear)'], ['flower', 'Flower (Lavender)']] },
      { type: 'range', k: 'spikeRows', lbl: 'Floret Ranks (null = Spiral)', min: 1, max: 12, step: 1, fmt: v => v == null ? 'spiral' : Math.round(v) },
      { type: 'range', k: 'spikeAwnLength', lbl: 'Awn Length (m)', min: 0, max: 0.25, step: 0.005, fmt: v => v.toFixed(3) },
      { type: 'head', lbl: 'Terminal Flowers' },
      { type: 'range', k: 'flowersPerApex', lbl: 'Flowers per Apex (Terminal)', min: 1, max: 24, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'apexFlowerProb', lbl: 'Apex Flowering Chance', min: 0, max: 1, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'apexFlowerTiltDeg', lbl: 'Lone Apex Flower Tilt (deg)', min: 0, max: 90, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'range', k: 'apexFlowerAngleDeg', lbl: 'Apex Flower Ring Angle', min: 0, max: 90, step: 1, fmt: v => Math.round(v) + '°' },
      { type: 'head', lbl: 'Capitulum' },
      { type: 'range', k: 'capitulumRadius', lbl: 'Capitulum Receptacle (Disc) Radius (m, null = from Leaves)', min: 0.005, max: 0.25, step: 0.001, fmt: v => v == null ? 'default' : v.toFixed(3) },
      { type: 'range', k: 'rayCount', lbl: 'Capitulum Ray Florets', min: 3, max: 60, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'rayWhorls', lbl: 'Ray Floret Series (Double Heads)', min: 1, max: 12, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'rayLengthRatio', lbl: 'Ray Length (x Disc Radius)', min: 0.2, max: 4, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'rayWidthRatio', lbl: 'Ray Floret Width', min: 0.2, max: 3, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'rayInnerCupDeg', lbl: 'Inner Ray Series Cup (deg)', min: 0, max: 170, step: 1, fmt: v => v.toFixed(0) }
    ]
  },
  {
    title: 'Flower', items: [
      { type: 'head', lbl: 'Perianth' },
      { type: 'select', k: 'floralSymmetry', lbl: 'Floral Symmetry', opts: [['actinomorphic', 'Actinomorphic (Radial)'], ['zygomorphic', 'Zygomorphic (Bilateral Lip)']] },
      { type: 'range', k: 'petalCount', lbl: 'Petal / Tepal Count', min: 3, max: 40, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'petalLength', lbl: 'Petal Length (m)', min: 0.003, max: 0.35, step: 0.001, fmt: v => v.toFixed(3) },
      { type: 'range', k: 'corollaWhorls', lbl: 'Corolla Whorls (Double)', min: 1, max: 4, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'petalApexShape', lbl: 'Petal Apex (Pointed↔Rounded)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'petalCurl', lbl: 'Petal Curl (Across)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'corollaCup', lbl: 'Corolla Cupping (Open↔Closed)', min: 0, max: 1.5, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'corollaFusion', lbl: 'Corolla Fusion (Free ↔ Sympetalous)', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'corollaTubeWidth', lbl: 'Corolla Tube Width', min: 0.2, max: 2, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'labellumScale', lbl: 'Labellum (Lip) Size (x Petal)', min: 0.3, max: 2, step: 0.02, fmt: v => v == null ? 'auto' : v.toFixed(2) },
      { type: 'head', lbl: 'Variation' },
      { type: 'range', k: 'flowerVariants', lbl: 'Flower Variants (templates)', min: 1, max: 16, step: 1, fmt: v => String(Math.round(v)) },
      { type: 'range', k: 'petalJitter', lbl: 'Petal Jitter (between variants)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) }
    ]
  },
  {
    title: 'Fruit', items: [
      { type: 'head', lbl: 'Structure & Fruit Set' },
      { type: 'select', k: 'fruitAggregation', lbl: 'Fruit Structure', opts: [['simple', 'Simple'], ['packed_drupelets', 'Aggregate of Drupelets']] },
      { type: 'range', k: 'subunitCount', lbl: 'Drupelets (Fruitlets)', min: 4, max: 200, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'fruitSet', lbl: 'Fruit Set (share of flowers)', min: 0, max: 1, step: 0.01, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Size & Shape' },
      { type: 'range', k: 'fruitScale', lbl: 'Fruit Radius (m)', min: 0.002, max: 0.32, step: 0.001, fmt: v => v.toFixed(3) },
      { type: 'range', k: 'fruitElongation', lbl: 'Fruit Elongation (L/W)', min: 0.45, max: 16, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'fruitPeak', lbl: 'Widest Point (Ovoid ↔ Obovoid)', min: 0.18, max: 0.82, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'fruitTaper', lbl: 'Fruit Distal Taper', min: 0, max: 0.95, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'fruitBluntness', lbl: 'Fruit End Bluntness', min: 0, max: 1, step: 0.05, fmt: v => v == null ? 'auto' : v.toFixed(2) },
      { type: 'range', k: 'fruitPolarIndent', lbl: 'Polar Cavities (Stalk Cavity & Apical Basin)', min: 0, max: 0.45, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'fruitFlatness', lbl: 'Fruit Flatness', min: 0, max: 0.8, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'fruitCurve', lbl: 'Fruit Curvature', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Ribs & Locules' },
      { type: 'range', k: 'fruitRibCount', lbl: 'Fruit Rib Count', min: 0, max: 16, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'fruitRibDepth', lbl: 'Fruit Rib Depth', min: 0, max: 0.45, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'fruitLoment', lbl: 'Torulose Bulges (Seed Locules, Loment)', min: 0, max: 0.35, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Weight & Carriage' },
      { type: 'range', k: 'fruitDensity', lbl: 'Fruit Density (kg/m³)', min: 50, max: 1200, step: 10, fmt: v => v.toFixed(0) },
      { type: 'range', k: 'fruitGrav', lbl: 'Fruit Carriage at 1 g (− Erect / + Pendent)', min: -1, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Variation' },
      { type: 'range', k: 'fruitVariants', lbl: 'Fruit Variants (templates)', min: 1, max: 16, step: 1, fmt: v => String(Math.round(v)) },
      { type: 'range', k: 'fruitAsymmetry', lbl: 'Fruit Asymmetry (between variants)', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) }
    ]
  },
  {
    title: 'Surfaces & Colours', items: [
      { type: 'head', lbl: 'Stem & Root' },
      { type: 'range', k: 'woodRoughness', lbl: 'Bark Roughness', min: 0, max: 1, step: 0.01, regen: liveMaterials, fmt: v => v.toFixed(2) },
      { type: 'colors', lbl: 'Bark & Dead Wood', k0: 'barkColor', k1: 'deadBarkColor' },
      { type: 'select', k: 'barkPattern', lbl: 'Bark Pattern', opts: [['smooth', 'Smooth'], ['furrowed', 'Furrowed (Oak, Ash)'], ['plated', 'Plated (Pine)'], ['scaly', 'Scaly (Spruce, Apple)'], ['peeling_papery', 'Peeling, Papery (Birch)'], ['exfoliating_patches', 'Exfoliating Patches (Plane)'], ['fibrous', 'Fibrous (Redwood, Juniper)'], ['lenticellate', 'Lenticellate (Cherry)'], ['ring_scarred', 'Ring-Scarred (Palm, Bamboo)'], ['leaf_bases', 'Leaf Bases (Date Palm, Cycad)']] },
      { type: 'range', k: 'barkPatternScale', lbl: 'Bark Pattern Size (m)', min: 0.002, max: 0.5, step: 0.002, regen: liveMaterials, fmt: v => v.toFixed(3) },
      { type: 'range', k: 'barkRelief', lbl: 'Bark Relief', min: 0, max: 1, step: 0.01, regen: liveMaterials, fmt: v => v.toFixed(2) },
      { type: 'colors', lbl: 'Bark Pattern Second Colour', k0: 'barkSecondaryColor' },
      { type: 'colors', lbl: 'Green Stem & Velamen Roots / Tuber Stolons', k0: 'stemGreenColor', k1: 'velamenColor' },
      { type: 'colors', lbl: 'Armature (Stipular Spines & Prickles)', k0: 'armatureColor' },
      { type: 'colors', lbl: 'Stolons (Runners) & Tuber Skin', k0: 'stolonColor', k1: 'tuberColor' },
      { type: 'head', lbl: 'Leaf Surface' },
      { type: 'range', k: 'leafRoughness', lbl: 'Leaf Roughness', min: 0, max: 1, step: 0.01, regen: liveMaterials, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'leafCuticleGloss', lbl: 'Leaf Cuticle Gloss', min: 0, max: 1, step: 0.01, regen: liveMaterials, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'leafGlaucousness', lbl: 'Leaf Glaucousness (Wax Bloom)', min: 0, max: 1, step: 0.01, regen: liveMaterials, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'leafPubescence', lbl: 'Leaf Pubescence (Hairs)', min: 0, max: 1, step: 0.01, regen: liveMaterials, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'leafTranslucency', lbl: 'Leaf Translucency', min: 0, max: 1, step: 0.01, regen: liveMaterials, fmt: v => v.toFixed(2) },
      { type: 'colors', lbl: 'Leaf Subsurface Tint', k0: 'leafSubsurfaceColor' },
      { type: 'check', k: 'leafTwoSided', lbl: 'Leaves Two-Sided (Sheets)' },
      { type: 'range', k: 'normalBias', lbl: 'Canopy Normal Up-Bias', min: 0, max: 1, step: 0.05, fmt: v => v.toFixed(2) },
      { type: 'head', lbl: 'Leaf Colours' },
      { type: 'colors', lbl: 'Leaf Spring & Summer', k0: 'leafSpringColor', k1: 'leafSummerColor' },
      { type: 'colors', lbl: 'Leaf Autumn & Variegation', k0: 'leafAutumnColor', k1: 'variegationColor' },
      { type: 'range', k: 'variegation', lbl: 'Margin Variegation', min: 0, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'colors', lbl: 'Leaf Underside (Abaxial)', k0: 'abaxialColor' },
      { type: 'colors', lbl: 'Leaf Sheath & Stipe / Rachis', k0: 'sheathColor', k1: 'stipeColor' },
      { type: 'colors', lbl: 'Dead (Marcescent) Leaves', k0: 'senescentColor' },
      { type: 'colors', lbl: 'Radial Spines', k0: 'spineColor' },
      { type: 'colors', lbl: 'Central Spines & Areole Felt', k0: 'centralSpineColor', k1: 'areoleColor' },
      { type: 'head', lbl: 'Flower & Fruit Surface' },
      { type: 'range', k: 'reproRoughness', lbl: 'Flower & Fruit Roughness', min: 0, max: 1, step: 0.01, regen: liveMaterials, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'reproCuticleGloss', lbl: 'Fruit & Petal Cuticle Gloss', min: 0, max: 1, step: 0.01, regen: liveMaterials, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'reproBloom', lbl: 'Fruit Bloom (Wax)', min: 0, max: 1, step: 0.01, regen: liveMaterials, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'reproTranslucency', lbl: 'Flower & Fruit Translucency', min: 0, max: 1, step: 0.01, regen: liveMaterials, fmt: v => v.toFixed(2) },
      { type: 'colors', lbl: 'Flower & Fruit Subsurface Tint', k0: 'reproSubsurfaceColor' },
      { type: 'head', lbl: 'Inflorescence & Flower Colours' },
      { type: 'colors', lbl: 'Peduncle & Pedicels', k0: 'stalkColor' },
      { type: 'colors', lbl: 'Bracts & Petals', k0: 'bractColor', k1: 'petalColor' },
      { type: 'colors', lbl: 'Androecium & Gynoecium (Centre) & Calyx', k0: 'floralCenterColor', k1: 'calyxColor' },
      { type: 'colors', lbl: 'Ray Florets & Disc', k0: 'rayColor', k1: 'discColor' },
      { type: 'colors', lbl: 'Spikelets & Ripe Spikelets', k0: 'spikeletColor', k1: 'spikeletRipeColor' },
      { type: 'head', lbl: 'Fruit Colours' },
      { type: 'colors', lbl: 'Unripe & Ripe Fruit', k0: 'fruitImmatureColor', k1: 'fruitMatureColor' }
    ]
  },
  {
    title: 'Instancing & Limits (Engine)', items: [
      { type: 'range', k: 'maxBranches', lbl: 'Max Axes (Safety Cap)', min: 20, max: 40000, step: 10, log: true, fmt: v => Math.round(v) },
      { type: 'range', k: 'clusterSizeRatio', lbl: 'Twig Clusters: Max Size (of the Main Axis; 0 = Off)', min: 0, max: 0.5, step: 0.005, fmt: v => v > 0 ? v.toFixed(3) : 'off' },
      { type: 'range', k: 'clusterTemplates', lbl: 'Twig Clusters: Templates', min: 4, max: 64, step: 1, fmt: v => Math.round(v) },
      { type: 'range', k: 'clusterAgeStep', lbl: 'Twig Clusters: Age Step', min: 0.02, max: 1, step: 0.02, fmt: v => v.toFixed(2) },
      { type: 'range', k: 'needleSegmentLength', lbl: 'Needled Segment (Instance) Length', min: 0.01, max: 0.2, step: 0.005, fmt: v => v.toFixed(3) + ' m' }
    ]
  },
  {
    title: 'Per-Order Overrides & Preset JSON', items: [
      { type: 'json', k: 'perOrder', lbl: 'Orders 1, 2, …: [ {order 1}, {order 2}, … ] — each entry sets values for that order and the orders above it, e.g. [{"phyllotaxis": "Distichous", "tropism": {"gravitropism": 0}}]', rows: 6 },
      { type: 'json', k: null, lbl: 'Preset (the parameter structs, values that differ from the defaults): edit and Apply, or paste one', rows: 10 }
    ]
  },
  {
    title: 'Engine Inspection & Debug', items: [
      { type: 'select', k: 'debugMode', lbl: 'Shading Mode', regen: false, num: true, opts: [['0', 'Lit Botanical Shading'], ['1', 'World Normals'], ['2', 'Wind Weight Heatmap'], ['3', 'Canopy Light / Voxel AO'], ['4', 'Branch Hierarchy Order']] },
      { type: 'check', k: 'showCollider', lbl: 'Show Collider Proxy' },
      { type: 'check', k: 'showLightDirection', lbl: 'Show Light Direction' }
    ]
  }
];

// When a control applies to the plant (APPLIES[key]: [test, why not]); one that doesn't
// is greyed out and disabled, its reason on hover. anyOrder(s, key, f): some order's
// value (the preset's, or a perOrder override from some order on) passes f.
const anyOrder = (s, key, f) => f(s[key]) || (s.perOrder || []).some(o => o && o[key] !== undefined && f(o[key]));
const lcIs = (...v) => (s) => anyOrder(s, 'leafComplexity', x => v.includes(x));
const pos = (key, t = 0) => (s) => anyOrder(s, key, x => x > t);
const isSet = (key, ...v) => (s) => v.includes(s[key]);
const both = (a, b) => (s) => a(s) && b(s);
const flowers = (s) => s.inflorescenceType !== 'none';
const blades = lcIs('simple', 'pinnate', 'palmate');
// (here, among the rules, which use it: tools/AppliesCheck.js runs this part alone)
function foliageInstanced(s) {
  const n = Math.max(1, Math.round(s.orders));
  for (let k = 0; k <= n; k++) {
    const c = orderSettings(s, k);
    if (c.bearsLeaves === false || c.leafComplexity === 'needle') continue;
    // (as the core's canInstanceLeaf: simple flat leaves, and compound ones, pinnate or palmate)
    const lc = c.leafComplexity;
    if (lc === 'spine_cluster') continue;
    if (!(lc === 'simple' ? c.petioleInsertion <= 0.32 : lc === 'pinnate' || lc === 'palmate') || (c.laminaClosure || 0) > 0.12 || (c.laminaThickness || 0) > 0.002) return false;
  }
  return true;
}
const APPLIES = {};
const rule = (keys, test, why) => { for (const k of keys.split(' ')) APPLIES[k] = [test, why]; };
rule('buoyancy fluidCurrent', (s) => s.waterLevel > 0.02, 'No water (Water Surface Y is 0)');
rule('supportHeight supportOffset supportSpan supportWireSpacing supportWireStart supportRadius', (s) => s.supportMode !== 'none', 'No support');
rule('supportWireSpacing', isSet('supportMode', 'trellis', 'mesh', 'pergola'), 'Only for a trellis, mesh fence or pergola');
rule('supportWireStart', isSet('supportMode', 'trellis', 'mesh'), 'Only for a trellis or mesh fence');
rule('forkCount forkContinuesAxis', (s) => anyOrder(s, 'habit', x => x !== 'monopodial'), 'Monopodial axes do not fork');
rule('distichousPlane', (s) => anyOrder(s, 'phyllo', x => x === 'distichous'), 'Only for distichous phyllotaxis');
rule('whorlCount whorlTwist', (s) => anyOrder(s, 'phyllo', x => x === 'whorled'), 'Only for whorled phyllotaxis');
rule('cladodeWidth cladodeThickness cladodeProfile', isSet('crossSectionMode', 'cladode_flat'), 'Only for flat (cladode) stems');
rule('ribCount ribDepth', isSet('crossSectionMode', 'ribbed'), 'Only for ribbed stems');
rule('caudexPeak', pos('caudexSwelling', 0.01), 'No caudex swelling');
rule('buttressReach', pos('buttressCount'), 'No buttresses');
rule('burlSize', pos('burlDensity'), 'No burls');
const inSoil = isSet('rootMedium', 'soil');
rule('groundSlope groundAspect', inSoil, 'The roots are not in soil (Root Medium)');
rule('vigorInSoil', inSoil, 'The roots are not in soil (Root Medium)');
rule('soilMoisture soilDepth soilFertility soilPH', inSoil, 'The roots are not in soil (Root Medium)');
rule('vigorInWaterCulture', isSet('rootMedium', 'water_culture'), 'The roots are not in water culture (Root Medium)');
rule('vigorInMist', isSet('rootMedium', 'mist'), 'The roots are not in mist (Root Medium)');
rule('vigorBareRooted', isSet('rootMedium', 'none'), 'The roots have a medium (Root Medium)');
rule('lateralRootLength', (s) => s.lateralRootCount !== 0, 'No lateral roots');
rule('lateralRootDipDeg', (s) => s.lateralRootCount !== 0 && inSoil(s), 'No lateral roots in soil: out of it they hang');
rule('tuberCount tuberStolonLength tuberLength tuberElongation tuberInitiation', (s) => s.subterranean === 'stolon_tubers' && s.meristemLayout === 'branching_axes',
  'Only for stolons with tubers (Storage Organ) on a plant of branching axes');
rule('tuberDepth', (s) => s.subterranean === 'stolon_tubers' && s.meristemLayout === 'branching_axes' && inSoil(s),
  'Only for stolons with tubers (Storage Organ) on a plant of branching axes, in soil');
rule('aerialRootSpread', pos('aerialRootDensity', 0.02), 'No aerial roots');
rule('needlesPerM needleAngleDeg fascicleSize needleSegmentLength', lcIs('needle'), 'Only for needle foliage');
rule('pinnaePairs', lcIs('pinnate', 'palmate'), 'Only for compound (pinnate or palmate) leaves');
rule('compoundOrder pinnaTerminal pinnaLengthFrac pinnaAngleDeg pinnaApexSweepDeg pinnaDroopDeg rachisRadiusFrac subPinnaePairs', lcIs('pinnate'), 'Only for pinnate leaves');
rule('interjectedLeafletRatio', (s) => lcIs('pinnate')(s) && s.meristemLayout === 'branching_axes' && anyOrder(s, 'compoundOrder', x => Math.round(x || 1) < 2),
  'Only for once-pinnate leaves on branching axes');
rule('palmateSpreadDeg', lcIs('palmate'), 'Only for palmate leaves');
rule('spineCount spineSpreadDeg centralSpineCount centralSpineSpreadDeg centralSpineLength spineLengthJitter spineWidth areoleSize', lcIs('spine_cluster'), 'Only for spine clusters');
rule('stipularSpineAngleDeg', (s) => s.stipularSpineLength > 0, 'No stipular spines');
rule('prickleLength prickleAngleDeg', (s) => s.prickleDensity > 0, 'No prickles');
rule('laminaAspect laminaPeak laminaThickness laminaClosure petioleRatio petioleThickness petioleInsertion marginSerration laminaHoles marginLobes'
  + ' bladeArch bladeVFold laminaCamber marginRuffle laminaApexShape laminaBaseShape laminaTears laminaBendDeg', blades, 'No leaf blades (needles or spines)');
rule('laminaAspect', (s) => blades(s) || lcIs('needle')(s), 'No leaf blades or needles (spines)');   // (a needle's width)
rule('laminaHolePosition laminaHoleSize', both(blades, pos('laminaHoles')), 'No fenestrations');
rule('marginLobeDepth', both(blades, pos('marginLobes')), 'No margin lobes');
rule('marginRuffleCycles', both(blades, pos('marginRuffle')), 'No margin undulation');
rule('marginTeeth', both(blades, pos('marginSerration', 0.01)), 'No serration');
rule('laminaTearDepth laminaTearDroop laminaTearGap', both(blades, pos('laminaTears')), 'No leaf tears');
rule('midribRadius', blades, 'No leaf blades (needles or spines)');
rule('stolonLength stolonEmergence stolonInterval stolonRadius', (s) => s.stolonCount > 0, 'No stolons');
rule('stolonCount', (s) => s.meristemLayout === 'basal_rosette', 'Only for a basal rosette');
rule('scapeHeightRatio scapeRadius scapeCount', (s) => s.meristemLayout === 'basal_rosette' || s.meristemLayout === 'caespitose_tussock', 'Only for a ground rosette');
rule('furledLeaves deadLeafCollapse suckerCount suckerEmergence suckerInterval suckerSpacing suckerLeanDeg', (s) => s.meristemLayout === 'apical_rosette', 'Only for an apical rosette (a crown on a trunk)');
rule('tendrilLength tendrilCoils', pos('tendrilProb'), 'No tendrils');
rule('pitcherHood pitcherWing pitcherLip pitcherMouthSlope', both(blades, pos('laminaClosure', 0.12)), 'Only for closed (pitcher) leaves');
rule('headElongation headWrapDeg headPeel headBlanch', pos('headLeaves'), 'No head (Head Leaves is 0)');
rule('complementSpreadDeg', (s) => anyOrder(s, 'branchComplement', x => Math.round(x) > 1), 'One shoot per breaking bud');
rule('stemCount', (s) => s.meristemLayout === 'branching_axes', 'Only for branching axes: a rosette or tussock is one crown');
rule('stemRowLength', (s) => s.meristemLayout === 'branching_axes' && Math.round(s.stemCount) > 1, 'One stem');
rule('shortShootLeaves shortShootLengthFrac shortShootAngleDeg shortShootLeafAngleDeg', pos('shortShootFraction'), 'No short shoots');
rule('inflHeightBias inflHeightMin floralSymmetry corollaTubeWidth labellumScale petalCount petalLength corollaWhorls petalApexShape petalCurl corollaFusion corollaCup spatheWrap'
  + ' terminalOrgan peduncleGrav whorlTiers unitsPerTier panicleClusterSize phenologySpread bloomTime floweringTime ripeTime fruitFallTime flowersPerApex apexFlowerTiltDeg apexFlowerAngleDeg apexFlowerProb rayCount rayWhorls rayWidthRatio rayInnerCupDeg capitulumRadius rayLengthRatio'
  + ' subunitCount fruitAggregation fruitScale fruitElongation fruitDensity fruitSet fruitPeak fruitTaper fruitBluntness fruitPolarIndent fruitRibCount fruitRibDepth fruitFlatness fruitLoment fruitGrav fruitCurve reproRoughness reproTranslucency',
  flowers, 'No flowers (Inflorescence Type is None)');
rule('rayCount rayWhorls rayWidthRatio rayInnerCupDeg capitulumRadius rayLengthRatio', both(flowers, isSet('inflorescenceType', 'capitulum')), 'Only for a capitulum (flower head)');
rule('spikeLength spikeRadius spikeFloretsPerM spikeTaper spikeFloret spikeRows', both(flowers, isSet('inflorescenceType', 'spike')), 'Only for a spike');
rule('barkPatternScale barkRelief barkSecondaryColor', (s) => s.barkPattern !== 'smooth', 'Only with a bark pattern');
rule('spikeAwnLength', both(flowers, both(isSet('inflorescenceType', 'spike'), isSet('spikeFloret', 'spikelet'))), 'Only for a spike of spikelets');
rule('panicleClusterSize', both(flowers, isSet('inflorescenceType', 'panicle', 'umbel')), 'Only for a panicle or umbel');
rule('whorlTiers', both(flowers, isSet('inflorescenceType', 'tiered_whorl', 'panicle', 'raceme')), 'Only for a tiered whorl, panicle or raceme');
rule('unitsPerTier', both(flowers, isSet('inflorescenceType', 'tiered_whorl', 'panicle', 'umbel')), 'Only for a tiered whorl, panicle or umbel');
rule('flowersPerApex apexFlowerProb', both(flowers, isSet('inflPos', 'terminal')), 'Only for terminal flowers');
rule('apexFlowerTiltDeg', both(flowers, (s) => s.inflPos === 'terminal' && Math.round(s.flowersPerApex) <= 1), 'Only for one terminal flower per apex');
rule('apexFlowerAngleDeg', both(flowers, (s) => s.inflPos === 'terminal' && Math.round(s.flowersPerApex) > 1), 'Only for several flowers per apex');
rule('labellumScale', both(flowers, isSet('floralSymmetry', 'zygomorphic')), 'Only for zygomorphic flowers');
rule('fruitRibDepth', both(flowers, pos('fruitRibCount')), 'No fruit ribs');
// organ variants are templates of instances
const reproInst = flowers;
rule('flowerVariants fruitVariants', reproInst, 'No flowers (Inflorescence Type is None)');
rule('petalJitter', both(reproInst, (s) => Math.round(s.flowerVariants) > 1), 'Only with more than one flower variant');
rule('fruitAsymmetry', both(reproInst, (s) => Math.round(s.fruitVariants) > 1), 'Only with more than one fruit variant');
rule('leafVariants', (s) => blades(s) || lcIs('spine_cluster')(s), 'No leaf templates (needles)');
rule('leafOutlineJitter', both(blades, pos('leafVariants', 1)), 'Only with more than one leaf variant');
const grav = (s) => s.gravity > 0;
rule('gravTrop gravTropOnset sag laminaSag leafDroopDeg', grav, 'No gravity (0 g): phototropism and autotropism steer growth');
rule('gravSenseHalfG', grav, 'No gravity (0 g)');
rule('gravimorphFloorG', pos('gravimorphism'), 'Gravimorphism is off');
rule('clusterSizeRatio clusterTemplates clusterAgeStep', (s) => !(s.playbackGrowth === true && s.meristemLayout === 'branching_axes' && foliageInstanced(s)), 'Off while Time plays one plant back (the checkbox under Ontogenetic Age): every twig plays back on its own');
rule('playbackGrowth', playable, 'Only for rosettes and for branching plants whose foliage is all instances (flat simple or compound leaves, needles, spines): the others rebuild at each age');
rule('peduncleGrav fruitGrav', both(flowers, grav), 'No gravity (0 g), or no flowers');
const uiApplies = [];
function refreshApplies() { uiApplies.forEach(fn => fn()); }
const uiBindings = [];
// the controls Time moves (Time, Age, Season): refreshed alone while it plays or is
// dragged (every control's refresh, the preset JSON's included, would stall the frame)
const TIME_KEYS = new Set(['timeYears', 'ontogenyAge', 'season']), timeBindings = [];
function syncTimeUI() { timeBindings.forEach(fn => fn()); }
const LOG_SLIDER_STEPS = 400;   // thumb positions of a log control ({ log: true }: Max Axes)
function buildDrawer() {
  const body = document.getElementById('drawer-body');

  const pSec = document.createElement('section'); pSec.className = 'section';
  const presetButton = ([id, n]) => `<button class="btn${id === activePreset ? ' active' : ''}" data-preset="${id}" type="button">${n}</button>`;
  pSec.innerHTML = `<div class="section-title">Parameter Presets (Data Only)</div>
    <input type="search" class="preset-filter" id="preset-filter" placeholder="Find among ${PRESET_LIST.length} plants" autocomplete="off" />
    ${PRESET_GROUPS.map(([title, list]) => `<details class="preset-group"${list.some(([id]) => id === activePreset) ? ' open' : ''}>
      <summary>${title} <span class="preset-count">${list.length}</span></summary><div class="grid-3">${list.map(presetButton).join('')}</div></details>`).join('')}
    <div class="ctrl"><div class="ctrl-head"><span>Seed</span><div class="row"><span class="ctrl-val" id="v-seed"></span><button class="btn btn-sm" id="reseed" type="button">Random</button></div></div>
    <input type="range" id="i-seed" min="1" max="99999" step="1" /></div>`;
  body.appendChild(pSec);

  pSec.querySelectorAll('[data-preset]').forEach(btn => btn.addEventListener('click', () => {
    activePreset = btn.dataset.preset;
    Object.assign(state, DEFAULTS, PRESETS[activePreset]);
    cam.dist = state.camDist; cam.targetY = state.camTargetY; cam.panX = cam.panZ = 0;
    cam.yaw = state.supportMode === 'wall' ? -Math.abs(cam.yaw) : Math.abs(cam.yaw);   // a wall's face is towards -x
    pSec.querySelectorAll('[data-preset]').forEach(b => b.classList.toggle('active', b === btn));
    timeFromState(); syncUI(); regenerate();
  }));

  // typing filters across every group (a group with no match hides; the others open);
  // cleared, the groups go back to how they were left
  const filterIn = pSec.querySelector('#preset-filter'), groupEls = [...pSec.querySelectorAll('.preset-group')];
  let openBefore = null;
  filterIn.addEventListener('input', () => {
    const query = filterIn.value.trim().toLowerCase();
    if (query && !openBefore) openBefore = groupEls.map(group => group.open);
    groupEls.forEach((group, index) => {
      let shown = 0;
      group.querySelectorAll('[data-preset]').forEach(btn => {
        const match = !query || btn.textContent.toLowerCase().includes(query) || btn.dataset.preset.includes(query);
        btn.hidden = !match;
        if (match) shown++;
      });
      group.hidden = shown === 0;
      group.open = query ? shown > 0 : openBefore ? openBefore[index] : group.open;
    });
    if (!query) openBefore = null;
  });

  const seedIn = pSec.querySelector('#i-seed'), seedVal = pSec.querySelector('#v-seed');
  seedIn.addEventListener('input', () => { state.seed = +seedIn.value; seedVal.textContent = state.seed; regenerateLive(); });
  seedIn.addEventListener('change', regenerateIfPending);
  pSec.querySelector('#reseed').addEventListener('click', () => { state.seed = Math.floor(Math.random() * 99998) + 1; syncUI(); regenerate(); });
  uiBindings.push(() => { seedIn.value = state.seed; seedVal.textContent = state.seed; });

  for (const sec of SECTIONS) {
    const el = document.createElement('section'); el.className = 'section';
    el.innerHTML = `<div class="section-title">${sec.title}</div>`;
    let gravityButtons = null;   // (they go under the section's first sub-heading, Gravity)
    if (sec.gravButtons) {
      const gRow = document.createElement('div'); gRow.className = 'grid-4';
      [['9.81', '1g'], ['3.72', 'Mars'], ['1.62', 'Moon'], ['0', '0g']].forEach(([gv, gl]) => {
        const b = document.createElement('button'); b.className = 'btn btn-sm'; b.type = 'button'; b.textContent = gl; b.dataset.g = gv;
        b.addEventListener('click', () => { state.gravity = +gv; syncUI(); regenerate(); });
        gRow.appendChild(b);
      });
      gravityButtons = gRow;
      uiBindings.push(() => gRow.querySelectorAll('button').forEach(b => b.classList.toggle('active', Math.abs(state.gravity - +b.dataset.g) < 0.08)));
    }

    for (const it of sec.items) {
      const row = document.createElement('div'); row.className = 'ctrl';
      if (it.type === 'head') {
        row.className = 'subhead'; row.textContent = it.lbl; el.appendChild(row);
        if (gravityButtons) { el.appendChild(gravityButtons); gravityButtons = null; }
        continue;
      }
      if (it.type === 'range') {
        // a log control's thumb runs 0 .. LOG_SLIDER_STEPS, even in the logarithm of its value (min, max and step stay the value's)
        const thumbOf = (v) => it.log ? LOG_SLIDER_STEPS * Math.log(Math.max(v, it.min) / it.min) / Math.log(it.max / it.min) : v;
        const valueAt = (thumb) => it.log ? Math.round(it.min * (it.max / it.min) ** (thumb / LOG_SLIDER_STEPS) / it.step) * it.step : thumb;
        row.innerHTML = `<div class="ctrl-head"><span>${it.lbl}</span><div class="row"><span class="ctrl-val"></span>${it.playBtn ? '<button class="btn btn-sm" id="play-age" type="button">Play</button>' : ''}</div></div>
          <input type="range" min="${thumbOf(it.min)}" max="${thumbOf(it.max)}" step="${it.log ? 1 : it.step}" />`;
        const inp = row.querySelector('input'), val = row.querySelector('.ctrl-val');
        inp.addEventListener('input', () => {
          if (it.set) { it.set(valueAt(+inp.value)); syncTimeUI(); } else state[it.k] = valueAt(+inp.value);
          val.textContent = it.fmt(it.get ? it.get() : state[it.k]);
          if (it.k === 'gravity') updateGravBadge();
          if (it.k === 'ontogenyAge' || it.k === 'season') { timeFromState(); syncTimeUI(); }
          if (it.k === 'yearsToMaturity') { timeFromState(); syncUI(); }
          if (typeof it.regen === 'function' ? it.regen() : it.regen !== false) regenerateLive();
        });
        inp.addEventListener('change', () => { if (TIME_KEYS.has(it.k)) syncUI(); regenerateIfPending(); });   // (a live-only drag rebuilds on release)
        if (it.playBtn) {
          const pb = row.querySelector('#play-age');
          pb.addEventListener('click', () => {
            ontogenyPlaying = !ontogenyPlaying;
            if (ontogenyPlaying && timeYears >= timeMax() - 0.01) setTime(0);
            pb.textContent = ontogenyPlaying ? 'Pause' : 'Play';
        if (!ontogenyPlaying) syncUI();
          });
        }
        const bind = () => {
          if (it.maxFn) inp.max = String(it.maxFn());
          const v = it.get ? it.get() : state[it.k];
          inp.value = thumbOf(v); val.textContent = it.fmt(v);
        };
        uiBindings.push(bind);
        if (TIME_KEYS.has(it.k)) timeBindings.push(bind);
      } else if (it.type === 'select') {
        row.innerHTML = `<div class="ctrl-head"><span>${it.lbl}</span></div><select>${it.opts.map(([v, t]) => `<option value="${v}">${t}</option>`).join('')}</select>`;
        const sel = row.querySelector('select');
        sel.addEventListener('change', () => { state[it.k] = it.num ? +sel.value : sel.value; if (it.regen !== false) regenerate(); });
        uiBindings.push(() => { sel.value = String(state[it.k]); });
      } else if (it.type === 'colors') {
        row.innerHTML = `<div class="ctrl-head"><span>${it.lbl}</span><div class="row"><input type="color" class="c0" />${it.k1 ? '<input type="color" class="c1" />' : ''}</div></div>`;
        // (one colour or a pair)
        const pairs = [[row.querySelector('.c0'), it.k0], [row.querySelector('.c1'), it.k1]].filter(q => q[1]);
        for (const [c, k] of pairs) {
          c.addEventListener('input', () => { state[k] = c.value; regenerateLive(); });
          c.addEventListener('change', regenerateIfPending);
        }
        uiBindings.push(() => { for (const [c, k] of pairs) c.value = state[k] || '#808080'; });   // (null: the core's own)
      } else if (it.type === 'check') {
        row.innerHTML = `<label class="check-row"><span>${it.lbl}</span><input type="checkbox" /></label>`;
        const cb = row.querySelector('input');
        cb.addEventListener('change', () => { state[it.k] = cb.checked; regenerate(); });
        uiBindings.push(() => { cb.checked = !!state[it.k]; });
      } else if (it.type === 'json') {
        // it.k 'perOrder': orders[1…] of the structs (state.perOrder); null: the whole preset
        // as parameter structs (the values that differ from the defaults)
        row.innerHTML = `<div class="ctrl-head"><span style="color:var(--muted)">${it.lbl}</span></div>
          <textarea class="json-edit" rows="${it.rows || 6}" spellcheck="false"></textarea>
          <div class="row" style="margin-top:4px"><button class="btn btn-sm" type="button">Apply</button><span class="json-msg" style="font-size:11px;color:var(--muted)"></span></div>`;
        const ta = row.querySelector('textarea'), msg = row.querySelector('.json-msg');
        row.querySelector('button').addEventListener('click', () => {
          try {
            const v = JSON.parse(ta.value || (it.k ? 'null' : '{}'));
            if (it.k) {
              if (v != null && !Array.isArray(v)) throw new Error('expected an array');
              // order 0's values stay with the controls; these are orders 1, 2, …
              const po = v == null ? [] : (paramsToFlat({ orders: [null, ...v] }).perOrder || []);
              state.perOrder = [(state.perOrder || [])[0] || null, ...po.slice(1)];
              if (!state.perOrder[0] && state.perOrder.length === 1) state.perOrder = [];
            } else {
              if (typeof v !== 'object' || Array.isArray(v) || v == null) throw new Error('expected an object');
              const flat = paramsToFlat(v);   // throws on an unknown field or value
              const keep = { camDist: state.camDist, camTargetY: state.camTargetY, debugMode: state.debugMode, showCollider: state.showCollider, showLightDirection: state.showLightDirection };
              Object.assign(state, DEFAULTS, keep, flat);
              if (flat.camDist != null) cam.dist = flat.camDist;
              if (flat.camTargetY != null) cam.targetY = flat.camTargetY;
            }
            msg.textContent = 'applied'; msg.style.color = 'var(--green)';
            timeFromState(); syncUI(); regenerate();
          } catch (err) { msg.textContent = err.message; msg.style.color = '#f87171'; }
        });
        uiBindings.push(() => {
          if (document.activeElement === ta) return;
          ta.value = it.k ? JSON.stringify((presetParams().orders || []).slice(1), null, 0) : JSON.stringify(presetParams(), null, 1);
        });
      }
      const ap = APPLIES[it.k];
      if (ap) uiApplies.push(() => {
        const why = ap[0](state) ? '' : ap[1];
        row.classList.toggle('na', !!why); row.title = why;
        row.querySelectorAll('input, select').forEach(x => { x.disabled = !!why; });
      });
      el.appendChild(row);
    }
    body.appendChild(el);
  }
}

function updateGravBadge() {
  const g = state.gravity, dot = document.getElementById('grav-dot'), lbl = document.getElementById('grav-label');
  dot.className = 'dot' + (g < 0.05 ? ' zero-g' : (g < 6 ? ' low-g' : ''));
  lbl.textContent = g < 0.05 ? 'Microgravity (0.00 m/s² — 0g)' : `Gravity (${g.toFixed(2)} m/s² — ${(g / 9.81).toFixed(2)}g)`;
}

// the keys that differ from DEFAULTS, viewer keys left out
const VIEW_KEYS = new Set(['camDist', 'camTargetY', 'debugMode', 'showCollider', 'showLightDirection', 'playbackGrowth']);
function presetDiff() {
  const out = {};
  for (const k of Object.keys(state)) {
    if (VIEW_KEYS.has(k)) continue;
    if (JSON.stringify(state[k]) !== JSON.stringify(DEFAULTS[k])) out[k] = state[k];
  }
  return out;
}
// as parameter structs (what the worker is sent; Copy preset JSON)
function presetParams() {
  const p = flatToParams(presetDiff());
  delete p.view;
  return p;
}
function syncUI() { uiBindings.forEach(fn => fn()); updateGravBadge(); refreshApplies(); }

function showToast(msg) {
  const t = document.getElementById('toast');
  t.textContent = msg; t.classList.add('show');
  setTimeout(() => t.classList.remove('show'), 1800);
}
function showError(msg) {
  const b = document.getElementById('error-banner');
  b.style.display = 'flex'; b.textContent = msg;
}

function initCamera(canvas) {
  const PAN_LIMIT = 30;
  let dragging = false, panning = false, lx = 0, ly = 0, pinchD = 0, pinchX = 0, pinchY = 0;
  const touches = new Set();
  // moves the orbit's centre in the screen's plane, so what is under the pointer stays under it
  const pan = (dx, dy) => {
    const perPixel = 2 * cam.dist * Math.tan(VIEW_FOV / 2) / Math.max(1, canvas.clientHeight);
    const cy = Math.cos(cam.yaw), sy = Math.sin(cam.yaw), cp = Math.cos(cam.pitch), sp = Math.sin(cam.pitch);
    cam.panX = clamp(cam.panX + (-cy * dx - sp * sy * dy) * perPixel, -PAN_LIMIT, PAN_LIMIT);
    cam.targetY = clamp(cam.targetY + cp * dy * perPixel, -PAN_LIMIT, PAN_LIMIT);
    cam.panZ = clamp(cam.panZ + (sy * dx - sp * cy * dy) * perPixel, -PAN_LIMIT, PAN_LIMIT);
  };
  // drag: orbit; right or middle button, or Shift: pan; two fingers: pan and pinch
  canvas.addEventListener('pointerdown', (e) => {
    if (e.pointerType === 'touch') touches.add(e.pointerId);
    dragging = true; panning = e.button === 1 || e.button === 2 || e.shiftKey;
    lx = e.clientX; ly = e.clientY; canvas.setPointerCapture(e.pointerId);
  });
  canvas.addEventListener('pointermove', (e) => {
    if (!dragging || touches.size > 1) return;
    if (panning) pan(e.clientX - lx, e.clientY - ly);
    else {
      cam.yaw -= (e.clientX - lx) * 0.007;
      cam.pitch = clamp(cam.pitch + (e.clientY - ly) * 0.006, -0.25, 1.45);
    }
    lx = e.clientX; ly = e.clientY;
  });
  const release = (e) => { touches.delete(e.pointerId); dragging = touches.size > 0; };
  canvas.addEventListener('pointerup', release);
  canvas.addEventListener('pointercancel', release);
  canvas.addEventListener('contextmenu', (e) => e.preventDefault());
  canvas.addEventListener('wheel', (e) => { e.preventDefault(); cam.dist = clamp(cam.dist * (1 + e.deltaY * 0.001), 0.7, 26); }, { passive: false });
  canvas.addEventListener('touchstart', (e) => {
    if (e.touches.length !== 2) return;
    pinchD = Math.hypot(e.touches[0].clientX - e.touches[1].clientX, e.touches[0].clientY - e.touches[1].clientY);
    pinchX = (e.touches[0].clientX + e.touches[1].clientX) / 2; pinchY = (e.touches[0].clientY + e.touches[1].clientY) / 2;
  }, { passive: true });
  canvas.addEventListener('touchmove', (e) => {
    if (e.touches.length === 2) {
      const d = Math.hypot(e.touches[0].clientX - e.touches[1].clientX, e.touches[0].clientY - e.touches[1].clientY);
      if (pinchD > 0) cam.dist = clamp(cam.dist * (pinchD / d), 0.7, 26);
      pinchD = d;
      const x = (e.touches[0].clientX + e.touches[1].clientX) / 2, y = (e.touches[0].clientY + e.touches[1].clientY) / 2;
      pan(x - pinchX, y - pinchY);
      pinchX = x; pinchY = y;
    }
  }, { passive: true });
}

function initApp() {
  try {
    const canvas = document.getElementById('glcanvas');
    gl = canvas.getContext('webgl2', { antialias: true, alpha: false });
    if (!gl) throw new Error('WebGL2 is not supported in this browser.');

    progMain = makeProg(VS_MAIN, FS_MAIN);
    progInst = makeProg(VS_INST, FS_MAIN);
    progLine = makeProg(VS_LINE, FS_LINE);
    progTube = makeProg(VS_TUBE, fsMain(true));
    progTubeFar = makeProg(VS_TUBE, fsMain('far'));   // (tubes of TUBE_FAR_SIDES or fewer)
    progTubeBake = makeProg(VS_TUBE_BAKE, FS_TUBE_BAKE);
    progOrgan = makeProg(VS_ORGAN, FS_MAIN);
    progFrond = makeProg(VS_FROND, FS_MAIN);
    gl.enable(gl.DEPTH_TEST);

    // Render scale (pixels per CSS pixel): the screen's (at most 2), lowered while frames
    // are slow (adaptScale) and raised again when there is room, never below 1. On a
    // high-DPI screen the pixels are most of a frame's cost (banana at 2x: 183 ms a
    // frame headless, 73 at half the pixels); levels of detail don't change with it
    // (they are picked by CSS pixels)
    const maxScale = () => Math.min(window.devicePixelRatio || 1, 2);
    let renderScale = maxScale();
    const resize = () => {
      renderScale = Math.min(renderScale, maxScale());
      canvas.width = Math.max(1, Math.floor(window.innerWidth * renderScale));
      canvas.height = Math.max(1, Math.floor(window.innerHeight * renderScale));
      gl.viewport(0, 0, canvas.width, canvas.height);
    };
    // frame times over the last second: under 50 fps, a step down; over 58 for two
    // seconds, a step up (steps of 1/8, so the canvas isn't resized every frame)
    const fpsEl = document.getElementById('st-fps');
    let fT = [], fastFor = 0, fpsShown = '';
    const adaptScale = (ms) => {
      fT.push(ms);
      let sum = 0; for (const x of fT) sum += x;
      if (sum < 1000) return;
      const avg = sum / fT.length, fps = 1000 / avg; fT = [];
      const top = maxScale();
      if (fps < 50 && renderScale > 1) { renderScale = Math.max(1, renderScale - 0.125); fastFor = 0; resize(); }
      else if (fps > 58 && renderScale < top) { if (++fastFor >= 2) { renderScale = Math.min(top, renderScale + 0.125); fastFor = 0; resize(); } }
      else fastFor = 0;
      const txt = Math.round(fps) + (top > 1 ? ' @' + renderScale.toFixed(2).replace(/0$/, '') + 'x' : '');
      if (txt !== fpsShown) { fpsShown = txt; fpsEl.textContent = txt; }
    };
    window.addEventListener('resize', resize);
    resize();

    const drawer = document.getElementById('drawer');
    document.getElementById('open-drawer').addEventListener('click', () => drawer.classList.toggle('open'));
    document.getElementById('close-drawer').addEventListener('click', () => drawer.classList.remove('open'));
    document.getElementById('copy-json').addEventListener('click', () => {
      const ta = document.createElement('textarea');
      ta.value = JSON.stringify(presetParams(), null, 2);
      document.body.appendChild(ta); ta.select();
      document.execCommand('copy'); document.body.removeChild(ta);
      showToast('Copied generalized preset JSON');
    });
    // the plant as shown, built again with its organs as one mesh, as a glTF binary
    document.getElementById('export-glb').addEventListener('click', () => {
      try {
        const { plant, templates } = pageCore.generate({ ...flatOf(presetParams()), organsAsMesh: true }, new Set());
        const glb = VerdantMesh.plantGlb(plant, new Map(templates.map((t) => [t.id, t])), activePreset);
        const name = (activePreset || 'plant') + '.glb';
        // in a claude.ai artifact a page saves only through the viewer, and not .glb: zipped
        if (artifactDownloads) {
          artifactDownloads.save({ filename: name.replace(/\.glb$/, '.zip'), data: storedZip(name, glb) })
            .catch((err) => { if (err.code !== 'declined') showError('Export Error: ' + err.message); });
          return;
        }
        const a = document.createElement('a');
        a.href = URL.createObjectURL(new Blob([glb], { type: 'model/gltf-binary' }));
        a.download = name;
        a.click();
        setTimeout(() => URL.revokeObjectURL(a.href), 0);
      } catch (err) { showError('Export Error: ' + err.message); }
    });

    buildDrawer();
    timeFromState(); syncUI();
    initCamera(canvas);
    regenerate();

    let lastT = performance.now(), ageAcc = 0;
    let drawnShown = -1;
    // The GPU's time for a part of a frame: drawn alone a few times and waited for (a
    // pixel read back), then the frame drawn as ever over it. `only`: a pass's program,
    // null for none of them, undefined for all; `scale`: the picture's side as a share of
    // the canvas's (the same triangles over fewer pixels); `noBark`: without bark's pattern
    const GPU_SAMPLES = 5, GPU_SETTLE_FRAMES = 90;
    const gpuEl = document.getElementById('st-gpu'), pixel = new Uint8Array(4);
    /** @type {{ only: WebGLProgram | null | undefined, scale: number, noBark: boolean, times: number[], done: (ms: number) => void }[]} */
    const gpuJobs = [];
    const gpuTime = (only, scale = 1, noBark = false) => new Promise((done) => { gpuJobs.push({ only, scale, noBark, times: [], done }); });
    const median = (a) => a.slice().sort((x, y) => x - y)[a.length >> 1];
    // (in the stats bar: once for each plant shown, and again on a click)
    let gpuFor = null, gpuWait = 0, reporting = false;
    const showGpu = async () => {
      const none = await gpuTime(null), leaves = await gpuTime(progInst), wood = await gpuTime(progTube), all = await gpuTime(undefined);
      if (gpuEl) gpuEl.textContent = 'leaves ' + Math.max(0, leaves - none).toFixed(1) + ', wood ' + Math.max(0, wood - none).toFixed(1) + ', frame ' + all.toFixed(1) + ' ms';
    };
    if (gpuEl) gpuEl.parentElement.addEventListener('click', () => { gpuFor = null; });
    /** @type {number[]} */
    let cpuTimes = [];   // the frame callback's own time, the last frames'

    // The performance report: the machine, the plant, and at three views the frame rate,
    // what is drawn and each part's time on the GPU
    const framesPass = (n) => new Promise((done) => { const f = () => { if (--n <= 0) done(undefined); else requestAnimationFrame(f); }; requestAnimationFrame(f); });
    const settled = async () => {
      for (let i = 0; i < 600; i++) { await framesPass(1); if (i > 30 && !instMeshes.some(m => m && m.job)) break; }
      await framesPass(10);
    };
    const fpsOver = (ms) => new Promise((done) => { let n = 0; const t0 = performance.now(); const f = () => { n++; const t = performance.now() - t0; if (t >= ms) done(n * 1000 / t); else requestAnimationFrame(f); }; requestAnimationFrame(f); });
    const perfReport = async (say) => {
      const L = [], f1 = (x) => x.toFixed(1), text = (id) => document.getElementById(id).textContent;
      const dbg = gl.getExtension('WEBGL_debug_renderer_info');
      L.push('Verdant performance report');
      L.push('browser: ' + navigator.userAgent);
      L.push('gpu: ' + gl.getParameter(dbg ? dbg.UNMASKED_RENDERER_WEBGL : gl.RENDERER) + '; cores ' + (navigator.hardwareConcurrency || '?'));
      L.push('window ' + window.innerWidth + ' x ' + window.innerHeight + ' css px, device pixel ratio ' + (window.devicePixelRatio || 1) + ', canvas ' + canvas.width + ' x ' + canvas.height + ', samples ' + gl.getParameter(gl.SAMPLES));
      L.push('plant: ' + activePreset + '; tris ' + text('st-tris') + ', branches ' + text('st-br') + ', leaves ' + text('st-lf') + ', generated in ' + text('st-ms') + '; season ' + state.season + ', wind ' + state.wind);
      if (tubeGL) L.push('tubes ' + tubeGL.tS.length + ', points ' + tubeGL.pts.length / 3 + '; instance sets ' + instMeshes.filter(Boolean).length);
      const keep = { ...cam };
      const views = [['as shown', {}], ['half the distance', { dist: keep.dist * 0.5 }], ['trunk close-up', { dist: 1.6, targetY: 1.0, pitch: 0.05 }]];
      for (const [label, change] of views) {
        say('Measuring: ' + label + ' …');
        Object.assign(cam, keep, change);
        await settled();
        cpuTimes = [];
        const fps = await fpsOver(2500), cpu = cpuTimes.slice();
        L.push('', '== ' + label + ' (distance ' + f1(cam.dist) + ' m) ==');
        L.push('fps ' + f1(fps) + ' (shown: ' + text('st-fps') + '), canvas ' + canvas.width + ' x ' + canvas.height + '; frame callback cpu median ' + (cpu.length ? median(cpu).toFixed(2) : '?') + ' ms, max ' + (cpu.length ? Math.max(...cpu).toFixed(2) : '?') + ' ms');
        L.push('drawn triangles ' + text('st-drawn'));
        if (tubeGL) {
          L.push('wood pieces (sides/tip/step: count): ' + tubeGL.draws.filter(d => d.instances).map(d => d.sides + '/' + d.tip + '/' + d.step + ': ' + d.instances).join(', '));
          const t0 = performance.now(); tubeLod(tubeGL, tubeGL.view, tubeGL.pxAt);
          L.push('picking the wood\'s detail (when the view moves): ' + f1(performance.now() - t0) + ' ms');
        }
        const byTris = new Map();
        for (const im of instMeshes) for (const m of im ? (im.lod ? im.lods : [im]) : []) if (m && m.instances) byTris.set(m.count / 3, (byTris.get(m.count / 3) || 0) + m.instances);
        L.push('instances in their levels (triangles each: count, before any not yet grown are left out): ' + [...byTris].sort((a, b) => a[0] - b[0]).map(([t, n]) => t + ': ' + n).join(', '));
        const none = await gpuTime(null), row = async (name, only, scale, noBark) => { const ms = await gpuTime(only, scale, noBark); L.push('gpu ' + name + ': ' + f1(ms) + ' ms' + (only === undefined ? '' : ' (less the empty frame: ' + f1(Math.max(0, ms - none)) + ')')); };
        L.push('gpu empty frame (clear, read back): ' + f1(none) + ' ms');
        await row('whole frame', undefined, 1, false);
        await row('whole frame over a quarter of the pixels', undefined, 0.5, false);
        await row('whole frame without bark pattern', undefined, 1, true);
        await row('leaves and other instances', progInst, 1, false);
        await row('leaves over a quarter of the pixels', progInst, 0.5, false);
        await row('wood', progTube, 1, false);
        await row('wood over a quarter of the pixels', progTube, 0.5, false);
        await row('wood without bark pattern', progTube, 1, true);
        await row('meshes', progMain, 1, false);
        await row('organs', progOrgan, 1, false);
        await row('fronds', progFrond, 1, false);
      }
      Object.assign(cam, keep);
      return L.join('\n');
    };
    const reportBtn = document.getElementById('perf-report'), reportPanel = document.getElementById('perf-panel');
    const reportText = /** @type {HTMLTextAreaElement} */ (document.getElementById('perf-text'));
    reportBtn.addEventListener('click', async () => {
      if (reporting) return;
      reporting = true;
      const label = reportBtn.textContent;
      try { reportText.value = await perfReport((msg) => { reportBtn.textContent = msg; }); reportPanel.classList.add('show'); reportText.select(); }
      finally { reporting = false; reportBtn.textContent = label; }
    });
    document.getElementById('perf-copy').addEventListener('click', () => { reportText.select(); document.execCommand('copy'); showToast('Copied the report'); });
    document.getElementById('perf-close').addEventListener('click', () => reportPanel.classList.remove('show'));
    const loop = (now) => {
      const cpuFrom = performance.now();
      const dt = Math.min(0.05, (now - lastT) * 0.001);
      if (now > lastT && now - lastT < 250) adaptScale(now - lastT);   // (not a hidden tab's gap)
      lastT = now;
      let drawnTris = 0;
      if (ontogenyPlaying) {
        // a one-year plant in about 8 s, a long-lived one in about 30
        setTime(timeYears + dt * Math.max(0.125, timeMax() / 30));
        if (timeYears >= timeMax()) {
          ontogenyPlaying = false;
          const pb = document.getElementById('play-age'); if (pb) pb.textContent = 'Play';
        }
        ageAcc += dt;
        const idle = !verdant || !verdant.busy;   // the next age once the last is built
        if ((idle && ageAcc > 0.045) || !ontogenyPlaying) { ageAcc = 0; (ontogenyPlaying ? syncTimeUI : syncUI)(); regenerateLive(); }   // (stopped: every control once)
      }

      if (tubeGL) bakeTubes(tubeGL, growNow(), curCropLoad ? VerdantOutput.cropWeightAt(curCropLoad, state.season) : 0);
      gl.clearColor(0.055, 0.075, 0.115, 1.0);
      gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

      const target = camTarget();
      const eye = [
        target[0] + Math.cos(cam.pitch) * Math.sin(cam.yaw) * cam.dist,
        target[1] + Math.sin(cam.pitch) * cam.dist,
        target[2] + Math.cos(cam.pitch) * Math.cos(cam.yaw) * cam.dist
      ];
      const vp = M4.mul(M4.persp(VIEW_FOV, canvas.width / canvas.height, 0.05, 80), M4.lookAt(eye, target, [0, 1, 0]));
      const view = viewOf(eye, target, canvas.width / canvas.height, cam.dist);
      // the tubes' sides by size on screen, and what's in view: again once the view has
      // moved a tenth of the eye's distance (before any drawing: that frame sorts no
      // instances, so the two never share one)
      let tubesPicked = false;
      if (tubeGL) {
        const pxPerRad = lodPxPerRad(canvas);
        if (!tubeGL.view || viewMoved(view, tubeGL.view) > 0.1 || Math.abs(pxPerRad - tubeGL.pxAt) > 0.1 * pxPerRad) { tubeLod(tubeGL, view, pxPerRad); tubesPicked = true; }
      }

      // (only: one pass alone, or none of them; else all)
      const drawPasses = (only) => {
      if (only === undefined && lineVAO && lineCount > 0) {
        gl.useProgram(progLine);
        gl.uniformMatrix4fv(gl.getUniformLocation(progLine, 'uVP'), false, vp);
        gl.bindVertexArray(lineVAO);
        gl.drawArrays(gl.LINES, 0, lineCount);
      }
      for (const prog of [progMain, progInst, progTube, progTubeFar, progOrgan, progFrond]) {
        const tubePass = prog === progTube || prog === progTubeFar;
        if (only !== undefined && (tubePass ? progTube : prog) !== only) continue;
        if (tubePass && !tubeGL) continue;
        if (prog === progOrgan && !organGL.length && !recGL.some(e => e.blades)) continue;
        if (prog === progFrond && !frondGL.length && !recGL.some(e => e.gpu)) continue;
        gl.useProgram(prog);
        gl.uniformMatrix4fv(gl.getUniformLocation(prog, 'uVP'), false, vp);
        gl.uniform1f(gl.getUniformLocation(prog, 'uTime'), now * 0.001);
        gl.uniform1f(gl.getUniformLocation(prog, 'uWind'), state.wind);
        gl.uniform3fv(gl.getUniformLocation(prog, 'uLightDir'), curLightDir);
        gl.uniform1i(gl.getUniformLocation(prog, 'uDebug'), state.debugMode);
        gl.uniform1f(gl.getUniformLocation(prog, 'uSeason'), state.season);
        const cropW = curCropLoad ? VerdantOutput.cropWeightAt(curCropLoad, state.season) : 0;
        gl.uniform1f(gl.getUniformLocation(prog, 'uCrop'), cropW);
        gl.uniform4fv(gl.getUniformLocation(prog, 'uSeasonKeys'), curSeasonKeys);
        const uKeysLoc = gl.getUniformLocation(prog, 'uKeys'), uVTimeLoc = gl.getUniformLocation(prog, 'uVTime');
        gl.uniform3fv(gl.getUniformLocation(prog, 'uEye'), eye);
        const uMatLoc = gl.getUniformLocation(prog, 'uMat'), uSSSLoc = gl.getUniformLocation(prog, 'uSSS');
        const uSheenLoc = gl.getUniformLocation(prog, 'uSheen'), uCoatLoc = gl.getUniformLocation(prog, 'uCoat');
        const setMat = (name) => {
          const q = curMaterials && curMaterials[name];
          const dt = q && q.extensions && q.extensions.KHR_materials_diffuse_transmission;
          gl.uniform4f(uMatLoc, q ? q.pbrMetallicRoughness.roughnessFactor : 0.7, dt ? dt.diffuseTransmissionFactor || 0 : 0, !q || q.doubleSided ? 1 : 0, 0);
          gl.uniform3fv(uSSSLoc, dt && dt.diffuseTransmissionColorFactor ? dt.diffuseTransmissionColorFactor : [1, 1, 1]);
          const sh = q && q.extensions && q.extensions.KHR_materials_sheen, cc = q && q.extensions && q.extensions.KHR_materials_clearcoat;
          gl.uniform4f(uSheenLoc, ...(sh ? sh.sheenColorFactor : [0, 0, 0]), sh ? sh.sheenRoughnessFactor : 0);
          gl.uniform2f(uCoatLoc, cc ? cc.clearcoatFactor : 0, cc ? cc.clearcoatRoughnessFactor : 0);
        };
        if (tubePass) {
          const ts = tubeGL.set, u = (k) => gl.getUniformLocation(prog, k);
          setMat('wood');
          const bk = tubeGL.bake;
          [tubeGL.texs[0], tubeGL.texs[1], tubeGL.texs[2], tubeGL.loadTex, tubeGL.aoTex, bk && bk.a, bk && bk.b, tubeGL.lenTex].forEach((t, i) => { gl.activeTexture(gl.TEXTURE0 + i); gl.bindTexture(gl.TEXTURE_2D, t); });
          const bark = curMaterials && curMaterials.wood && curMaterials.wood.extras && curMaterials.wood.extras.bark;
          gl.uniform1i(u('uLen'), 7);
          gl.uniform1f(u('uThin'), TUBE_THIN_PX / lodPxPerRad(canvas));
          gl.uniform1i(u('uGrown'), growNow() >= ts.timeMax ? 1 : 0);
          gl.uniform3f(u('uBark'), bark && !perfNoBark ? BARK_PATTERNS.indexOf(bark.pattern) : 0, bark ? bark.scaleM : 1, bark ? bark.relief01 : 0);
          gl.uniform3fv(u('uBark2'), bark ? bark.secondaryColor : [0, 0, 0]);
          gl.uniform1i(u('uBakeA'), 5); gl.uniform1i(u('uBakeB'), 6); gl.uniform1i(u('uBaked'), bk && bakeOn ? 1 : 0);
          gl.uniform1i(u('uPts0'), 0); gl.uniform1i(u('uPts1'), 1); gl.uniform1i(u('uTubes'), 2); gl.uniform1i(u('uLoad'), 3); gl.uniform1i(u('uAoK'), 4);
          gl.uniform1i(u('uHasLoad'), tubeGL.hasLoad ? 1 : 0); gl.uniform1i(u('uHasAoK'), tubeGL.aoTex ? 1 : 0);
          gl.uniform3fv(u('uPosMin'), ts.positionMin); gl.uniform3fv(u('uPosRange'), ts.positionRange);
          gl.uniform3fv(u('uTint'), ts.tintColors.flat()); gl.uniform2fv(u('uDieDown'), ts.dieDown || [2, 3]); gl.uniform1f(u('uSeason'), state.season);
          gl.uniform2fv(u('uPhRange'), ts.phaseRange);
          gl.uniform1f(u('uTimeMax'), ts.timeMax); gl.uniform1f(u('uAge'), ts.age); gl.uniform1f(u('uRadiusMax'), ts.radiusMax);
          gl.uniform1f(u('uSwayMax'), ts.swayMax); gl.uniform1f(u('uLoadMax'), ts.loadOffsetMax || 0);
          gl.uniform1f(u('uJunction'), ts.junctionSwell || 0); gl.uniform1f(u('uRootJunction'), ts.rootJunctionSwell || 0);
          const cs = ts.crossSection || {};
          gl.uniform4f(u('uRib'), cs.ribCount || 0, cs.ribDepth || 0, cs.buttressCount || 0, cs.buttressReach || 0);
          gl.uniform3f(u('uPad'), cs.padWidth || 1, cs.padThickness || 1, cs.padRadius || 0);
          gl.uniform1f(u('uGrow'), growNow());
          const gT = growNow();
          for (const d of tubeGL.draws) {
            // (the pieces formed by the growth time: a prefix of the list, binary search)
            let lo = 0, hi = d.instances;
            while (lo < hi) { const mid = (lo + hi) >> 1; if (d.formed[mid] <= gT) lo = mid + 1; else hi = mid; }
            if (!lo || (d.sides <= TUBE_FAR_SIDES) !== (prog === progTubeFar)) continue;
            gl.uniform1i(u('uSides'), d.sides); gl.uniform1i(u('uTip'), d.tip); gl.uniform1i(u('uStep'), d.step); gl.uniform1i(u('uCone'), d.cone ? 1 : 0); gl.uniform1i(u('uRings'), d.rings);
            gl.bindVertexArray(d.vao);
            gl.drawElementsInstanced(gl.TRIANGLES, d.count, gl.UNSIGNED_SHORT, 0, lo);
            drawnTris += d.count / 3 * lo;
          }
          gl.activeTexture(gl.TEXTURE0);
        } else if (prog === progOrgan) {
          const u = (k) => gl.getUniformLocation(prog, k);
          setMat('leaves');
          gl.uniform1f(uKeysLoc, 3);
          gl.activeTexture(gl.TEXTURE0); gl.uniform1i(u('uOrg'), 0);
          for (const e of recGL) if (e.blades) placeAxisBlades(e.blades, recX(e.os));
          for (const o of [...organGL, ...recGL.filter(e => e.blades && e.blades.n).map(e => e.blades)]) {
            const os = o.set, B = os.blade;
            gl.bindTexture(gl.TEXTURE_2D, o.tex);
            gl.uniform1i(u('uRows'), os.rows); gl.uniform1i(u('uCols'), os.cols);
            gl.uniform1f(u('uX'), clamp(organNow() / Math.max(0.05, os.years), 0.08, 1));
            bladeUniforms(prog, B);
            gl.bindVertexArray(o.vao);
            gl.drawElementsInstanced(gl.TRIANGLES, o.count, gl.UNSIGNED_SHORT, 0, o.n);
            drawnTris += o.count / 3 * o.n;
          }
          gl.bindTexture(gl.TEXTURE_2D, null);
        } else if (prog === progFrond) {
          const u = (k) => gl.getUniformLocation(prog, k);
          setMat('leaves');
          gl.uniform1f(uKeysLoc, 3);
          gl.uniform1i(u('uOrg'), 0); gl.uniform1i(u('uLay'), 1);
          // (with the crowns' fronds the CPU mesh isn't drawn for: their time moved since)
          const crownNow = recGL.filter(e => e.gpu && Math.abs(recX(e.os) - e.x) > 1e-7);
          for (const e of crownNow) for (const u of e.gpu) placeCrownFronds(u, recX(e.os));
          for (const o of [...frondGL, ...crownNow.flatMap(e => e.gpu)]) {
            const os = o.set;
            gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, o.tex);
            gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, o.lay);
            gl.uniform1f(u('uX'), clamp(organNow() / Math.max(0.05, os.years), 0.08, 1));
            bladeUniforms(prog, os.blade); frondUniforms(prog, os.frond);
            gl.uniform1i(u('uEntries'), o.entries);
            gl.bindVertexArray(o.vao);
            gl.drawElementsInstanced(gl.TRIANGLES, o.count, gl.UNSIGNED_INT, 0, o.n);
            drawnTris += o.count / 3 * o.n;
          }
          gl.activeTexture(gl.TEXTURE1); gl.bindTexture(gl.TEXTURE_2D, null);
          gl.activeTexture(gl.TEXTURE0); gl.bindTexture(gl.TEXTURE_2D, null);
        } else if (prog === progMain) {
          if (supportGL) {
            const m = supportGL;
            setMat(m.mat);
            gl.uniform1f(uKeysLoc, m.keys);
            gl.uniform1f(uVTimeLoc, m.vtime);
            gl.uniform1f(gl.getUniformLocation(prog, 'uOrigin'), m.origin);
            gl.bindVertexArray(m.vao);
            gl.drawElements(gl.TRIANGLES, m.count, gl.UNSIGNED_INT, 0);
            drawnTris += m.count / 3;
          }
          // linear organ sets: at the organs' growth time
          const uRateXLoc = gl.getUniformLocation(prog, 'uRateX');
          for (const m of linearGL) {
            setMat(m.mat);
            gl.uniform1f(uKeysLoc, m.keys); gl.uniform1f(uVTimeLoc, m.vtime);
            gl.uniform1f(gl.getUniformLocation(prog, 'uOrigin'), m.origin);
            gl.uniform1f(uRateXLoc, clamp(organNow() / Math.max(0.05, m.years), 0.08, 1) - 1);
            gl.bindVertexArray(m.vao);
            gl.drawElements(gl.TRIANGLES, m.count, gl.UNSIGNED_INT, 0);
            drawnTris += m.count / 3;
          }
          gl.uniform1f(uRateXLoc, 0);
          // recorded organ sets: re-evaluated at the organs' time where cheap
          for (const e of recGL) {
            if (e.blades) continue;   // (drawn by VS_ORGAN)
            const x = recX(e.os);
            if (Math.abs(x - e.x) > 1e-7 && !e.gpu && (e.ms < 25 || now - e.at > 4 * e.ms)) evalRecorded(e, x);
            const m = e.m;
            if (!m || (e.gpu && Math.abs(x - e.x) > 1e-7)) continue;
            setMat(m.mat);
            gl.uniform1f(uKeysLoc, m.keys); gl.uniform1f(uVTimeLoc, m.vtime);
            gl.uniform1f(gl.getUniformLocation(prog, 'uOrigin'), m.origin);
            gl.bindVertexArray(m.vao);
            gl.drawElements(gl.TRIANGLES, m.count, gl.UNSIGNED_INT, 0);
            drawnTris += m.count / 3;
          }
        } else {
          const pxPerRad = lodPxPerRad(canvas);
          const uKindLoc = gl.getUniformLocation(prog, 'uKind');
          const U = {};
          for (const k of ['uPosMin', 'uPosRange', 'uColRange', 'uPhRange', 'uSwayMax', 'uNormalUp', 'uBendMax', 'uLoadMax', 'uTMin', 'uTRange', 'uTStream', 'uLifeMode', 'uLifeMax', 'uLeafScale', 'uGrowIn', 'uSwellUntil']) U[k] = gl.getUniformLocation(prog, k);
          const g = growNow();
          const leafK = leafMul(g) / leafMul(curTop), growIn = Math.max(0.5, 0.1 * curYears);
          gl.uniform1f(gl.getUniformLocation(prog, 'uGrow'), g);
          jobUntil = tubesPicked ? 0 : performance.now() + SORT_MS;
          for (const im of instMeshes) {
            if (!im) continue;
            if (im.lod) bucketLods(im, view, pxPerRad, 0.12);
            setMat(im.mat);
            const u = im.u;
            if (!u) continue;
            gl.uniform3fv(U.uPosMin, u.posMin); gl.uniform3fv(U.uPosRange, u.posRange);
            gl.uniform2fv(U.uColRange, u.colRange); gl.uniform2fv(U.uPhRange, u.phRange);
            gl.uniform1f(U.uSwayMax, u.swayMax); gl.uniform1f(U.uNormalUp, u.normalUp);
            gl.uniform1f(U.uBendMax, u.bendMax); gl.uniform1f(U.uLoadMax, u.loadMax);
            gl.uniform4fv(U.uTMin, u.tMin); gl.uniform4fv(U.uTRange, u.tRange); gl.uniform1f(U.uTStream, u.tStream);
            gl.uniform1f(U.uLifeMode, u.lifeMode); gl.uniform1f(U.uLifeMax, u.lifeMax);
            gl.uniform1f(U.uLeafScale, u.foliage && curPlayback ? leafK : 1); gl.uniform1f(U.uGrowIn, u.cluster && curPlayback ? growIn : 0);
            gl.uniform1f(U.uSwellUntil, u.swells && curPlayback ? curYears : 0);
            for (const m of im.lod ? im.lods : [im]) {
              if (!m || !m.instances) continue;
              gl.uniform1f(U.uLeafScale, (u.foliage && curPlayback ? leafK : 1) * (m.prune || 1));
              let nI = m.instances, first = 0;
              if (m.anch) moveAnchored(m, curPlayback ? g : m.anch.ts.age);
              if (m.appear) { let lo = 0, hi = nI; while (lo < hi) { const mid = (lo + hi) >> 1; if (m.appear[mid] <= g) lo = mid + 1; else hi = mid; } nI = lo; if (!nI) continue; }
              const ranges = m.parts ? drawRanges(m, g) : [[first, nI]];
              if (!ranges.length) continue;
              gl.uniform1f(uKindLoc, m.kind || 0);
              gl.uniform1f(uKeysLoc, m.keys);
              gl.uniform1f(uVTimeLoc, m.vtime);
              gl.bindVertexArray(m.vao);
              for (const [r0, r1] of ranges) {
                if (m.parts && m.first !== r0) { bindInstanceStreams(m.ib, r0); m.first = r0; }
                gl.drawElementsInstanced(gl.TRIANGLES, m.count, gl.UNSIGNED_INT, 0, r1 - r0);
                drawnTris += (m.count / 3) * (r1 - r0);
              }
            }
          }
        }
      }
      };
      // a plant new on screen, once it stands still: measured over the next frames
      if (tubeGL !== gpuFor) { gpuFor = tubeGL; gpuWait = GPU_SETTLE_FRAMES; }
      if (gpuWait > 0 && tubeGL && !reporting && !ontogenyPlaying && !(verdant && verdant.busy) && --gpuWait === 0) showGpu();
      const job = gpuJobs[0];
      if (job) {
        gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);   // (what was under way: done)
        const t0 = performance.now();
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
        gl.viewport(0, 0, Math.max(1, Math.floor(canvas.width * job.scale)), Math.max(1, Math.floor(canvas.height * job.scale)));
        perfNoBark = job.noBark;
        drawPasses(job.only);
        perfNoBark = false;
        gl.readPixels(0, 0, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
        job.times.push(performance.now() - t0);
        gl.viewport(0, 0, canvas.width, canvas.height);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
        drawnTris = 0;
        if (job.times.length === GPU_SAMPLES) { gpuJobs.shift(); job.done(median(job.times)); }
      }
      drawPasses();
      gl.bindVertexArray(null);
      if (!gpuJobs.length && cpuTimes.push(performance.now() - cpuFrom) > 600) cpuTimes = [];
      if (drawnTris !== drawnShown) { drawnShown = drawnTris; document.getElementById('st-drawn').textContent = Math.round(drawnTris).toLocaleString(); }
      requestAnimationFrame(loop);
    };
    requestAnimationFrame(loop);
  } catch (err) {
    showError('Initialization Error: ' + err.message);
  }
}

// A module on the page's thread too: it evaluates recorded organ sets as their time moves,
// gives materials as their controls move, and builds when there is no worker.
let pageCore = null;
// the claude.ai artifact viewer's file saving, when the page is one
let artifactDownloads = null;
if (window.claude && window.claude.use) window.claude.use('downloads').then((d) => { artifactDownloads = d; }, () => {});
// one file in a zip, stored (no compression)
function storedZip(name, bytes) {
  const crcTable = storedZip.table || (storedZip.table = Array.from({ length: 256 }, (_, n) => {
    let c = n;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    return c >>> 0;
  }));
  let crc = 0xffffffff;
  for (let i = 0; i < bytes.length; i++) crc = crcTable[(crc ^ bytes[i]) & 0xff] ^ (crc >>> 8);
  crc = (crc ^ 0xffffffff) >>> 0;
  const fileName = new TextEncoder().encode(name), size = bytes.length;
  const local = 30 + fileName.length, central = 46 + fileName.length;
  const zip = new Uint8Array(local + size + central + 22), view = new DataView(zip.buffer);
  const header = (at, signature, isCentral) => {
    view.setUint32(at, signature, true);
    let field = at + 4;
    if (isCentral) { view.setUint16(field, 20, true); field += 2; }
    view.setUint16(field, 20, true); view.setUint16(field + 8, 0x21, true);   // version; DOS date 1980-01-01
    view.setUint32(field + 10, crc, true); view.setUint32(field + 14, size, true); view.setUint32(field + 18, size, true);
    view.setUint16(field + 22, fileName.length, true);
    zip.set(fileName, at + (isCentral ? 46 : 30));
  };
  header(0, 0x04034b50, false);
  zip.set(bytes, local);
  header(local + size, 0x02014b50, true);
  const end = local + size + central;
  view.setUint32(end, 0x06054b50, true);
  view.setUint16(end + 8, 1, true); view.setUint16(end + 10, 1, true);
  view.setUint32(end + 12, central, true); view.setUint32(end + 16, local + size, true);
  return zip;
}
const pageCoreLoaded = (async () => {
  try {
    const bin = document.getElementById('verdant-wasm-bin'), b64 = bin ? bin.textContent.trim() : '';
    pageCore = await VerdantWasm.load(b64 ? Uint8Array.from(atob(b64), (c) => c.charCodeAt(0)) : fetch('cpp/build/verdant-core.wasm'));
  } catch (err) { console.warn('the core\'s module did not load on the page:', err.message); }
})();
window.onload = () => pageCoreLoaded.then(initApp);

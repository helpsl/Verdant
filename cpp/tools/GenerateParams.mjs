// Generates the C++ core's parameters from the flat parameters:
//   <out>/src/Params.hpp     struct Params (one field per flat key, same names), the
//                            enums, defaults, and the decoder for the packed form
//   <out>/js/ParamsPack.js   packParams(cfg): a flat cfg (and its perOrder) as one
//                            Float64Array, the module's input
// Source: src/VerdantFlatParams.d.ts (the keys and their types) and the DEFAULTS of
// src/VerdantParams.js.   node cpp/tools/GenerateParams.mjs <out>   (the build runs it)
//
// Packed form (doubles): [FIELD_HASH, N, value × N, P, perOrder × P, S, strings × S]
//   value: a number; null as NaN; a boolean 0/1, a nullable boolean -1 (null)/0/1; an enum
//          its index; a string its index in the strings (null: NaN)
//   perOrder entry: -1 (null) or m, then m pairs (field index, value)
//   string: its length, then its UTF-16 code units
import fs from 'node:fs';
import path from 'node:path';
import vm from 'node:vm';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');
const outDir = process.argv[2];
if (!outDir) throw new Error('usage: node cpp/tools/GenerateParams.mjs <out>');
const dts = fs.readFileSync(path.join(root, 'src', 'VerdantFlatParams.d.ts'), 'utf8');

// The enums: `export type Name = 'a' | 'b';`
const enums = {};
for (const m of dts.matchAll(/^export type (\w+) = ((?:'[^']*'(?: \| )?)+);/gm)) {
  enums[m[1]] = [...m[2].matchAll(/'([^']*)'/g)].map(x => x[1]);
}

// The fields of FlatParams, in order
const body = dts.slice(dts.indexOf('export interface FlatParams {'));
const iface = body.slice(0, body.indexOf('\n}'));
const fields = [];
for (const m of iface.matchAll(/^ {2}(\w+)\??: ([^;]+);/gm)) {
  const [, name, type] = m;
  if (name === 'perOrder') continue;
  let kind, en = null;
  if (type === 'number') kind = 'num';
  else if (type === 'number | null') kind = 'numN';
  else if (type === 'boolean') kind = 'bool';
  else if (type === 'boolean | null') kind = 'boolN';
  else if (type === 'HexColor' || type === 'string' || type === 'HexColor | null' || type === 'string | null') kind = 'str';
  else if (enums[type]) { kind = 'enum'; en = type; }
  else throw new Error(`GenerateParams: no C++ type for ${name}: ${type}`);
  fields.push({ name, kind, en });
}
// Keys the core reads that the parameters don't declare: options (packed when present)
// and values the core derives per order (never packed).
const EXTRA = [
  { name: 'organsAsMesh', kind: 'bool', option: true },    // organs also in the mesh (tools)
  { name: 'leafyWhenYoung', kind: 'bool', internal: true }, // growPlant's per-order derivation
];
const CPP_KEYWORDS = new Set(['and', 'auto', 'bool', 'break', 'case', 'char', 'class', 'const', 'default', 'delete', 'do', 'double', 'else', 'enum', 'explicit', 'export', 'extern', 'false', 'float', 'for', 'friend', 'goto', 'if', 'inline', 'int', 'long', 'mutable', 'namespace', 'new', 'not', 'operator', 'or', 'private', 'protected', 'public', 'register', 'return', 'short', 'signed', 'sizeof', 'static', 'struct', 'switch', 'template', 'this', 'throw', 'true', 'try', 'typedef', 'union', 'unsigned', 'using', 'virtual', 'void', 'volatile', 'while', 'xor']);
// a key that is a C++ keyword takes the name of what it means
const CPP_NAME_OF_KEYWORD_KEY = { auto: 'autotropism' };
for (const f of [...fields, ...EXTRA]) {
  if (CPP_KEYWORDS.has(f.name) && !CPP_NAME_OF_KEYWORD_KEY[f.name]) throw new Error(`GenerateParams: ${f.name} is a C++ keyword; name it in CPP_NAME_OF_KEYWORD_KEY`);
  f.cpp = CPP_NAME_OF_KEYWORD_KEY[f.name] ?? f.name;
}
for (const [n, vals] of Object.entries(enums)) for (const v of vals) if (!/^[a-z][a-z0-9_]*$/.test(v)) throw new Error(`GenerateParams: enum value ${n}.${v}`);
// an enum value as a C++ enum member, and an enum's name as its names table's
const enumMember = (value) => value.split('_').map((word) => word[0].toUpperCase() + word.slice(1)).join('');
const namesTable = (enumName) => enumName.replace(/([a-z0-9])([A-Z])/g, '$1_$2').toUpperCase() + '_NAMES';

const all = [...fields, ...EXTRA.filter(f => f.option)];   // packed, in this order

// The flat form's DEFAULTS (src/VerdantParams.js)
const ctx = vm.createContext({ console });
vm.runInContext(fs.readFileSync(path.join(root, 'src', 'VerdantParams.js'), 'utf8'), ctx);
const DEFAULTS = vm.runInContext('VerdantParams.DEFAULTS', ctx);
for (const f of fields) if (!(f.name in DEFAULTS)) throw new Error('GenerateParams: no default for ' + f.name);

// FNV-1a over the packed fields' names and kinds: both sides must agree
let hash = 0x811c9dc5;
for (const ch of all.map(f => f.name + ':' + f.kind + (f.en ? '=' + enums[f.en].join('|') : '')).join(',')) {
  hash = Math.imul(hash ^ ch.charCodeAt(0), 0x01000193) >>> 0;
}

const PARAM_KIND_MEMBER = { num: 'Number', numN: 'NullableNumber', bool: 'Boolean', boolN: 'NullableBoolean', str: 'String', enum: 'Enum' };
const cppType = (f) => ({ num: 'double', numN: 'double', bool: 'bool', boolN: 'int8_t', str: 'Str', enum: f.en })[f.kind];
const cppLit = (f, v) => {
  if (f.kind === 'num') return numLit(v);
  if (f.kind === 'numN') return v == null ? 'NULL_NUMBER' : numLit(v);
  if (f.kind === 'bool') return v ? 'true' : 'false';
  if (f.kind === 'boolN') return v == null ? '-1' : v ? '1' : '0';
  if (f.kind === 'str') return v == null ? 'Str{}' : `Str(${JSON.stringify(v)})`;
  if (f.kind === 'enum') { if (!enums[f.en].includes(v)) throw new Error(`GenerateParams: default ${f.name}=${v}`); return `${f.en}::${enumMember(v)}`; }
};
function numLit(v) {
  if (typeof v !== 'number' || !Number.isFinite(v)) throw new Error('GenerateParams: default ' + v);
  // the shortest decimal that reads back as the same double (as JavaScript prints it)
  const s = String(v);
  return /[.eE]/.test(s) ? s : s + '.0';
}

const H = [];
H.push(`// GENERATED by cpp/tools/GenerateParams.mjs from src/VerdantFlatParams.d.ts and the
// DEFAULTS of src/VerdantParams.js. Do not edit: change those and run the generator.
//
// The flat parameters the core reads, one field per key with the JavaScript's names:
// cfg.leafSize (the flat form's keys, src/VerdantFlatParams.d.ts). null is NaN (NULL_NUMBER, IsNull) for numbers,
// -1 for nullable booleans, an empty Str for strings.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>

// Generated: not formatted (.clang-format) or linted (.clang-tidy).
// clang-format off
// NOLINTBEGIN
namespace verdant {

inline constexpr uint32_t PARAMS_FIELD_HASH = 0x${hash.toString(16).padStart(8, '0')}u;
inline constexpr double NULL_NUMBER = std::numeric_limits<double>::quiet_NaN();
inline bool IsNull(double v) { return std::isnan(v); }

// A short string parameter (the colours): up to 31 bytes, null when absent.
struct Str {
  char s[32] = {};
  uint8_t n = 0;
  bool null = true;
  Str() = default;
  explicit Str(std::string_view v) : n(static_cast<uint8_t>(v.size() < 31 ? v.size() : 31)), null(false) {
    std::memcpy(s, v.data(), n);
  }
  std::string_view view() const { return {s, n}; }
  bool operator==(std::string_view v) const { return !null && view() == v; }
};
`);
for (const [n, vals] of Object.entries(enums)) {
  if (!fields.some(f => f.en === n)) continue;
  H.push(`enum class ${n} : uint8_t { ${vals.map(enumMember).join(', ')} };`);
}
H.push('');
H.push('struct Params {');
for (const f of [...fields, ...EXTRA]) {
  const d = f.internal || f.option ? (f.kind === 'bool' ? 'false' : '{}') : cppLit(f, DEFAULTS[f.name]);
  H.push(`  ${cppType(f)} ${f.cpp} = ${d};`);
}
H.push('};');
H.push('');
H.push(`// The packed fields, in order (the index is the field's number in the packed form).
enum class ParamKind : uint8_t { Number, NullableNumber, Boolean, NullableBoolean, String, Enum };
inline constexpr int PARAMS_FIELD_COUNT = ${all.length};
struct ParamField { const char* name; ParamKind kind; uint8_t enumCount; const char* const* enumNames; };`);
// (each enum's names, by its value)
for (const en of [...new Set(all.filter((f) => f.en).map((f) => f.en))])
  H.push(`inline constexpr const char* ${namesTable(en)}[] = {${enums[en].map((v) => JSON.stringify(v)).join(', ')}};`);
H.push(`inline constexpr ParamField PARAM_FIELDS[PARAMS_FIELD_COUNT] = {`);
for (const f of all) H.push(`  {"${f.name}", ParamKind::${PARAM_KIND_MEMBER[f.kind]}, ${f.en ? enums[f.en].length : 0}, ${f.en ? namesTable(f.en) : 'nullptr'}},`);
H.push('};');
H.push('');
H.push(`// Sets field i from its packed value (strings already looked up). False if the value
// doesn't fit the field.
inline bool SetParam(Params& p, int i, double v, const Str* str) {
  switch (i) {`);
all.forEach((f, i) => {
  let s;
  if (f.kind === 'num') s = `p.${f.cpp} = v; return !std::isnan(v);`;
  else if (f.kind === 'numN') s = `p.${f.cpp} = v; return true;`;
  else if (f.kind === 'bool') s = `if (v != 0 && v != 1) return false; p.${f.cpp} = v == 1; return true;`;
  else if (f.kind === 'boolN') s = `if (v != -1 && v != 0 && v != 1) return false; p.${f.cpp} = static_cast<int8_t>(v); return true;`;
  else if (f.kind === 'str') s = `p.${f.cpp} = str ? *str : Str{}; return true;`;
  else s = `if (!(v >= 0 && v < ${enums[f.en].length}) || v != std::floor(v)) return false; p.${f.cpp} = static_cast<${f.en}>(static_cast<int>(v)); return true;`;
  H.push(`    case ${i}: ${s}`);
});
H.push(`  }
  return false;
}

// Field i as its packed value; a string field gives its Str in *str (null: NaN).
inline double GetParam(const Params& p, int i, const Str** str) {
  *str = nullptr;
  switch (i) {`);
all.forEach((f, i) => {
  let s;
  if (f.kind === 'num' || f.kind === 'numN') s = `return p.${f.cpp};`;
  else if (f.kind === 'bool') s = `return p.${f.cpp} ? 1 : 0;`;
  else if (f.kind === 'boolN') s = `return p.${f.cpp};`;
  else if (f.kind === 'str') s = `if (p.${f.cpp}.null) return NULL_NUMBER; *str = &p.${f.cpp}; return 0;`;
  else s = `return static_cast<int>(p.${f.cpp});`;
  H.push(`    case ${i}: ${s}`);
});
H.push(`  }
  return NULL_NUMBER;
}

}  // namespace verdant
// NOLINTEND
// clang-format on
`);

const J = `// GENERATED by cpp/tools/GenerateParams.mjs. Do not edit.
// packParams(cfg): the core's flat parameters (generatePlant's cfg, perOrder included)
// as the C++ core's input, one Float64Array (layout: cpp/tools/GenerateParams.mjs).
// Throws on a key the core doesn't take or a value of the wrong kind.
(function (root) {
  'use strict';
  const FIELD_HASH = 0x${hash.toString(16).padStart(8, '0')};
  const FIELDS = ${JSON.stringify(all.map(f => [f.name, f.kind, f.en ? enums[f.en] : 0]))};
  const INDEX = new Map(FIELDS.map((f, i) => [f[0], i]));
  // keys a flat cfg may carry that the core never reads
  const IGNORED = new Set(['perOrder', 'debugMode', 'showCollider', 'camDist', 'camTargetY']);
  function packParams(cfg) {
    const out = [FIELD_HASH, FIELDS.length], strs = [];
    const val = (f, v, key) => {
      const [name, kind, en] = f;
      const bad = () => { throw new Error('packParams: ' + key + ' = ' + JSON.stringify(v) + ' (' + kind + ')'); };
      if (kind === 'num') { if (typeof v !== 'number') bad(); return v; }
      if (kind === 'numN') { if (v === null || v === undefined) return NaN; if (typeof v !== 'number') bad(); return v; }
      if (kind === 'bool') { if (typeof v !== 'boolean') bad(); return v ? 1 : 0; }
      if (kind === 'boolN') { if (v === null || v === undefined) return -1; if (typeof v !== 'boolean') bad(); return v ? 1 : 0; }
      if (kind === 'str') { if (v === null || v === undefined) return NaN; if (typeof v !== 'string') bad(); strs.push(v); return strs.length - 1; }
      const k = en.indexOf(v); if (k < 0) bad(); return k;
    };
    for (const f of FIELDS) {
      let v = cfg[f[0]];
      if (v === undefined && (f[1] === 'bool')) v = false;   // options left out
      if (v === undefined && f[1] !== 'numN' && f[1] !== 'boolN' && f[1] !== 'str') throw new Error('packParams: missing ' + f[0]);
      out.push(val(f, v, f[0]));
    }
    for (const k of Object.keys(cfg)) if (!INDEX.has(k) && !IGNORED.has(k)) throw new Error('packParams: unknown key ' + k);
    const po = cfg.perOrder || [];
    out.push(po.length);
    for (const o of po) {
      if (!o) { out.push(-1); continue; }
      const keys = Object.keys(o);
      out.push(keys.length);
      for (const k of keys) {
        const i = INDEX.get(k);
        if (i === undefined) throw new Error('packParams: unknown perOrder key ' + k);
        out.push(i, val(FIELDS[i], o[k], 'perOrder.' + k));
      }
    }
    out.push(strs.length);
    for (const s of strs) { out.push(s.length); for (let i = 0; i < s.length; i++) out.push(s.charCodeAt(i)); }
    return new Float64Array(out);
  }
  root.packParams = packParams;
  if (typeof module === 'object' && module.exports) module.exports = { packParams, FIELD_HASH };
})(typeof globalThis !== 'undefined' ? globalThis : this);
`;

const writeIfChanged = (file, text) => {
  const filePath = path.join(outDir, file);
  fs.mkdirSync(path.dirname(filePath), { recursive: true });
  if (!fs.existsSync(filePath) || fs.readFileSync(filePath, 'utf8') !== text) fs.writeFileSync(filePath, text);
};
writeIfChanged('src/Params.hpp', H.join('\n'));
writeIfChanged('js/ParamsPack.js', J);
console.log(`params: ${fields.length} keys + ${EXTRA.length} extra, ${Object.keys(enums).length} enums, hash ${hash.toString(16)}`);

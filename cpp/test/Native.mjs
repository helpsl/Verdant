// A native build against the WebAssembly module: every preset grown by both, their tapes
// hashed (the plant, each recorded organ set's form at three ages, the materials), the
// hashes compared. The same plant bit for bit on every platform is the core's promise
// (CMakeLists.txt).
//   (in cpp/) cmake --preset wasm && cmake --build --preset wasm
//             cmake --preset native && cmake --build --preset native
//   node cpp/test/Native.mjs [path/to/verdant-check] [preset ...]
// RUNNER runs it through an emulator, e.g. RUNNER='qemu-aarch64 -L /usr/aarch64-linux-gnu'.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';

const require = createRequire(import.meta.url);
const here = path.dirname(fileURLToPath(import.meta.url));
const { load } = require(path.join(here, '..', '..', 'tools', 'VerdantNode.js'));

const args = process.argv.slice(2);
const exe = args[0] && fs.existsSync(args[0]) ? path.resolve(args.shift()) : path.join(here, '..', 'build', 'native', process.platform === 'win32' ? 'verdant-check.exe' : 'verdant-check');
const V = load(null);
const W = V.core.exports;
const names = args.length ? args : V.presets;

const ELEM = [4, 1, 2, 2, 4, 1, 8];
const fnv = (h, bytes) => {
  for (const b of bytes) h = BigInt.asUintN(64, (h ^ BigInt(b)) * 0x100000001b3n);
  return h;
};
const u32 = (v) => new Uint8Array(new Uint32Array([v]).buffer);
const mem = () => new Uint8Array(W.memory.buffer);
const out = () => { const p = W.vd_alloc(4); return [p, () => new Uint32Array(W.memory.buffer, p, 1)[0]]; };
function tapeHash() {
  let h = 0xcbf29ce484222325n;
  const [np, n] = out();
  const ops = W.vd_tape_ops(np);
  h = fnv(h, u32(n())); h = fnv(h, mem().subarray(ops, ops + n() * 8));
  const chars = W.vd_tape_chars(np);
  h = fnv(h, u32(n())); h = fnv(h, mem().subarray(chars, chars + n()));
  const [tp, type] = out(), [cp, count] = out();
  const nb = W.vd_tape_bufs();
  for (let i = 0; i < nb; i++) {
    const b = W.vd_tape_buf(i, tp, cp);
    h = fnv(h, u32(type())); h = fnv(h, u32(count()));
    h = fnv(h, mem().subarray(b, b + (type() < 7 ? ELEM[type()] * count() : 0)));
  }
  for (const p of [np, tp, cp]) W.vd_free(p);
  return h.toString(16).padStart(16, '0');
}
function wasmLines(packed) {
  const lines = [];
  const p = W.vd_alloc(packed.byteLength);
  new Float64Array(W.memory.buffer, p, packed.length).set(packed);
  const e = W.vd_generate(p, packed.length);
  if (e) return ['error ' + e];
  lines.push('build ' + W.vd_build_version(), 'plant ' + tapeHash());
  const forms = [], [tp, type] = out(), [cp, count] = out();
  for (let i = 0, nb = W.vd_tape_bufs(); i < nb; i++) {
    const b = W.vd_tape_buf(i, tp, cp);
    if (type() === 1 && count() >= 4 && String.fromCharCode(...mem().subarray(b, b + 4)) === 'form') forms.push(mem().slice(b, b + count()));
  }
  W.vd_free(tp); W.vd_free(cp);
  forms.forEach((bytes, i) => {
    const q = W.vd_alloc(bytes.length);
    mem().set(bytes, q);
    const h = W.vd_form_load(q, bytes.length);
    W.vd_free(q);
    if (!h) { lines.push(`form ${i} unread`); return; }
    for (const x of [0.25, 0.5, 1]) { W.vd_form_eval(h, x); lines.push(`form ${i} ${x} ${tapeHash()}`); }
    W.vd_form_free(h);
  });
  W.vd_materials(p, packed.length);
  lines.push('materials ' + tapeHash());
  W.vd_free(p);
  W.vd_tape_free();
  return lines;
}

const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'verdant-native-'));
let fails = 0;
for (const name of names) {
  const packed = Float64Array.from(V.pack(V.flat(name)));
  const file = path.join(tmp, name + '.bin');
  fs.writeFileSync(file, new Uint8Array(packed.buffer));
  const t0 = Date.now();
  const runner = (process.env.RUNNER || '').split(' ').filter(Boolean);
  const native = execFileSync(runner[0] || exe, [...runner.slice(1), ...(runner.length ? [exe] : []), file], { encoding: 'utf8', maxBuffer: 1 << 24 }).trim().split(/\r?\n/).filter((l) => !l.startsWith('passes'));
  const ms = Date.now() - t0;
  const wasm = wasmLines(packed);
  const same = native.length === wasm.length && native.every((l, i) => l === wasm[i]);
  if (!same) {
    fails++;
    console.log(`FAIL ${name}`);
    for (let i = 0; i < Math.max(native.length, wasm.length); i++) if (native[i] !== wasm[i]) console.log(`  native ${native[i]}\n  wasm   ${wasm[i]}`);
  } else console.log(`ok   ${name} (${wasm.length - 3} form ages; native ${ms} ms)`);
}
fs.rmSync(tmp, { recursive: true, force: true });
console.log(fails ? `${fails} of ${names.length} differ` : `all ${names.length} the same`);
process.exit(fails ? 1 : 0);

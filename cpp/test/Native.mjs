// Checks a native build grows every preset bit for bit as the WebAssembly module does
// (plant, recorded organ sets at three ages, materials): the core promises identical output
// on every platform.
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
// (a pointer past 2 GB comes back negative: the heap grows that far over a run of every preset)
const out = () => { const p = W.VerdantAlloc(4) >>> 0; return [p, () => new Uint32Array(W.memory.buffer, p, 1)[0]]; };
function tapeHash() {
  let h = 0xcbf29ce484222325n;
  const [np, n] = out();
  const ops = W.VerdantTapeOps(np) >>> 0;
  h = fnv(h, u32(n())); h = fnv(h, mem().subarray(ops, ops + n() * 8));
  const chars = W.VerdantTapeChars(np) >>> 0;
  h = fnv(h, u32(n())); h = fnv(h, mem().subarray(chars, chars + n()));
  const [tp, type] = out(), [cp, count] = out();
  const nb = W.VerdantTapeBufferCount();
  for (let i = 0; i < nb; i++) {
    const b = W.VerdantTapeBuffer(i, tp, cp) >>> 0;
    h = fnv(h, u32(type())); h = fnv(h, u32(count()));
    h = fnv(h, mem().subarray(b, b + (type() < 7 ? ELEM[type()] * count() : 0)));
  }
  for (const p of [np, tp, cp]) W.VerdantFree(p);
  return h.toString(16).padStart(16, '0');
}
function wasmLines(packed) {
  const lines = [];
  const p = W.VerdantAlloc(packed.byteLength) >>> 0;
  new Float64Array(W.memory.buffer, p, packed.length).set(packed);
  const e = W.VerdantGenerate(p, packed.length);
  if (e) return ['error ' + e];
  lines.push('build ' + W.VerdantBuildVersion(), 'plant ' + tapeHash());
  const forms = [], [tp, type] = out(), [cp, count] = out();
  for (let i = 0, nb = W.VerdantTapeBufferCount(); i < nb; i++) {
    const b = W.VerdantTapeBuffer(i, tp, cp) >>> 0;
    if (type() === 1 && count() >= 4 && String.fromCharCode(...mem().subarray(b, b + 4)) === 'form') forms.push(mem().slice(b, b + count()));
  }
  W.VerdantFree(tp); W.VerdantFree(cp);
  forms.forEach((bytes, i) => {
    const q = W.VerdantAlloc(bytes.length) >>> 0;
    mem().set(bytes, q);
    const h = W.VerdantFormLoad(q, bytes.length);
    W.VerdantFree(q);
    if (!h) { lines.push(`form ${i} unread`); return; }
    for (const x of [0.25, 0.5, 1]) { W.VerdantFormEvaluate(h, x); lines.push(`form ${i} ${x} ${tapeHash()}`); }
    W.VerdantFormFree(h);
  });
  W.VerdantMaterials(p, packed.length);
  lines.push('materials ' + tapeHash());
  W.VerdantFree(p);
  W.VerdantTapeFree();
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

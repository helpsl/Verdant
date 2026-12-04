// @ts-check
// The C++ core (cpp/, built as cpp/build/verdant-core.wasm) as the worker's generator:
// the flat parameters packed for it (cpp/js/params-pack.js packParams), the plant grown
// and packed there (cpp/src/pack.cpp, src/verdant-output.js's packPlant in C++), and its
// output read back off the module's tape into the API's PlantOutput and Templates. What
// this side adds: each template's content id and the plant's key (VerdantOutput's
// templateId and plantKey: the same strings), the templates the receiver already holds
// left out, and the build's time (stats.ms).
//
// One difference from packPlant: a recorded organ set's organs have no `key` (a string
// the JavaScript core keys its own caches by; no viewer reads it).
//
//   const gen = await VerdantWasm.load(bytesOrResponse);
//   const { plant, templates, transfer } = gen.generate(core, flat, sent);
/** @typedef {import('../api/verdant').PlantOutput} PlantOutput */
/** @typedef {import('../api/verdant').Template} Template */
'use strict';

((root) => {
  // the tape's ops and typed arrays (cpp/src/tape.hpp)
  const NUL = 0, FALSE_ = 1, TRUE_ = 2, UNDEF = 3, NUM = 4, STR = 5, ARR = 6, OBJ = 7, NUMS = 8, BUF = 9;
  const TYPES = [Float32Array, Uint8Array, Uint16Array, Int16Array, Uint32Array, Int8Array, Float64Array];

  /** @param {WebAssembly.Instance} inst */
  function wrap(inst) {
    const W = /** @type {any} */ (inst.exports);
    if (W._initialize) W._initialize();
    const u32 = () => new Uint32Array(W.memory.buffer);
    const scratch = W.vd_alloc(12);

    /** The tape as values (the module's memory copied out) */
    function readTape() {
      let p = W.vd_tape_ops(scratch);
      const ops = new Float64Array(W.memory.buffer, p, u32()[scratch >> 2]).slice();
      p = W.vd_tape_chars(scratch);
      const chars = new Uint8Array(W.memory.buffer, p, u32()[scratch >> 2]).slice();
      const nb = W.vd_tape_bufs(), bufs = new Array(nb);
      for (let i = 0; i < nb; i++) {
        p = W.vd_tape_buf(i, scratch, scratch + 4);
        const m = u32(), T = TYPES[m[scratch >> 2]], count = m[(scratch >> 2) + 1];
        bufs[i] = new T(W.memory.buffer.slice(p, p + count * T.BYTES_PER_ELEMENT));
      }
      W.vd_tape_free();
      /** @type {Map<number, string>} */
      const strs = new Map();
      const str = (/** @type {number} */ off, /** @type {number} */ len) => {
        const k = off * 4096 + len;
        let s = strs.get(k);
        if (s === undefined) { s = String.fromCharCode.apply(null, /** @type {any} */ (chars.subarray(off, off + len))); strs.set(k, s); }
        return s;
      };
      let i = 0;
      /** @returns {any} */
      const value = () => {
        const op = ops[i++];
        switch (op) {
          case NUL: return null;
          case FALSE_: return false;
          case TRUE_: return true;
          case UNDEF: return undefined;
          case NUM: return ops[i++];
          case STR: { const s = str(ops[i], ops[i + 1]); i += 2; return s; }
          case ARR: { const n = ops[i++], a = new Array(n); for (let k = 0; k < n; k++) a[k] = value(); return a; }
          case OBJ: {
            const n = ops[i++], o = /** @type {Record<string, any>} */ ({});
            for (let k = 0; k < n; k++) {
              const key = str(ops[i], ops[i + 1]); i += 2;
              let v;
              try { v = value(); } catch (err) { if (err instanceof Error) err.message += ' < ' + key; throw err; }
              if (v !== undefined) o[key] = v;
            }
            return o;
          }
          case NUMS: { const n = ops[i++], a = Array.from(ops.subarray(i, i + n)); i += n; return a; }
          case BUF: return bufs[ops[i++]];
          default: throw new Error('Verdant wasm: bad tape op ' + op + ' at ' + (i - 1));
        }
      };
      const v = value();
      if (i !== ops.length) throw new Error('Verdant wasm: tape not read to its end');
      return v;
    }

    /** @param {unknown} v @param {Set<ArrayBuffer>} out */
    const buffersOf = (v, out) => {
      if (ArrayBuffer.isView(v)) out.add(/** @type {ArrayBuffer} */ (v.buffer));
      else if (Array.isArray(v)) { for (const x of v) if (x && typeof x === 'object') buffersOf(x, out); }
      else if (v && typeof v === 'object') for (const x of Object.values(v)) if (x && typeof x === 'object') buffersOf(x, out);
    };

    /**
     * The plant from the flat parameters, as VerdantOutput.packPlant gives it: the plant,
     * the templates `sent` doesn't hold yet (added to it), the buffers to transfer.
     * @param {any} core  VerdantCore (plantKey: its VIEW_ONLY, BUILD_VERSION)
     * @param {Record<string, unknown>} flat
     * @param {Set<string>} sent
     * @returns {{ plant: PlantOutput, templates: Template[], transfer: ArrayBuffer[] }}
     */
    function generate(core, flat, sent) {
      const output = root.VerdantOutput, packParams = root.packParams;
      const t0 = Date.now();
      const packed = packParams(flat);
      const p = W.vd_alloc(packed.byteLength);
      new Float64Array(W.memory.buffer, p, packed.length).set(packed);
      const e = W.vd_generate(p, packed.length);
      W.vd_free(p);
      if (e) throw new Error('Verdant wasm: the parameters were not read (' + e + ')');
      const out = readTape();
      const ms = Date.now() - t0;
      // each template's id (its content's), then the plant's sets by id
      const ids = out.templates.map((/** @type {any} */ t) => output.templateId(t));
      /** @type {Template[]} */
      const templates = [];
      out.templates.forEach((/** @type {any} */ t, /** @type {number} */ k) => {
        const id = ids[k];
        if (sent.has(id)) return;
        sent.add(id);
        templates.push({ id, ...t });
      });
      const plant0 = out.plant;
      for (const s of plant0.instanceSets) s.template = ids[s.template];
      plant0.stats.ms = ms;
      /** @type {PlantOutput} */
      const plant = { key: output.plantKey(core, flat), ...plant0 };
      const transfer = new Set();
      buffersOf(plant, transfer);
      buffersOf(templates, transfer);
      return { plant, templates, transfer: [...transfer] };
    }
    return { generate, exports: W };
  }

  /** The module from its bytes (or a fetch Response of them).
   * @param {BufferSource | Response | Promise<Response>} src */
  async function load(src) {
    const s = await src;
    const mod = typeof Response !== 'undefined' && s instanceof Response ? await WebAssembly.compile(await s.arrayBuffer()) : await WebAssembly.compile(/** @type {BufferSource} */ (s));
    return wrap(await WebAssembly.instantiate(mod, {}));
  }
  /** The module, synchronously, from its bytes @param {BufferSource} bytes */
  const loadSync = (bytes) => wrap(new WebAssembly.Instance(new WebAssembly.Module(bytes), {}));

  root.VerdantWasm = { load, loadSync };
})(/** @type {any} */ (typeof globalThis !== 'undefined' ? globalThis : this));

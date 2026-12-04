// @ts-check
// Verdant's generator worker: answers the messages in api/verdant.d.ts with the
// prototype generator (src/verdant-core.js), its parameter structs (verdant-params.js)
// and example presets (verdant-presets.js), packed by verdant-output.js. The page runs it as new Worker('src/verdant-worker.js')
// (a standalone copy, tools/build_page.js: from a Blob of its inlined blocks); elsewhere,
// new Worker('verdant-worker.js') next to them.
// One build at a time; only the newest waiting request is kept.
//
// Engines: the JavaScript core (engine "verdant-prototype-js", the default) or the C++ core
// built as WebAssembly (engine "verdant-wasm": cpp/build.sh, then src/verdant-wasm.js reads
// its output). The wasm engine is asked for with ?engine=wasm on the worker's URL, or by
// self.VERDANT_ENGINE = 'wasm' before this script (a worker made from a Blob), the module's
// bytes then from self.VERDANT_WASM_BASE64 or else fetched from self.VERDANT_WASM_URL
// (default ../cpp/build/verdant-core.wasm). A module that doesn't load leaves the
// JavaScript engine answering (and says so on the console). The JavaScript core is loaded
// either way: the parameters' defaults, presets and flat form are its.
/** @typedef {import('../api/verdant').ToWorker} ToWorker */
/** @typedef {import('../api/verdant').FromWorker} FromWorker */
// (Core, TemplateId, GenerateOptions: the typedefs of verdant-output.js, a script loaded
// beside this one)
/** @typedef {import('./verdant-core-types').VerdantOutputModule} VerdantOutputModule */
'use strict';

(() => {
  const scope = /** @type {DedicatedWorkerGlobalScope & { VerdantCore?: Core, VerdantOutput?: VerdantOutputModule }} */ (/** @type {unknown} */ (self));
  if (!scope.VerdantCore) scope.importScripts('verdant-core.js', 'verdant-params.js', 'verdant-presets.js', 'verdant-output.js');
  const core = /** @type {Core} */ (scope.VerdantCore);
  const output = /** @type {VerdantOutputModule} */ (scope.VerdantOutput);
  const want = /** @type {any} */ (scope).VERDANT_ENGINE || new URL(scope.location.href).searchParams.get('engine') || 'js';
  /** the wasm engine, once loaded @type {{ generate: (core: Core, flat: Record<string, unknown>, sent: Set<TemplateId>) => { plant: any, templates: any[], transfer: ArrayBuffer[] } } | null} */
  let wasm = null;
  let ENGINE = 'verdant-prototype-js';
  /** @type {Promise<void>} */
  let loaded = Promise.resolve();
  if (want === 'wasm') {
    const g = /** @type {any} */ (scope);
    loaded = (async () => {
      try {
        if (!g.VerdantWasm) scope.importScripts('verdant-wasm.js');
        if (!g.packParams) scope.importScripts('../cpp/js/params-pack.js');
        const b64 = g.VERDANT_WASM_BASE64;
        const src = b64 ? Uint8Array.from(atob(b64), (c) => c.charCodeAt(0)) : fetch(g.VERDANT_WASM_URL || new URL('../cpp/build/verdant-core.wasm', scope.location.href).href);
        wasm = await g.VerdantWasm.load(src);
        ENGINE = 'verdant-wasm';
      } catch (err) {
        console.warn('Verdant: the wasm engine did not load (' + (err instanceof Error ? err.message : String(err)) + '); the JavaScript engine answers');
      }
    })();
  }

  /** @param {FromWorker} msg @param {Transferable[]} [transfer] */
  const send = (msg, transfer) => scope.postMessage(msg, transfer || []);

  /** @type {Extract<ToWorker, { type: 'generate' }> | null} */
  let waiting = null;
  let busy = false;

  // the templates this worker has sent (the receiver keeps them until it says `forget`)
  /** @type {Set<TemplateId>} */
  const sent = new Set();

  /** @param {Extract<ToWorker, { type: 'generate' }>} req */
  function build(req) {
    const opts = req.options || {};
    const id = req.id;
    try {
      // the request onto the defaults (field by field), then the generator's flat form;
      // an unknown field or a value of the wrong kind is answered `error`
      const params = { ...core.DEFAULTS, ...core.paramsToFlat(core.mergeParams(core.DEFAULT_PARAMS, req.params)) };
      const hooks = {
        onPass: (/** @type {string} */ pass, /** @type {number} */ fraction) => { if (opts.progress !== false) send({ type: 'progress', id, pass, fraction }); },
        // a new cluster pool, kept by the client for a worker that replaces this one
        onClusterPool: (/** @type {string} */ key, /** @type {unknown} */ pool) => send({ type: 'clusterPool', key, pool })
      };
      if (wasm) {
        const { plant, templates, transfer } = wasm.generate(core, params, sent);
        send({ type: 'result', id, plant, templates }, transfer);
        return;
      }
      const res = core.generatePlant(params, hooks);
      const { plant, templates, transfer } = output.packPlant(core, res, opts, sent, params);
      send({ type: 'result', id, plant, templates }, transfer);
    } catch (err) {
      send({ type: 'error', id, message: err instanceof Error ? err.message : String(err) });
    }
  }

  // Builds run from a task of their own, so a request that arrives meanwhile is
  // read before the next build starts (and replaces any request still waiting).
  function next() {
    if (busy || !waiting) return;
    const req = waiting; waiting = null; busy = true;
    build(req);
    busy = false;
    setTimeout(next, 0);
  }

  // (messages wait while the engine loads, then are read in order)
  scope.onmessage = (/** @type {MessageEvent<ToWorker>} */ e) => { loaded.then(() => receive(e.data)); };
  /** @param {ToWorker} m */
  const receive = (m) => {
    if (m.type === 'describe') {
      send({ type: 'described', id: m.id, apiVersion: 16, engine: ENGINE,
        defaults: JSON.parse(JSON.stringify(core.DEFAULT_PARAMS)), presets: JSON.parse(JSON.stringify(core.PRESET_PARAMS)) });
    } else if (m.type === 'generate') {
      if (waiting) send({ type: 'cancelled', id: waiting.id });
      waiting = m;
      setTimeout(next, 0);
    } else if (m.type === 'cancel') {
      if (waiting && waiting.id === m.id) { send({ type: 'cancelled', id: m.id }); waiting = null; }
    } else if (m.type === 'forget') {
      for (const tid of m.ids) sent.delete(tid);
    } else if (m.type === 'clusterPools') {
      for (const p of m.pools) core.adoptClusterPool(p.key, p.pool);
    }
  };
  loaded.then(() => send({ type: 'ready', apiVersion: 16, engine: ENGINE }));
})();

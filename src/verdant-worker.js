// @ts-check
// Verdant's generator worker: answers the messages in api/verdant.d.ts with the C++ core
// built as WebAssembly (cpp/build.sh: cpp/build/verdant-core.wasm; src/verdant-wasm.js
// reads its output back), the parameter structs (verdant-params.js) and example presets
// (verdant-presets.js). The page runs it as new Worker('src/verdant-worker.js') (a
// standalone copy, tools/build_page.js: from a Blob of its inlined blocks, the module's
// bytes in self.VERDANT_WASM_BASE64); elsewhere, new Worker('verdant-worker.js') next to
// them, the module fetched from self.VERDANT_WASM_URL (default
// ../cpp/build/verdant-core.wasm). A module that doesn't load answers every build `error`.
// One build at a time; only the newest waiting request is kept.
/** @typedef {import('../api/verdant').ToWorker} ToWorker */
/** @typedef {import('../api/verdant').FromWorker} FromWorker */
// (Core, TemplateId: the typedefs of verdant-output.js, a script loaded beside this one)
'use strict';

(() => {
  const scope = /** @type {DedicatedWorkerGlobalScope & { VerdantCore?: Core }} */ (/** @type {unknown} */ (self));
  const g = /** @type {any} */ (scope);
  // (verdant-core.js for now only for the parameters' defaults and the build version;
  // verdant-output.js for the template ids and the plant key)
  if (!scope.VerdantCore) scope.importScripts('verdant-core.js', 'verdant-params.js', 'verdant-presets.js', 'verdant-output.js');
  if (!g.VerdantWasm) scope.importScripts('verdant-wasm.js');
  if (!g.packParams) scope.importScripts('../cpp/js/params-pack.js');
  const core = /** @type {Core} */ (scope.VerdantCore);
  const ENGINE = 'verdant-wasm';
  /** the module, once loaded @type {any} */
  let wasm = null;
  /** why it didn't load @type {string | null} */
  let failed = null;
  const loaded = (async () => {
    try {
      const b64 = g.VERDANT_WASM_BASE64;
      const src = b64 ? Uint8Array.from(atob(b64), (c) => c.charCodeAt(0)) : fetch(g.VERDANT_WASM_URL || new URL('../cpp/build/verdant-core.wasm', scope.location.href).href);
      wasm = await g.VerdantWasm.load(src);
    } catch (err) {
      failed = err instanceof Error ? err.message : String(err);
      console.warn('Verdant: the generator module did not load (' + failed + ')');
    }
  })();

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
      if (!wasm) throw new Error('the generator module did not load: ' + failed);
      const hooks = {
        // (sent as it happens: the build runs on, the page hears each pass)
        onPass: (/** @type {string} */ pass, /** @type {number} */ fraction) => { if (opts.progress !== false) send({ type: 'progress', id, pass, fraction }); },
        // a new cluster pool (its bytes), kept by the client for a worker that replaces this one
        onClusterPool: (/** @type {string} */ key, /** @type {ArrayBuffer} */ pool) => send({ type: 'clusterPool', key, pool }, [pool])
      };
      const { plant, templates, transfer } = wasm.generate(core, params, sent, hooks);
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
      if (wasm) for (const p of m.pools) wasm.adoptPool(p.key, p.pool);
    }
  };
  send({ type: 'ready', apiVersion: 16, engine: ENGINE });
})();

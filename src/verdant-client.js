// @ts-check
// VerdantClient: the page's (or a game's) side of the generator worker
// (src/verdant-worker.js; messages in api/verdant.d.ts). Promises per request; at most
// one build in the worker and one waiting here, the newest. A build that a newer request
// has replaced is abandoned once it has run abandonAfterMs (the worker is restarted:
// neither engine can stop mid-build), so dragging a slider over a slow plant builds the
// value it is let go at, while a quick plant keeps up live.
//
// Templates (the shapes instance sets place) arrive once, in the result of the first
// plant that uses them; the client keeps them (template(id)) until forget(ids).
/** @typedef {import('../api/verdant').ToWorker} ToWorker */
/** @typedef {import('../api/verdant').FromWorker} FromWorker */
/** @typedef {import('../api/verdant').ParamsPatch} ParamsPatch */
/** @typedef {import('../api/verdant').PlantOutput} PlantOutput */
/** @typedef {import('../api/verdant').GenerateOptions} GenerateOptions */
/** @typedef {import('../api/verdant').Described} Described */
/** @typedef {import('../api/verdant').Template} Template */
/** @typedef {import('../api/verdant').TemplateId} TemplateId */
'use strict';

/**
 * @typedef {object} GenerateRequest
 * @property {ParamsPatch} params  only what differs from the defaults is needed
 * @property {GenerateOptions} [options]
 * @property {(pass: string, fraction: number) => void} [onProgress]
 */
/**
 * @typedef {object} Pending
 * @property {number} id
 * @property {GenerateRequest} req
 * @property {(p: PlantOutput) => void} resolve
 * @property {(e: Error) => void} reject
 * @property {number} [startedAt]
 */

/** Rejection of a request that a newer one replaced (or that cancelAll dropped). */
class VerdantCancelled extends Error {
  constructor() { super('replaced by a newer request'); this.name = 'VerdantCancelled'; }
}

class VerdantClient {
  /**
   * @param {() => Worker} makeWorker  makes a worker running verdant-worker.js
   * @param {{ abandonAfterMs?: number }} [opts]
   */
  constructor(makeWorker, opts) {
    this.makeWorker = makeWorker;
    this.abandonAfterMs = opts && opts.abandonAfterMs != null ? opts.abandonAfterMs : 300;
    this.nextId = 1;
    /** @type {Pending | null} */ this.running = null;
    /** @type {Pending | null} */ this.waiting = null;
    /** @type {Map<number, { resolve: (d: Described) => void, reject: (e: Error) => void }>} */
    this.describes = new Map();
    /** @type {ReturnType<typeof setTimeout> | null} */ this.abandonTimer = null;
    /** @type {Map<TemplateId, Template>} */ this.templates = new Map();
    // forgotten while a build ran: that build's result may still use them (the worker
    // reads the forget after it), so they go when it has settled
    /** @type {TemplateId[]} */ this.forgetLater = [];
    // twig-cluster pools the worker built (the last three): a replacement worker gets
    // them, so abandoning a build doesn't cost the next one its pool
    /** @type {Map<string, unknown>} */ this.clusterPools = new Map();
    /** @type {Worker} */ this.worker = this.spawn();
  }

  /** True while a build is running or waiting. */
  get busy() { return !!(this.running || this.waiting); }

  /** The engine, its defaults and the example presets. @returns {Promise<Described>} */
  describe() {
    const id = this.nextId++;
    return new Promise((resolve, reject) => {
      this.describes.set(id, { resolve, reject });
      this.post({ type: 'describe', id });
    });
  }

  /** Builds a plant; rejects with VerdantCancelled if a newer request replaces it.
   * @param {GenerateRequest} req @returns {Promise<PlantOutput>} */
  generate(req) {
    return new Promise((resolve, reject) => {
      /** @type {Pending} */
      const p = { id: this.nextId++, req, resolve, reject };
      if (!this.running) { this.start(p); return; }
      if (this.waiting) this.waiting.reject(new VerdantCancelled());
      this.waiting = p;
      this.scheduleAbandon();
    });
  }

  /** A template a plant's instance sets refer to (kept until forget).
   * @param {TemplateId} id @returns {Template | undefined} */
  template(id) { return this.templates.get(id); }

  /** Drops templates the page no longer needs; a later plant that uses one gets it again.
   * @param {TemplateId[]} ids */
  forget(ids) {
    if (!ids.length) return;
    this.post({ type: 'forget', ids: ids.slice() });
    if (this.running) this.forgetLater.push(...ids);
    else for (const id of ids) this.templates.delete(id);
  }

  /** Drops the waiting request and abandons the running build. */
  cancelAll() {
    if (this.waiting) { this.waiting.reject(new VerdantCancelled()); this.waiting = null; }
    if (this.running) { this.running.reject(new VerdantCancelled()); this.running = null; this.restart(); }
  }

  terminate() {
    this.cancelAll();
    this.worker.terminate();
  }

  // ---- internals ----

  /** @returns {Worker} */
  spawn() {
    const w = this.makeWorker();
    w.onmessage = (/** @type {MessageEvent<FromWorker>} */ e) => this.receive(e.data);
    // a worker that dies (a script error; a build that ran out of memory) fails what it
    // held and is replaced
    w.onerror = (e) => { e.preventDefault(); this.died('the generator stopped: ' + (e.message || 'out of memory?')); };
    return w;
  }

  /** @param {string} why */
  died(why) {
    const r = this.running; this.running = null;
    for (const d of this.describes.values()) d.reject(new Error(why));
    this.describes.clear();
    this.restart();
    if (r) r.reject(new Error(why));
    this.startWaiting();
  }

  restart() {
    this.worker.terminate();
    this.worker = this.spawn();
    if (this.clusterPools.size) this.post({ type: 'clusterPools', pools: [...this.clusterPools].map(([key, pool]) => ({ key, pool })) });
    // the new worker has sent nothing: it sends every template again
    this.settleForgets();
  }

  settleForgets() {
    for (const id of this.forgetLater) this.templates.delete(id);
    this.forgetLater = [];
  }

  /** @param {ToWorker} msg */
  post(msg) { this.worker.postMessage(msg); }

  /** @param {Pending} p */
  start(p) {
    this.running = p;
    p.startedAt = Date.now();
    /** @type {ToWorker} */
    const msg = { type: 'generate', id: p.id, params: p.req.params };
    if (p.req.options) msg.options = p.req.options;
    this.post(msg);
  }

  startWaiting() {
    if (this.running || !this.waiting) return;
    const p = this.waiting; this.waiting = null;
    this.start(p);
  }

  // A running build that a waiting request has replaced is abandoned at abandonAfterMs
  scheduleAbandon() {
    if (this.abandonTimer || !this.running || this.running.startedAt == null) return;
    const left = this.running.startedAt + this.abandonAfterMs - Date.now();
    this.abandonTimer = setTimeout(() => {
      this.abandonTimer = null;
      if (!this.running || !this.waiting) return;
      if (Date.now() - /** @type {number} */ (this.running.startedAt) < this.abandonAfterMs) { this.scheduleAbandon(); return; }
      const r = this.running; this.running = null;
      r.reject(new VerdantCancelled());
      this.restart();
      this.startWaiting();
    }, Math.max(0, left));
  }

  /** @param {FromWorker} m */
  receive(m) {
    if (m.type === 'ready') return;
    if (m.type === 'described') {
      const d = this.describes.get(m.id); if (!d) return;
      this.describes.delete(m.id);
      d.resolve({ apiVersion: m.apiVersion, engine: m.engine, defaults: m.defaults, presets: m.presets });
      return;
    }
    if (m.type === 'clusterPool') {
      this.clusterPools.delete(m.key);
      this.clusterPools.set(m.key, m.pool);
      while (this.clusterPools.size > 3) this.clusterPools.delete(/** @type {string} */ (this.clusterPools.keys().next().value));
      return;
    }
    // kept from every result, even one no longer wanted: the worker counts them as sent
    if (m.type === 'result') for (const t of m.templates) this.templates.set(t.id, t);
    const r = this.running;
    if (!r || m.id !== r.id) return;   // from an abandoned build
    if (m.type === 'progress') { if (r.req.onProgress) r.req.onProgress(m.pass, m.fraction); return; }
    this.running = null;
    this.settleForgets();
    if (this.abandonTimer) { clearTimeout(this.abandonTimer); this.abandonTimer = null; }
    if (m.type === 'result') r.resolve(m.plant);
    else if (m.type === 'error') r.reject(new Error(m.message));
    else r.reject(new VerdantCancelled());
    this.startWaiting();
  }
}

/** @type {any} */ (globalThis).VerdantClient = VerdantClient;
/** @type {any} */ (globalThis).VerdantCancelled = VerdantCancelled;

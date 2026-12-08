// The wasm module and its scripts in node, for the tools and tests: from the repository
// (build cpp/ first) or from a page (index.html, or a standalone copy from tools/BuildPage.js).
//
//   const V = require('./VerdantNode.js').load(htmlOrNull);
//   V.flat('oak', { ontogenyAge: 0.5 })   the preset's flat parameters, keys set on top
//   V.build(flat, hooks)                  { plant, templates (a Map by id) }
//   V.params, V.output, V.core            VerdantParams, VerdantOutput, the module
//                                         (src/VerdantWasm.js: generate, form, materials)
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm');
const { scripts } = require('./PageJs.js');

const root = path.join(__dirname, '..');
const FILES = { 'VerdantConstants': 'cpp/build/generated/js/VerdantConstants.js', 'VerdantParams': 'src/VerdantParams.js', 'VerdantPresets': 'cpp/build/generated/js/VerdantPresets.js', 'VerdantOutput': 'src/VerdantOutput.js', 'ParamsPack': 'cpp/build/generated/js/ParamsPack.js', 'VerdantWasm': 'src/VerdantWasm.js' };

function load(html) {
  const ctx = vm.createContext({ console, Math, Date, performance, WebAssembly, TextEncoder, atob });
  ctx.globalThis = ctx; ctx.self = ctx;
  let bytes;
  if (html) {
    const S = scripts(html), by = (n) => S.find((x) => x.name === n);
    for (const name of Object.keys(FILES)) {
      const s = by(name);
      if (!s) throw new Error(html + ': no ' + name + ' (a page from before the C++ core?)');
      vm.runInContext(s.text, ctx, { filename: name });
    }
    const bin = by('verdant-wasm-bin');
    bytes = bin ? Buffer.from(bin.text.trim(), 'base64') : fs.readFileSync(path.join(path.dirname(html), 'cpp', 'build', 'verdant-core.wasm'));
  } else {
    for (const f of Object.values(FILES)) vm.runInContext(fs.readFileSync(path.join(root, f), 'utf8'), ctx, { filename: f });
    bytes = fs.readFileSync(path.join(root, 'cpp', 'build', 'verdant-core.wasm'));
  }
  const P = ctx.VerdantParams, core = ctx.VerdantWasm.loadSync(bytes);
  /** the preset's flat parameters with `over` on top @param {string} name @param {Record<string, unknown>} [over] */
  const flat = (name, over) => {
    if (!P.PRESET_PARAMS[name]) throw new Error('no preset ' + name + '; presets: ' + Object.keys(P.PRESET_PARAMS).join(' '));
    return { ...P.DEFAULTS, ...P.paramsToFlat(P.mergeParams(P.DEFAULT_PARAMS, P.PRESET_PARAMS[name])), ...(over || {}) };
  };
  const build = (f, hooks) => {
    const { plant, templates } = core.generate(f, new Set(), hooks);
    return { plant, templates: new Map(templates.map((t) => [t.id, t])) };
  };
  // (src/VerdantMesh.js finds it here, as on the page)
  globalThis.VerdantOutput = ctx.VerdantOutput;
  return { params: P, output: ctx.VerdantOutput, core, flat, build, pack: ctx.packParams, presets: Object.keys(P.PRESET_PARAMS), bytes };
}

// command-line "k=v" pairs as an object; values parsed as JSON where they parse
function overrides(list) {
  const o = {};
  for (const kv of list) {
    const i = kv.indexOf('=');
    const k = kv.slice(0, i), v = kv.slice(i + 1);
    try { o[k] = JSON.parse(v); } catch { o[k] = v; }
  }
  return o;
}

module.exports = { load, overrides };

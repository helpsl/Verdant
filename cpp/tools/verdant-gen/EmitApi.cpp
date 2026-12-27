// A definition's functions and events (a library's interface) as a C header, TypeScript
// declarations, a JavaScript module that calls the WebAssembly build the same way (with a
// client of the worker), and the worker: each function is a C function, a module function
// and a worker message, with the same arguments.
#include <map>
#include <set>
#include <stdexcept>

#include "Emit.hpp"

namespace verdant::gen {

namespace {

using Kind = TypeRef::Kind;

std::string Banner(const Definition& definition, const std::string& comment) {
  std::string out = comment + " Generated from " + definition.sourceName + " by verdant-gen. Do not modify: edit the definition\n" + comment + " and rebuild.\n";
  if (!definition.fileDoc.empty()) {
    out += comment + "\n";
    for (const std::string& line : definition.fileDoc) out += line.empty() ? comment + "\n" : comment + " " + line + "\n";
  }
  return out;
}

std::string JsDoc(const Doc& doc, const std::string& indent) {
  if (doc.empty()) return "";
  std::string out = indent + "/** " + doc[0];
  for (size_t i = 1; i < doc.size(); i++) out += "\n" + indent + " *" + (doc[i].empty() ? "" : " " + doc[i]);
  return out + " */\n";
}

std::string CComment(const Doc& doc) {
  if (doc.empty()) return "";
  std::string out = "/* " + doc[0];
  for (size_t i = 1; i < doc.size(); i++) out += "\n *" + (doc[i].empty() ? "" : " " + doc[i]);
  return out + " */\n";
}

std::string Lower(std::string name) {
  if (!name.empty()) name[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
  return name;
}

// A function's or event's arguments, every language's way.
std::string CArguments(const std::vector<Argument>& arguments) {
  std::string out;
  for (const Argument& argument : arguments) {
    if (!out.empty()) out += ", ";
    const TypeRef& type = argument.type;
    switch (type.kind) {
    case Kind::Scalar:
      out += (type.name == "bool" ? "int " : type.name == "u32" ? "uint32_t "
                                                                : "double ") +
             argument.name;
      break;
    case Kind::Hash:
      out += "uint64_t " + argument.name;
      break;
    case Kind::String:
    case Kind::Json:
      out += "const char* " + argument.name + ", uint32_t " + argument.name + "Length";
      break;
    case Kind::Bytes:
      out += "const uint8_t* " + argument.name + ", uint32_t " + argument.name + "Length";
      break;
    case Kind::List:
      out += "const uint64_t* " + argument.name + ", uint32_t " + argument.name + "Count";
      break;
    default:
      throw std::logic_error("an argument of another kind");
    }
  }
  return out;
}

const TypeRef& Unwrapped(const TypeRef& type) { return type.kind == Kind::Optional ? *type.element : type; }

std::string TsArgument(const Argument& argument, bool event) {
  const TypeRef& type = argument.type;
  switch (type.kind) {
  case Kind::Scalar:
    return type.name == "bool" ? "boolean" : "number";
  case Kind::Hash:
    return type.alias.empty() ? "string" : type.alias;
  case Kind::String:
    return "string";
  case Kind::Json:
    return (argument.tsType.empty() ? "unknown" : argument.tsType) + " | string";
  case Kind::Bytes:
    return event ? "ArrayBuffer" : "ArrayBuffer | ArrayBufferView";
  case Kind::List:
    return "readonly " + (type.element->alias.empty() ? std::string("string") : type.element->alias) + "[]";
  default:
    throw std::logic_error("an argument of another kind");
  }
}

std::string TsResult(const Function& function) {
  if (!function.result) return "void";
  const TypeRef& type = Unwrapped(*function.result);
  std::string out;
  if (type.kind == Kind::Record)
    out = type.name;
  else if (type.kind == Kind::Scalar)
    out = type.name == "bool" ? "boolean" : "number";
  else if (type.kind == Kind::Json)
    out = function.tsResult.empty() ? "unknown" : function.tsResult;
  else
    out = "Float32Array";
  return function.result->kind == Kind::Optional ? out + " | null" : out;
}

// What a result is, said in C.
std::string CReturns(const Definition& definition, const Function& function) {
  if (!function.result) return "";
  const bool optional = function.result->kind == Kind::Optional;
  const TypeRef& type = Unwrapped(*function.result);
  const std::string failing = optional ? "null when there is none or on an error (VerdantError says which)" : "null on an error (VerdantError says why)";
  if (type.kind == Kind::Record) return "Returns a block whose root is a " + definition.prefix + type.name + ", valid until the next call; " + failing + ".";
  if (type.kind == Kind::Json) return "Returns *length bytes of JSON, not zero-terminated, valid until the next call; " + failing + ".";
  if (type.kind == Kind::List) return "Returns *count floats, valid until the next call; " + failing + ".";
  return "";
}

std::string CResultType(const Function& function) {
  if (!function.result) return "void";
  const TypeRef& type = Unwrapped(*function.result);
  if (type.kind == Kind::Record) return "const VerdantBlock*";
  if (type.kind == Kind::Json) return "const char*";
  if (type.kind == Kind::List) return "const float*";
  return type.name == "bool" ? "int" : "uint32_t";
}

std::string COutArgument(const Function& function) {
  if (!function.result) return "";
  const TypeRef& type = Unwrapped(*function.result);
  if (type.kind == Kind::Json) return "uint32_t* length";
  if (type.kind == Kind::List) return "uint32_t* count";
  return "";
}

// the imported definitions' TypeScript names used here, by module
std::map<std::string, std::set<std::string>> TsImports(const Definition& definition) {
  std::map<std::string, std::set<std::string>> imports;
  const auto use = [&](const std::string& name) {
    for (const Import& imported : definition.imports) {
      if (!imported.tsModule.empty() && imported.definition->declaring(name)) imports[imported.tsModule].insert(name);
    }
  };
  for (const Function& function : definition.functions) {
    for (const Argument& argument : function.arguments) {
      const TypeRef& type = argument.type.kind == Kind::List ? *argument.type.element : argument.type;
      if (!type.alias.empty()) use(type.alias);
    }
    if (function.result && Unwrapped(*function.result).kind == Kind::Record) use(Unwrapped(*function.result).name);
  }
  return imports;
}

std::string Quoted(const std::string& text) { return "'" + text + "'"; }

} // namespace

// ---- C

std::string EmitApiC(const Definition& definition) {
  const std::string& P = definition.prefix;
  std::string out = Banner(definition, "//");
  out += "//\n// Not thread-safe: one caller at a time per library instance.\n";
  out += "#pragma once\n\n#include <stdint.h>\n\n";
  for (const Import& imported : definition.imports) {
    if (!imported.cHeader.empty()) out += "#include \"" + imported.cHeader + "\"\n";
  }
  out += "\n";
  for (const Constant& constant : definition.constants) {
    if (!constant.doc.empty()) out += CComment({constant.doc[0] + " (" + constant.name + " in TypeScript and JavaScript.)"});
    out += "#define " + UpperSnakeName(P) + "_" + constant.name + " " + constant.value + "\n";
  }
  out += "\n#ifdef __cplusplus\nextern \"C\" {\n#endif\n\n";
  out += "/* Memory the host writes inputs into (in WebAssembly, the module's linear memory). */\n";
  out += "void* " + P + "Alloc(uint32_t bytes);\nvoid " + P + "Free(void* memory);\n";
  out += "/* Why the last call that failed did: *length bytes of UTF-8, not zero-terminated; none after a\n * call that didn't. */\n";
  out += "const char* " + P + "Error(uint32_t* length);\n";
  out += "/* Frees the last call's output. */\nvoid " + P + "OutputFree(void);\n";
  out += "/* The last call's output block in parts: part index's *bytes, null past the last. Each but the last\n * holds " + UpperSnakeName(P) + "_PART_BYTES; a block in more than one is read once joined. */\n";
  out += "const uint8_t* " + P + "OutputPart(uint32_t index, uint32_t* bytes);\n\n";
  if (!definition.events.empty()) {
    for (const Event& event : definition.events) {
      out += CComment(event.doc);
      out += "typedef void (*" + P + event.name + "Callback)(void* user" + (event.arguments.empty() ? "" : ", " + CArguments(event.arguments)) + ");\n";
    }
    std::string arguments;
    std::string names;
    for (const Event& event : definition.events) {
      arguments += P + event.name + "Callback on" + event.name + ", ";
      names += std::string(names.empty() ? "" : ", ") + "on" + event.name;
    }
    out += "/* What the host hears while a function runs: a native library calls these (each may be\n * null, and user is passed back). The WebAssembly module imports them instead, as env.";
    out += P + "On<Event> with the same arguments but user. */\n";
    out += "void " + P + "SetEvents(" + arguments + "void* user);\n\n";
  }
  for (const Function& function : definition.functions) {
    Doc doc = function.doc;
    const std::string returns = CReturns(definition, function);
    if (!returns.empty()) doc.push_back(returns);
    if (!function.events.empty()) {
      std::string events;
      for (const std::string& event : function.events) events += std::string(events.empty() ? "" : ", ") + event;
      doc.push_back("Events: " + events + ".");
    }
    out += CComment(doc);
    std::string arguments = CArguments(function.arguments);
    const std::string outArgument = COutArgument(function);
    if (!outArgument.empty()) arguments += (arguments.empty() ? "" : ", ") + outArgument;
    out += CResultType(function) + " " + P + function.name + "(" + (arguments.empty() ? "void" : arguments) + ");\n";
  }
  out += "\n#ifdef __cplusplus\n}\n#endif\n";
  return out;
}

// ---- TypeScript

std::string EmitApiTs(const Definition& definition) {
  std::string out = Banner(definition, "//") + "\n";
  for (const auto& [module, names] : TsImports(definition)) {
    std::string list;
    for (const std::string& name : names) list += std::string(list.empty() ? "" : ", ") + name;
    out += "import type { " + list + " } from " + Quoted(module) + ";\n";
  }
  for (const Import& imported : definition.imports) {
    if (!imported.tsModule.empty()) out += "export * from " + Quoted(imported.tsModule) + ";\n";
  }
  for (const TsBlock& block : definition.tsBlocks) out += "\n" + block.text;
  for (const Constant& constant : definition.constants) {
    out += "\n" + JsDoc(constant.doc, "");
    out += "export declare const " + constant.name + ": " + constant.value + ";\n";
  }
  out += "export type ApiVersion = typeof API_VERSION;\n";

  for (const Event& event : definition.events) {
    out += "\n" + JsDoc(event.doc, "");
    std::string arguments;
    for (const Argument& argument : event.arguments) arguments += std::string(arguments.empty() ? "" : ", ") + argument.name + ": " + TsArgument(argument, true);
    out += "export type " + event.name + "Handler = (" + arguments + ") => void;\n";
  }
  const auto eventsType = [](const Function& function) {
    std::string members;
    for (const std::string& event : function.events) members += std::string(members.empty() ? "" : "; ") + Lower(event) + "?: " + event + "Handler";
    return "{ " + members + " }";
  };
  const auto parameters = [&](const Function& function) {
    std::string out;
    for (const Argument& argument : function.arguments) out += std::string(out.empty() ? "" : ", ") + argument.name + (argument.initial ? "?: " : ": ") + TsArgument(argument, false);
    if (!function.events.empty()) out += std::string(out.empty() ? "" : ", ") + "on?: " + eventsType(function);
    return out;
  };

  out += "\n/** The WebAssembly module, loaded in this thread: each function as Verdant.h declares it. */\n";
  out += "export interface " + definition.prefix + "Module {\n";
  for (const Function& function : definition.functions) {
    out += JsDoc(function.doc, "  ");
    out += "  " + Lower(function.name) + "(" + parameters(function) + "): " + TsResult(function) + ";\n";
  }
  out += "}\n";
  out += "/** What load takes: the module's bytes, a compiled module, or a fetch of it. */\n";
  out += "export type WasmSource = BufferSource | WebAssembly.Module | Response | PromiseLike<Response>;\n";
  out += "/** Loads the module (verdant-core.wasm). */\n";
  out += "export declare function load(source: WasmSource): Promise<" + definition.prefix + "Module>;\n";

  out += "\n/** A worker running the module (VerdantWorker.mjs): each function but the module's own\n * (forms) as a call answered later. A call to a @latest function waiting behind another\n * replaces the one waiting before it, which is cancelled. */\n";
  out += "export declare class " + definition.prefix + "Client {\n";
  out += "  /** The worker (new Worker(new URL('@helpsl/verdant/worker', import.meta.url), { type: 'module' })). */\n";
  out += "  constructor(worker: Worker);\n";
  out += "  /** Settles once the module has loaded: its API version, or why it did not load. */\n";
  out += "  readonly ready: Promise<ApiVersion>;\n";
  for (const Function& function : definition.functions) {
    if (function.local) continue;
    out += JsDoc(function.doc, "  ");
    out += "  " + Lower(function.name) + "(" + parameters(function) + "): Promise<" + TsResult(function) + ">;\n";
  }
  out += "  /** Drops a call still waiting; it rejects with CancelledError. One already running runs on\n   * (the module doesn't yield mid-call): to abandon it, terminate the worker. */\n";
  out += "  cancel(call: Promise<unknown>): void;\n";
  out += "  terminate(): void;\n}\n";
  out += "/** A call cancelled, or replaced by a newer one. */\nexport declare class CancelledError extends Error {}\n";

  out += "\n/** Client → worker: a function's name and its arguments, by name. `id`s are the sender's,\n * echoed in the replies. */\n";
  out += "export type ToWorker =\n";
  for (const Function& function : definition.functions) {
    if (function.local) continue;
    std::string members = "type: " + Quoted(Lower(function.name)) + "; id: number";
    for (const Argument& argument : function.arguments) members += "; " + argument.name + (argument.initial ? "?: " : ": ") + TsArgument(argument, false);
    out += "  | { " + members + " }\n";
  }
  out += "  | { type: 'cancel'; id: number };\n";
  out += "/** Worker → client. A call is answered `return` (a block's root as its ArrayBuffer, read by\n * PlantOutput.mjs's readers), `error` or `cancelled`; its events come before. */\n";
  out += "export type FromWorker =\n  | { type: 'ready'; apiVersion: ApiVersion }\n  | { type: 'loadFailed'; message: string }\n";
  out += "  | { type: 'return'; id: number; value: unknown }\n  | { type: 'error'; id: number; message: string }\n  | { type: 'cancelled'; id: number }";
  for (const Event& event : definition.events) {
    std::string members = "type: " + Quoted(Lower(event.name)) + "; id: number";
    for (const Argument& argument : event.arguments) members += "; " + argument.name + ": " + TsArgument(argument, true);
    out += "\n  | { " + members + " }";
  }
  out += ";\n";
  return out;
}

// ---- JavaScript: the module and the client

std::string EmitApiJs(const Definition& definition) {
  const std::string& P = definition.prefix;
  std::string out = Banner(definition, "//") + "\n";
  std::string readersModule;
  for (const Import& imported : definition.imports) {
    if (!imported.tsModule.empty()) {
      out += "export * from " + Quoted(imported.tsModule + ".mjs") + ";\n";
      readersModule = imported.tsModule + ".mjs";
    }
  }
  std::set<std::string> roots;
  for (const Function& function : definition.functions) {
    if (function.result && Unwrapped(*function.result).kind == Kind::Record) roots.insert(Unwrapped(*function.result).name);
  }
  if (!roots.empty()) {
    std::string list;
    for (const std::string& root : roots) list += std::string(list.empty() ? "" : ", ") + "read" + root;
    out += "import { " + list + " } from " + Quoted(readersModule) + ";\n";
  }
  out += "\n";
  for (const Constant& constant : definition.constants) out += "export const " + constant.name + " = " + constant.value + ";\n";
  out += R"js(
// JSON as JSON.stringify writes it, but -0 keeps its sign (the same plant, bit for bit)
function jsonOf(value) {
  if (typeof value === 'number') return Object.is(value, -0) ? '-0' : Number.isFinite(value) ? String(value) : 'null';
  if (Array.isArray(value)) return '[' + value.map((item) => jsonOf(item === undefined ? null : item)).join(',') + ']';
  if (value !== null && typeof value === 'object') {
    return '{' + Object.entries(value).filter(([, member]) => member !== undefined).map(([name, member]) => JSON.stringify(name) + ':' + jsonOf(member)).join(',') + '}';
  }
  return JSON.stringify(value === undefined ? null : value);
}
const hexOf = (key) => BigInt.asUintN(64, key).toString(16).padStart(16, '0');
const keyOf = (hex) => BigInt.asUintN(64, BigInt('0x' + hex));
const encoder = new TextEncoder(), decoder = new TextDecoder();

async function instantiate(source, imports) {
  if (source instanceof WebAssembly.Module) return WebAssembly.instantiate(source, imports);
  const resolved = await source;
  if (typeof Response !== 'undefined' && resolved instanceof Response) {
    if (!resolved.ok) throw new Error('verdant-core.wasm: ' + resolved.status + ' ' + resolved.statusText);
    if (WebAssembly.instantiateStreaming && resolved.headers.get('content-type') === 'application/wasm') return (await WebAssembly.instantiateStreaming(resolved, imports)).instance;
    return (await WebAssembly.instantiate(await resolved.arrayBuffer(), imports)).instance;
  }
  return (await WebAssembly.instantiate(resolved, imports)).instance;
}

/** The module, its functions as Verdant.h's. raw: a block comes back as its ArrayBuffer (the worker's way). */
export async function load(source, { raw = false } = {}) {
  let on = null; // the running call's handlers
  let W = null;
  const bytesAt = (pointer, length) => new Uint8Array(W.memory.buffer, pointer >>> 0, length >>> 0);
  const env = {
)js";
  for (const Event& event : definition.events) {
    std::string parameters;
    std::string values;
    for (const Argument& argument : event.arguments) {
      const Kind kind = argument.type.kind;
      if (kind == Kind::String || kind == Kind::Bytes) {
        parameters += std::string(parameters.empty() ? "" : ", ") + argument.name + ", " + argument.name + "Length";
        values += std::string(values.empty() ? "" : ", ") +
                  (kind == Kind::String ? "decoder.decode(bytesAt(" + argument.name + ", " + argument.name + "Length))" : "bytesAt(" + argument.name + ", " + argument.name + "Length).slice().buffer");
      } else {
        parameters += std::string(parameters.empty() ? "" : ", ") + argument.name;
        values += std::string(values.empty() ? "" : ", ") + (kind == Kind::Hash ? "hexOf(" + argument.name + ")" : argument.name);
      }
    }
    out += "    " + P + "On" + event.name + "(" + parameters + ") { const handler = on && on." + Lower(event.name) + "; if (handler) handler(" + values + "); },\n";
  }
  out += R"js(  };
  W = (await instantiate(source, { env })).exports;
  if (W._initialize) W._initialize();
  const scratch = W.VerdantAlloc(8) >>> 0;
  const word = () => new Uint32Array(W.memory.buffer, scratch, 1)[0];
  const put = (bytes) => {
    const pointer = W.VerdantAlloc(bytes.byteLength) >>> 0;
    new Uint8Array(W.memory.buffer, pointer, bytes.byteLength).set(bytes);
    return pointer;
  };
  const viewOf = (bytes) => (ArrayBuffer.isView(bytes) ? new Uint8Array(bytes.buffer, bytes.byteOffset, bytes.byteLength) : new Uint8Array(bytes));
  const keysOf = (ids) => new Uint8Array(BigUint64Array.from(ids, keyOf).buffer);
  const error = () => {
    const pointer = W.VerdantError(scratch) >>> 0, length = word();
    return length ? decoder.decode(bytesAt(pointer, length)) : '';
  };
  const failed = (name) => {
    const why = error();
    if (why) throw new Error('Verdant ' + name + ': ' + why);
    return null;
  };
  const block = (pointer, read, name, optional) => {
    if (!pointer) return optional ? failed(name) : (failed(name), (() => { throw new Error('Verdant ' + name + ': no result'); })());
    const byteCount = new Uint32Array(W.memory.buffer, pointer, 1)[0];
    // (joined from its parts: a large block is never one span of the module's memory)
    const copy = new ArrayBuffer(byteCount), joined = new Uint8Array(copy);
    for (let index = 0, at = 0; at < byteCount; index++) {
      const part = W.VerdantOutputPart(index, scratch) >>> 0, length = word();
      joined.set(bytesAt(part, length), at);
      at += length;
    }
    W.VerdantOutputFree();
    return raw ? copy : read(copy);
  };
  return {
)js";
  for (const Function& function : definition.functions) {
    std::string parameters;
    for (const Argument& argument : function.arguments) {
      parameters += std::string(parameters.empty() ? "" : ", ") + argument.name;
      if (argument.initial) parameters += " = " + (argument.initial == "[]" ? std::string("[]") : *argument.initial);
    }
    if (!function.events.empty()) parameters += std::string(parameters.empty() ? "" : ", ") + "handlers = null";
    out += "    " + Lower(function.name) + "(" + parameters + ") {\n";
    std::string call;
    std::string frees;
    for (const Argument& argument : function.arguments) {
      const std::string& name = argument.name;
      switch (argument.type.kind) {
      case Kind::Scalar:
        call += std::string(call.empty() ? "" : ", ") + (argument.type.name == "bool" ? "(" + name + " ? 1 : 0)" : name);
        break;
      case Kind::Hash:
        call += std::string(call.empty() ? "" : ", ") + "keyOf(" + name + ")";
        break;
      case Kind::Json:
        out += "      const " + name + "Bytes = encoder.encode(typeof " + name + " === 'string' ? " + name + " : jsonOf(" + name + "));\n";
        out += "      const " + name + "At = put(" + name + "Bytes);\n";
        call += std::string(call.empty() ? "" : ", ") + name + "At, " + name + "Bytes.length";
        frees += "W.VerdantFree(" + name + "At); ";
        break;
      case Kind::Bytes:
        out += "      const " + name + "Bytes = viewOf(" + name + "), " + name + "At = put(" + name + "Bytes);\n";
        call += std::string(call.empty() ? "" : ", ") + name + "At, " + name + "Bytes.length";
        frees += "W.VerdantFree(" + name + "At); ";
        break;
      case Kind::List:
        out += "      const " + name + "Bytes = keysOf(" + name + "), " + name + "At = put(" + name + "Bytes);\n";
        call += std::string(call.empty() ? "" : ", ") + name + "At, " + name + ".length";
        frees += "W.VerdantFree(" + name + "At); ";
        break;
      default:
        throw std::logic_error("an argument of another kind");
      }
    }
    const std::string outArgument = COutArgument(function);
    if (!outArgument.empty()) call += std::string(call.empty() ? "" : ", ") + "scratch";
    const std::string invoke = "W." + P + function.name + "(" + call + ")";
    std::string body;
    const std::string name = Quoted(function.name);
    if (!function.result) {
      body = invoke + ";";
    } else {
      const bool optional = function.result->kind == Kind::Optional;
      const TypeRef& type = Unwrapped(*function.result);
      if (type.kind == Kind::Record) {
        body = "return block(" + invoke + " >>> 0, read" + type.name + ", " + name + ", " + (optional ? "true" : "false") + ");";
      } else if (type.kind == Kind::Json) {
        body = "const pointer = " + invoke + " >>> 0;\n        if (!pointer) return failed(" + name + ");\n        return JSON.parse(decoder.decode(bytesAt(pointer, word())));";
      } else if (type.kind == Kind::List) {
        body = "const pointer = " + invoke + " >>> 0;\n        if (!pointer) return " + (optional ? "failed(" + name + ")" : "new Float32Array(0)") + ";\n        return new Float32Array(W.memory.buffer.slice(pointer, pointer + word() * 4));";
      } else {
        body = type.name == "bool" ? "return " + invoke + " !== 0;" : "return " + invoke + " >>> 0;";
      }
    }
    const bool wraps = !frees.empty() || !function.events.empty();
    if (wraps) {
      if (!function.events.empty()) out += "      on = handlers;\n";
      out += "      try {\n        " + body + "\n      } finally {\n        " + (function.events.empty() ? "" : "on = null; ") + frees + "\n      }\n";
    } else {
      out += "      " + body + "\n";
    }
    out += "    },\n";
  }
  out += "  };\n}\n";

  // the client
  out += R"js(
/** A call cancelled, or replaced by a newer one. */
export class CancelledError extends Error {
  constructor(message = 'cancelled') { super(message); this.name = 'CancelledError'; }
}

/** A worker running the module (VerdantWorker.mjs), each function a call answered later. */
export class VerdantClient {
  #worker; #calls = new Map(); #ids = new WeakMap(); #next = 1;
  constructor(worker) {
    this.#worker = worker;
    let settle;
    this.ready = new Promise((resolve, reject) => { settle = { resolve, reject }; });
    worker.onmessage = (event) => this.#receive(event.data, settle);
    worker.onerror = (event) => settle.reject(new Error('Verdant worker: ' + (event.message || 'failed')));
  }
  #receive(message, settle) {
    if (message.type === 'ready') return settle.resolve(message.apiVersion);
    if (message.type === 'loadFailed') return settle.reject(new Error('Verdant worker: ' + message.message));
    const call = this.#calls.get(message.id);
    if (!call) return;
    if (message.type === 'return') {
      this.#calls.delete(message.id);
      call.resolve(call.read ? call.read(message.value) : message.value);
    } else if (message.type === 'error') {
      this.#calls.delete(message.id);
      call.reject(new Error(message.message));
    } else if (message.type === 'cancelled') {
      this.#calls.delete(message.id);
      call.reject(new CancelledError());
    } else {
      const handler = call.on && call.on[message.type];
      if (handler) handler(...call.events[message.type].map((name) => message[name]));
    }
  }
  #call(message, read, on, events) {
    const id = this.#next++;
    const promise = new Promise((resolve, reject) => this.#calls.set(id, { resolve, reject, read, on, events }));
    this.#ids.set(promise, id);
    this.#worker.postMessage({ ...message, id });
    return promise;
  }
  cancel(call) {
    const id = this.#ids.get(call);
    if (id !== undefined) this.#worker.postMessage({ type: 'cancel', id });
  }
  terminate() {
    this.#worker.terminate();
    for (const call of this.#calls.values()) call.reject(new CancelledError('terminated'));
    this.#calls.clear();
  }
)js";
  for (const Function& function : definition.functions) {
    if (function.local) continue;
    std::string parameters;
    std::string members = "type: " + Quoted(Lower(function.name));
    for (const Argument& argument : function.arguments) {
      parameters += std::string(parameters.empty() ? "" : ", ") + argument.name;
      members += ", " + argument.name;
    }
    std::string events = "null";
    if (!function.events.empty()) {
      parameters += std::string(parameters.empty() ? "" : ", ") + "on = null";
      events = "{ ";
      for (size_t e = 0; e < function.events.size(); e++) {
        const Event* event = definition.findEvent(function.events[e]);
        std::string names;
        for (const Argument& argument : event->arguments) names += std::string(names.empty() ? "" : ", ") + Quoted(argument.name);
        events += std::string(e ? ", " : "") + Lower(event->name) + ": [" + names + "]";
      }
      events += " }";
    }
    std::string read = "null";
    if (function.result && Unwrapped(*function.result).kind == Kind::Record) read = "read" + Unwrapped(*function.result).name;
    out += "  " + Lower(function.name) + "(" + parameters + ") { return this.#call({ " + members + " }, " + read + ", " + (function.events.empty() ? "null" : "on") + ", " + events + "); }\n";
  }
  out += "}\n";
  return out;
}

// ---- JavaScript: the worker

std::string EmitApiWorker(const Definition& definition) {
  std::string out = Banner(definition, "//");
  out += R"js(//
// The worker (a module worker: new Worker(url, { type: 'module' })). It loads verdant-core.wasm
// from the URL in its own ?wasm= query (relative to the worker's), else from beside itself
// (written as a bundler finds it); then answers each message (Verdant.d.ts: ToWorker) by
// calling the module's function of that name, one call a task, in order, so a newer call to
// a @latest function can replace the one waiting.
import { load, API_VERSION } from './Verdant.mjs';

const wasmQuery = new URL(self.location.href).searchParams.get('wasm');
const wasmUrl = wasmQuery ? new URL(wasmQuery, self.location.href) : new URL('./verdant-core.wasm', import.meta.url);
let module = null;
const loaded = load(fetch(wasmUrl), { raw: true }).then(
  (loadedModule) => { module = loadedModule; self.postMessage({ type: 'ready', apiVersion: API_VERSION }); },
  (error) => { self.postMessage({ type: 'loadFailed', message: error instanceof Error ? error.message : String(error) }); }
);
)js";
  std::string latest;
  for (const Function& function : definition.functions) {
    if (function.latest) latest += std::string(latest.empty() ? "" : ", ") + Quoted(Lower(function.name));
  }
  out += "const LATEST = new Set([" + latest + "]);\n";
  out += R"js(
const waiting = [];
let scheduled = false;
const schedule = () => { if (!scheduled && waiting.length) { scheduled = true; setTimeout(run, 0); } };
const transferOf = (value) => (value instanceof ArrayBuffer ? [value] : []);

self.onmessage = (event) => {
  const message = event.data;
  if (message.type === 'cancel') {
    const at = waiting.findIndex((call) => call.id === message.id);
    if (at >= 0) { waiting.splice(at, 1); self.postMessage({ type: 'cancelled', id: message.id }); }
    return;
  }
  if (LATEST.has(message.type)) {
    const at = waiting.findIndex((call) => call.type === message.type);
    if (at >= 0) self.postMessage({ type: 'cancelled', id: waiting.splice(at, 1)[0].id });
  }
  waiting.push(message);
  loaded.then(schedule);
};

function run() {
  scheduled = false;
  const message = waiting.shift();
  if (!message) return;
  const id = message.id;
  try {
    if (!module) throw new Error('the generator module did not load');
    const value = answer(message, id);
    self.postMessage({ type: 'return', id, value }, transferOf(value));
  } catch (error) {
    self.postMessage({ type: 'error', id, message: error instanceof Error ? error.message : String(error) });
  }
  schedule();
}

function answer(message, id) {
  switch (message.type) {
)js";
  for (const Function& function : definition.functions) {
    if (function.local) continue;
    std::string arguments;
    for (const Argument& argument : function.arguments) arguments += std::string(arguments.empty() ? "" : ", ") + "message." + argument.name;
    if (!function.events.empty()) {
      std::string handlers;
      for (const std::string& name : function.events) {
        const Event* event = definition.findEvent(name);
        std::string parameters;
        std::string members = "type: " + Quoted(Lower(event->name)) + ", id";
        std::string transfer;
        for (const Argument& argument : event->arguments) {
          parameters += std::string(parameters.empty() ? "" : ", ") + argument.name;
          members += ", " + argument.name;
          if (argument.type.kind == Kind::Bytes) transfer += std::string(transfer.empty() ? "" : ", ") + argument.name;
        }
        handlers += std::string(handlers.empty() ? "" : ", ") + Lower(event->name) + ": (" + parameters + ") => self.postMessage({ " + members + " }" + (transfer.empty() ? "" : ", [" + transfer + "]") + ")";
      }
      arguments += std::string(arguments.empty() ? "" : ", ") + "{ " + handlers + " }";
    }
    out += "    case " + Quoted(Lower(function.name)) + ": return module." + Lower(function.name) + "(" + arguments + ");\n";
  }
  out += "    default: throw new Error('no function ' + message.type);\n  }\n}\n";
  return out;
}

} // namespace verdant::gen

// The outputs of a definition, each as the text of its file.
//
//   EmitC(definition)          C header: numeric enums as typedef enums, constants as #defines
//   EmitCpp(definition)        C++ header: enum classes (a named enum's names for the JSON reader), constants,
//                              the @params lists' element structs and their table
//   EmitParamList(definition)  the core's parameter rows, VERDANT_PARAM(...) a line, in packed order
//   EmitTs(definition)         TypeScript declarations (.d.ts)
//   EmitJson(definition)       the numeric enums and constants as one JSON object
//   EmitSchema(definition)     JSON Schema (2020-12) of the @params struct's patch, and a preset file
//   EmitDefaults(definition)   C++ header: the @params struct's defaults as JSON
//   CheckPreset(definition, json, errors)   what the schema checks, of one preset file
//
// A definition of records (a library's output) has its own:
//
//   EmitRecordsC(definition)   C header: enums, the records as structs, their accessors
//   EmitRecordsTs(definition)  TypeScript declarations of the records and their readers (.d.ts)
//   EmitRecordsJs(definition)  the readers, a JavaScript module (.mjs)
//
// And a definition of functions (a library's interface):
//
//   EmitApiC(definition)       C header: the functions, the events' callbacks
//   EmitApiTs(definition)      TypeScript declarations: the module, the client, the worker's messages
//   EmitApiJs(definition)      the module's loader and the worker's client (.mjs)
//   EmitApiWorker(definition)  the worker (.mjs)
#pragma once

#include <string>
#include <vector>

#include "Definition.hpp"
#include "Json.hpp"

namespace verdant::gen {

std::string EmitC(const Definition& definition);
std::string EmitCpp(const Definition& definition);
std::string EmitParamList(const Definition& definition);
std::string EmitTs(const Definition& definition);
std::string EmitJson(const Definition& definition);
std::string EmitSchema(const Definition& definition);
// The @params struct's defaults as JSON, and as a C++ header holding it (PARAM_DEFAULTS_JSON).
std::string DefaultsJson(const Definition& definition);
std::string EmitDefaults(const Definition& definition);
void CheckPreset(const Definition& definition, const JsonValue& preset, std::vector<std::string>& errors);
std::string EmitRecordsC(const Definition& definition);
std::string EmitRecordsTs(const Definition& definition);
std::string EmitRecordsJs(const Definition& definition);
std::string EmitApiC(const Definition& definition);
std::string EmitApiTs(const Definition& definition);
std::string EmitApiJs(const Definition& definition);
std::string EmitApiWorker(const Definition& definition);

} // namespace verdant::gen

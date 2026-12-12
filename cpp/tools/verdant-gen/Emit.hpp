// The outputs of a definition, each as the text of its file.
//
//   EmitC(definition)          C header: numeric enums as typedef enums, constants as #defines
//   EmitCpp(definition)        C++ header: enum classes (a named enum's names for the JSON reader), constants
//   EmitParamList(definition)  the core's parameter rows, VERDANT_PARAM(...) a line, in packed order
//   EmitTs(definition)         TypeScript declarations (.d.ts)
//   EmitJson(definition)       the numeric enums and constants as one JSON object
//   EmitSchema(definition)     JSON Schema (2020-12) of the @params struct's patch, and a preset file
//   CheckPreset(definition, json, errors)   what the schema checks, of one preset file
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
void CheckPreset(const Definition& definition, const JsonValue& preset, std::vector<std::string>& errors);

} // namespace verdant::gen

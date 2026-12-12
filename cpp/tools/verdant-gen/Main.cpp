// verdant-gen: writes a definition file's outputs, or checks presets against it.
//
//   verdant-gen DEFINITION --name api/X.vdef [--c FILE] [--cpp FILE] [--param-list FILE]
//               [--ts FILE] [--js FILE] [--json FILE] [--schema FILE]
//   verdant-gen DEFINITION --name api/X.vdef --check PRESET.json...
//
// A definition of records gives its own C header (--c), declarations (--ts) and readers (--js);
// one of functions its C header (--c), declarations (--ts), module and client (--js) and worker
// (--worker). Imports are read from beside the definition.
//
// Each output is written only when its text changes (what includes it is not rebuilt for
// nothing), and left read-only: it says to edit the definition instead.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "Definition.hpp"
#include "Emit.hpp"
#include "Json.hpp"

namespace fs = std::filesystem;
using namespace verdant::gen;

namespace {

std::string ReadFile(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) throw std::runtime_error("cannot read " + path.string());
  std::ostringstream text;
  text << file.rdbuf();
  return text.str();
}

void WriteReadOnly(const fs::path& path, const std::string& text) {
  std::error_code error;
  if (fs::exists(path, error)) {
    if (ReadFile(path) == text) {
      fs::permissions(path, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write, fs::perm_options::remove, error);
      return;
    }
    fs::permissions(path, fs::perms::owner_write, fs::perm_options::add, error);
  }
  if (path.has_parent_path()) fs::create_directories(path.parent_path());
  {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) throw std::runtime_error("cannot write " + path.string());
    file << text;
    if (!file) throw std::runtime_error("cannot write " + path.string());
  }
  fs::permissions(path, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write, fs::perm_options::remove, error);
}

int Usage() {
  std::cerr << "usage: verdant-gen DEFINITION --name NAME [--c FILE] [--cpp FILE] [--param-list FILE] [--ts FILE] [--js FILE] [--worker FILE] [--json FILE] [--schema FILE] [--defaults FILE]\n"
               "       verdant-gen DEFINITION --name NAME --check PRESET.json...\n";
  return 2;
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) return Usage();
  const fs::path definitionPath = argv[1];
  std::string name = definitionPath.filename().string();
  std::vector<std::pair<std::function<std::string(const Definition&)>, fs::path>> outputs;
  std::vector<fs::path> checks;
  bool checking = false;
  for (int i = 2; i < argc; i++) {
    const std::string arg = argv[i];
    const auto next = [&]() -> std::string {
      if (i + 1 >= argc) throw std::runtime_error(arg + " needs a value");
      return argv[++i];
    };
    try {
      if (checking)
        checks.emplace_back(arg);
      else if (arg == "--name")
        name = next();
      else if (arg == "--c")
        outputs.emplace_back([](const Definition& definition) { return !definition.functions.empty() ? EmitApiC(definition) : definition.records.empty() ? EmitC(definition)
                                                                                                                                                         : EmitRecordsC(definition); }, next());
      else if (arg == "--cpp")
        outputs.emplace_back(EmitCpp, next());
      else if (arg == "--param-list")
        outputs.emplace_back(EmitParamList, next());
      else if (arg == "--ts")
        outputs.emplace_back([](const Definition& definition) { return !definition.functions.empty() ? EmitApiTs(definition) : definition.records.empty() ? EmitTs(definition)
                                                                                                                                                          : EmitRecordsTs(definition); }, next());
      else if (arg == "--js")
        outputs.emplace_back([](const Definition& definition) { return !definition.functions.empty() ? EmitApiJs(definition) : EmitRecordsJs(definition); }, next());
      else if (arg == "--worker")
        outputs.emplace_back(EmitApiWorker, next());
      else if (arg == "--json")
        outputs.emplace_back(EmitJson, next());
      else if (arg == "--defaults")
        outputs.emplace_back(EmitDefaults, next());
      else if (arg == "--schema")
        outputs.emplace_back(EmitSchema, next());
      else if (arg == "--check")
        checking = true;
      else
        return Usage();
    } catch (const std::exception& error) {
      std::cerr << "verdant-gen: " << error.what() << "\n";
      return Usage();
    }
  }
  try {
    const fs::path directory = definitionPath.parent_path();
    const Definition definition = ReadDefinition(ReadFile(definitionPath), name, [&](const std::string& path) { return ReadFile(directory / path); });
    for (const auto& [emit, path] : outputs) WriteReadOnly(path, emit(definition));
    int failed = 0;
    for (const fs::path& path : checks) {
      std::vector<std::string> errors;
      try {
        CheckPreset(definition, ParseJson(ReadFile(path)), errors);
      } catch (const std::runtime_error& error) {
        errors.emplace_back(error.what());
      }
      for (const std::string& error : errors) std::cerr << path.filename().string() << ": " << error << "\n";
      failed += errors.empty() ? 0 : 1;
    }
    if (checking) {
      std::cout << checks.size() - static_cast<size_t>(failed) << " of " << checks.size() << " presets follow " << name << "\n";
      return failed ? 1 : 0;
    }
  } catch (const std::exception& error) {
    std::cerr << "verdant-gen: " << error.what() << "\n";
    return 1;
  }
  return 0;
}

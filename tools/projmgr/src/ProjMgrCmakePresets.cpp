/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "ProjMgrWorker.h"
#include "CrossPlatformUtils.h"
#include "RteFsUtils.h"
#include "RteUtils.h"

#include <filesystem>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <regex>
#include <set>
#include <stdexcept>

using namespace std;
namespace fs = std::filesystem;

namespace {

using nlohmann::json;

// CMake validates and applies the rest of the preset when it runs.
struct Preset {
  fs::path sourceFile;
  bool hidden = false;
  vector<string> inherits;
  string binaryDir;
  string generator;
  string configurePreset;
  map<string, optional<string>> environment;
};

using Presets = map<string, Preset>;

struct PresetFiles {
  set<fs::path> files;
  set<fs::path> loading;
  Presets configure;
  Presets build;
};

string Expand(const string& value, const map<string, string>& macros,
  const map<string, optional<string>>& environment = {}, set<string> expanding = {},
  bool expandPresetEnvironment = false) {
  static const regex macro(R"(\$([a-zA-Z]*)\{([^{}]*)\})");
  string result;
  size_t offset = 0;
  for (sregex_iterator it(value.begin(), value.end(), macro), end; it != end; ++it) {
    const auto& match = *it;
    result += value.substr(offset, match.position() - offset);
    offset = match.position() + match.length();
    const string nameSpace = match[1].str();
    const string name = match[2].str();
    if (nameSpace.empty() && macros.count(name)) {
      result += macros.at(name);
    } else if (!name.empty() && (nameSpace == "penv" || (nameSpace == "env" && expandPresetEnvironment))) {
      const auto env = environment.find(name);
      if (nameSpace == "env" && env != environment.end() && env->second.has_value()) {
        if (!expanding.insert(name).second) {
          throw runtime_error("cyclic CMake preset environment variable '" + name + "'");
        }
        result += Expand(*env->second, macros, environment, expanding, true);
        expanding.erase(name);
      } else {
        result += CrossPlatformUtils::GetEnv(name);
      }
    } else {
      throw runtime_error("unsupported CMake preset macro '" + match.str() + "' in '" + value + "'");
    }
  }
  return result + value.substr(offset);
}

map<string, string> SourceMacros(const fs::path& source, const fs::path& file) {
  const auto& host = CrossPlatformUtils::GetHostType();
  return {
    { "sourceDir", source.generic_string() },
    { "sourceParentDir", source.parent_path().generic_string() },
    { "sourceDirName", source.filename().generic_string() },
    { "fileDir", file.parent_path().generic_string() },
    { "hostSystemName", host == "win" ? "Windows" : host == "mac" ? "Darwin" : "Linux" },
    { "pathListSep", host == "win" ? ";" : ":" },
    { "dollar", "$" },
  };
}

void ReadPresets(const json& root, const char* key, const fs::path& file, int version, Presets& presets) {
  static const regex deferredMacro(R"(\$(?!\{fileDir\})[a-zA-Z]*\{[^{}]*\})");
  for (const auto& entry : root.value(key, json::array())) {
    Preset preset;
    preset.sourceFile = file;
    preset.hidden = entry.value("hidden", false);
    preset.binaryDir = entry.value("binaryDir", "");
    // CMake 4.5 expands ${fileDir} before inheritance if no other macro defers the field.
    if (version >= 12 && !regex_search(preset.binaryDir, deferredMacro)) {
      RteUtils::ReplaceAll(preset.binaryDir, "${fileDir}", file.parent_path().generic_string());
    }
    preset.generator = entry.value("generator", "");
    preset.configurePreset = entry.value("configurePreset", "");
    if (entry.contains("inherits")) {
      const auto& inherits = entry["inherits"];
      preset.inherits = inherits.is_string() ? vector<string>{ inherits.get<string>() } : inherits.get<vector<string>>();
    }
    const auto environment = entry.value("environment", json::object());
    for (const auto& [name, value] : environment.items()) {
      preset.environment.emplace(name, value.is_null() ? nullopt : optional<string>{ value.get<string>() });
    }
    const auto name = entry.at("name").get<string>();
    if (!presets.emplace(name, std::move(preset)).second) {
      throw runtime_error("duplicate CMake preset '" + name + "' in " + file.generic_string());
    }
  }
}

void ReadFile(const fs::path& file, const fs::path& source, PresetFiles& result) {
  if (result.loading.count(file)) {
    throw runtime_error("cyclic CMake preset include: " + file.generic_string());
  }
  if (!result.files.insert(file).second) {
    return;
  }
  result.loading.insert(file);
  ifstream stream(file);
  if (!stream) {
    throw runtime_error("cannot read CMake preset file: " + file.generic_string());
  }
  try {
    const auto root = json::parse(stream);
    const auto version = root.value("version", 0);
    // Include macro expansion starts with $penv{} in version 7 and widens in version 9.
    const auto macros = version >= 9 ? SourceMacros(source, file) : map<string, string>{};
    for (const auto& include : root.value("include", vector<string>{})) {
      const auto path = (file.parent_path() / (version >= 7 ? Expand(include, macros) : include)).lexically_normal();
      ReadFile(path, source, result);
    }
    ReadPresets(root, "configurePresets", file, version, result.configure);
    ReadPresets(root, "buildPresets", file, version, result.build);
  } catch (const json::exception& e) {
    throw runtime_error("invalid CMake preset file " + file.generic_string() + ": " + e.what());
  }
  result.loading.erase(file);
}

const Preset& Inherit(const Presets& presets, const string& name, const string& kind,
  Presets& resolved, set<string>& visiting) {
  if (const auto cached = resolved.find(name); cached != resolved.end()) {
    return cached->second;
  }
  if (!visiting.insert(name).second) {
    throw runtime_error("cyclic inheritance for CMake " + kind + " preset '" + name + "'");
  }
  const auto found = presets.find(name);
  if (found == presets.end()) {
    throw runtime_error("CMake " + kind + " preset '" + name + "' is not discoverable from the native source directory");
  }
  auto result = found->second;
  for (const auto& parent : result.inherits) {
    const auto& inherited = Inherit(presets, parent, kind, resolved, visiting);
    if (result.binaryDir.empty()) {
      result.binaryDir = inherited.binaryDir;
    }
    if (result.generator.empty()) {
      result.generator = inherited.generator;
    }
    if (result.configurePreset.empty()) {
      result.configurePreset = inherited.configurePreset;
    }
    result.environment.insert(inherited.environment.begin(), inherited.environment.end());
  }
  visiting.erase(name);
  return resolved.emplace(name, std::move(result)).first->second;
}

} // namespace

ResolvedCmakePresets ProjMgrWorker::ResolveCmakePresets(const ContextItem& context) {
  const auto& cmake = context.cmake;
  const auto source = fs::path(cmake.source);
  PresetFiles files;
  for (const auto& name : { "CMakePresets.json", "CMakeUserPresets.json" }) {
    const auto file = source / name;
    if (fs::exists(file)) {
      ReadFile(file, source, files);
    }
  }
  Presets resolvedConfigure, resolvedBuild;
  set<string> visiting;
  const auto& configure = Inherit(files.configure, cmake.configurePreset, "configure", resolvedConfigure, visiting);
  const auto& build = Inherit(files.build, cmake.buildPreset, "build", resolvedBuild, visiting);
  if (configure.hidden || build.hidden) {
    throw runtime_error("selected CMake configure and build presets must be visible");
  }
  if (build.configurePreset != cmake.configurePreset) {
    throw runtime_error("CMake build preset '" + cmake.buildPreset + "' refers to configure preset '" +
      build.configurePreset + "', expected '" + cmake.configurePreset + "'");
  }
  auto macros = SourceMacros(source, configure.sourceFile);
  macros.emplace("presetName", cmake.configurePreset);
  macros.emplace("generator", configure.generator);
  auto presetDir = Expand(configure.binaryDir, macros, configure.environment, {}, true);
  if (presetDir.empty()) {
    throw runtime_error("cannot resolve binaryDir for CMake configure preset '" + cmake.configurePreset +
      "': specify binaryDir in the preset");
  }
  RteFsUtils::NormalizePath(presetDir, cmake.source);
  auto generator = cmake.generator.empty() ? configure.generator : cmake.generator;
  // Configure arguments follow the preset and the solution's generator override.
  size_t i = 0;
  while (i < cmake.configure.size()) {
    const auto option = RteUtils::ExpandAccessSequences(cmake.configure[i++], context.variables);
    if (option == "-G" && i < cmake.configure.size()) {
      generator = RteUtils::ExpandAccessSequences(cmake.configure[i++], context.variables);
    } else if (option.rfind("-G", 0) == 0) {
      generator = option.substr(option.rfind("-G=", 0) == 0 ? 3 : 2);
    }
  }
  if (generator.empty()) {
    generator = CrossPlatformUtils::GetEnv("CMAKE_GENERATOR");
  }
  using Generator = ResolvedCmakePresets::Generator;
  if (generator.empty()) {
    return { presetDir, Generator::Unknown };
  }
  const bool multiConfig = generator == "Ninja Multi-Config" || generator == "Xcode" ||
    generator.rfind("Visual Studio ", 0) == 0;
  return { presetDir, multiConfig ? Generator::MultiConfig : Generator::SingleConfig };
}

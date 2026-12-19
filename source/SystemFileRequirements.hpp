#pragma once

#include <array>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

struct SystemFileRequirement {
  const char *system;
  const char *coreEnvironment;
  const char *files;
};

inline constexpr SystemFileRequirement kSystemFileRequirements[] = {
    {"PlayStation", "OMNICON_SWANSTATION_CORE",
     "scph5500.bin|scph5501.bin|scph5502.bin|scph1001.bin|scph7502.bin"},
    {"Famicom Disk System", "OMNICON_FDS_CORE", "disksys.rom"},
    {"Satellaview", "OMNICON_SATELLAVIEW_CORE", "BS-X.bin"},
    {"Sega CD", "OMNICON_SEGACD_CORE",
     "bios_CD_U.bin|bios_CD_E.bin|bios_CD_J.bin"},
    {"Neo Geo AES", "OMNICON_NEOGEOAES_CORE", "neogeo.zip|fbneo/neogeo.zip"},
    {"Neo Geo MVS", "OMNICON_NEOGEOMVS_CORE", "neogeo.zip|fbneo/neogeo.zip"},
    {"PC-FX", "OMNICON_PCFX_CORE", "pcfx.rom"},
    {"TurboGrafx-CD", "OMNICON_PCECD_CORE", "syscard3.pce"},
    {"3DO", "OMNICON_3DO_CORE", "panafz10.bin"},
    {"Atari XEGS", "OMNICON_XEGS_CORE", "ATARIXL.ROM"},
    {"Atomiswave", "OMNICON_ATOMISWAVE_CORE", "dc/awbios.zip"},
    {"Sega Naomi", "OMNICON_NAOMI_CORE", "dc/naomi.zip"},
    {"Sega Naomi 2", "OMNICON_NAOMI2_CORE", "dc/naomi2.zip"},
    {"Fairchild Channel F", "OMNICON_CHANNELF_CORE",
     "sl31253.bin;sl31254.bin;sl90025.bin"}};

inline const char *requiredSystemFiles(const char *coreEnvironment) {
  for (const auto &requirement : kSystemFileRequirements)
    if (std::strcmp(coreEnvironment, requirement.coreEnvironment) == 0)
      return requirement.files;
  return "";
}

inline bool readableSystemFile(const std::filesystem::path &path) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec))
    return false;
  std::ifstream input(path, std::ios::binary);
  char byte;
  return static_cast<bool>(input.get(byte));
}

inline std::filesystem::path
retroArchConfiguredDirectory(const std::string &setting, std::string &error) {
  namespace fs = std::filesystem;
  error.clear();
  const char *home = std::getenv("HOME");
  fs::path config = ".config/retroarch/retroarch.cfg";
  std::error_code ec;
  if (home && *home) {
    const fs::path live = fs::path(home) / ".config/retroarch/retroarch.cfg";
    if (fs::exists(live, ec))
      config = live;
    if (ec) {
      error = "Cannot inspect RetroArch config: " + ec.message();
      return {};
    }
  }
  std::ifstream input(config);
  if (!input) {
    error = "Cannot read " + config.string() +
            "; set " + setting + " in your RetroArch configuration.";
    return {};
  }
  std::string line, directory;
  while (std::getline(input, line)) {
    const auto equals = line.find('=');
    if (equals == std::string::npos)
      continue;
    std::string key = line.substr(0, equals);
    const auto first = key.find_first_not_of(" \t");
    if (first == std::string::npos)
      continue;
    key = key.substr(first, key.find_last_not_of(" \t") - first + 1);
    if (key != setting)
      continue;
    directory.clear();
    std::istringstream value(line.substr(equals + 1));
    value >> std::ws;
    if (value.peek() == '"') {
      value.get();
      if (!std::getline(value, directory, '"') || value.eof()) {
        error = "Invalid " + setting + " in " + config.string();
        return {};
      }
    } else if (value.peek() != '#' &&
               value.peek() != std::char_traits<char>::eof())
      value >> directory;
  }
  if (input.bad()) {
    error = "Cannot finish reading " + config.string();
    return {};
  }
  if (directory.empty() || directory == "default") {
    error = "No explicit RetroArch " + setting +
            ". Content-dependent/default paths cannot be checked; configure "
            "an explicit directory.";
    return {};
  }
  if (directory == "~" || directory.rfind("~/", 0) == 0) {
    if (!home || !*home) {
      error = "HOME is missing; cannot resolve " + setting + ".";
      return {};
    }
    directory = std::string(home) + directory.substr(1);
  }
  if (directory.front() == ':') {
    const auto start = directory.find_first_not_of("/\\", 1);
    return start == std::string::npos ? config.parent_path()
                                     : config.parent_path() / directory.substr(start);
  }
  return fs::path(directory);
}

inline std::filesystem::path retroArchSystemDirectory(std::string &error) {
  return retroArchConfiguredDirectory("system_directory", error);
}

inline std::vector<std::string>
missingSystemFiles(const char *required,
                   const std::filesystem::path &directory) {
  std::vector<std::string> missing;
  std::istringstream entries(required);
  std::string entry;
  while (std::getline(entries, entry, ';')) {
    if (entry.empty())
      continue;
    bool found = false;
    std::istringstream alternatives(entry);
    std::string name;
    while (std::getline(alternatives, name, '|'))
      found = readableSystemFile(directory / name) || found;
    if (!found)
      missing.push_back(entry);
  }
  return missing;
}

inline std::filesystem::path newestSwitchFirmwareDirectory(std::string &error) {
  namespace fs = std::filesystem;
  error.clear();
  std::error_code ec;
  if (!fs::exists("Misc BIOS", ec)) {
    if (ec)
      error = "Cannot inspect Misc BIOS: " + ec.message();
    return {};
  }
  fs::path best;
  std::array<int, 3> bestVersion{};
  for (fs::directory_iterator dirs("Misc BIOS", ec), end; !ec && dirs != end;
       dirs.increment(ec)) {
    if (!dirs->is_directory(ec))
      continue;
    const std::string name = dirs->path().filename().string();
    std::array<int, 3> version{};
    if (name.rfind("Firmware ", 0) != 0)
      continue;
    const char *part = name.data() + 9;
    const char *versionEnd = name.data() + name.size();
    bool valid = true;
    for (size_t i = 0; i < version.size(); ++i) {
      if (part == versionEnd || *part < '0' || *part > '9') {
        valid = false;
        break;
      }
      const auto parsed = std::from_chars(part, versionEnd, version[i]);
      if (parsed.ec != std::errc{} ||
          (i + 1 == version.size()
               ? parsed.ptr != versionEnd
               : parsed.ptr == versionEnd || *parsed.ptr != '.')) {
        valid = false;
        break;
      }
      part = parsed.ptr + (i + 1 < version.size() ? 1 : 0);
    }
    if (valid && (best.empty() || version > bestVersion)) {
      best = dirs->path();
      bestVersion = version;
    }
  }
  if (ec) {
    error = "Cannot inspect Switch firmware folders: " + ec.message();
    return {};
  }
  return best;
}

#pragma once

#include "ExternalLaunchUtils.hpp"
#include "SystemType.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <initializer_list>

namespace modern_console {
inline bool supports(SystemType system) {
  return system == SystemType::PS2 || system == SystemType::PS3 ||
         system == SystemType::PS4 || system == SystemType::PS5 ||
         system == SystemType::NintendoSwitch ||
         system == SystemType::NintendoSwitch2;
}

inline std::string ps2Core() {
  const char *configured = std::getenv("OMNICON_PS2_CORE");
  if (configured && *configured && std::filesystem::exists(configured))
    return configured;
  for (const char *path :
       {"third_party/libretro/lrps2_libretro.so",
        "third_party/libretro/pcsx2_libretro.so",
        "/usr/lib/x86_64-linux-gnu/libretro/lrps2_libretro.so",
        "/usr/lib/x86_64-linux-gnu/libretro/pcsx2_libretro.so"})
    if (std::filesystem::exists(path))
      return path;
  return {};
}

inline std::string ps2Binary() {
  for (const char *path :
       {"/snap/bin/pcsx2-emulator", "/usr/bin/pcsx2", "/usr/local/bin/pcsx2"})
    if (std::filesystem::exists(path))
      return path;
  return {};
}

inline std::string ps3Binary() {
  const char *configured = std::getenv("OMNICON_PS3_BIN");
  if (configured && *configured && std::filesystem::exists(configured))
    return configured;
  for (const char *path :
       {"/snap/bin/rpcs3-emulator", "/usr/bin/rpcs3", "/usr/local/bin/rpcs3"})
    if (std::filesystem::exists(path))
      return path;
  return {};
}

inline std::string ps4Binary() {
  const char *configured = std::getenv("OMNICON_PS4_LAUNCHER");
  if (configured && *configured)
    return external_launch::findExecutable(configured);
  const char *interop = std::getenv("WSL_INTEROP");
  if (interop && *interop) {
    const auto binary = external_launch::findExecutable(
        "third_party/shadps4-windows/shadPS4.exe");
    if (!binary.empty())
      return binary;
  }
  for (const char *path : {"third_party/shadps4-linux/Shadps4-sdl.AppImage",
                           "shadPS4", "shadps4"}) {
    const auto binary = external_launch::findExecutable(path);
    if (!binary.empty())
      return binary;
  }
  return {};
}

inline std::string ps5Binary() {
  const char *configured = std::getenv("OMNICON_PS5_LAUNCHER");
  if (configured && *configured)
    return external_launch::findExecutable(configured);
  const char *interop = std::getenv("WSL_INTEROP");
  if (interop && *interop) {
    const auto binary = external_launch::findExecutable(
        "third_party/sharpemu-windows/SharpEmu.exe");
    if (!binary.empty())
      return binary;
  }
  for (const char *path : {"third_party/sharpemu-linux/SharpEmu", "SharpEmu"}) {
    const auto binary = external_launch::findExecutable(path);
    if (!binary.empty())
      return binary;
  }
  return {};
}

inline std::string lichiiBinary() {
  const char *configured = std::getenv("OMNICON_SWITCH2_LAUNCHER");
  if (configured && *configured)
    return configured;
  const char *interop = std::getenv("WSL_INTEROP");
  if (interop && *interop) {
    const auto binary = external_launch::findExecutable(
        "third_party/lichii-windows/lichii.exe");
    if (!binary.empty())
      return binary;
  }
  const auto binary = external_launch::findExecutable("lichii");
  if (!binary.empty())
    return binary;
  const char *home = std::getenv("HOME");
  return home && *home ? external_launch::findExecutable(std::string(home) +
                                                         "/.local/bin/lichii")
                       : "";
}

inline bool runningUnderWsl() {
  std::ifstream release("/proc/sys/kernel/osrelease");
  std::string version;
  std::getline(release, version);
  std::transform(version.begin(), version.end(), version.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  return version.find("microsoft") != std::string::npos;
}

struct Launcher {
  std::string command;
  std::string name;
  std::string helpUrl;
  bool core = false;
};

inline Launcher launcher(SystemType system) {
  switch (system) {
  case SystemType::PS2: {
    const auto core = ps2Core();
    return {core.empty() ? ps2Binary() : core, "PS2",
            "https://pcsx2.net/docs/category/setup/", !core.empty()};
  }
  case SystemType::PS3:
    return {ps3Binary(), "PS3", "https://rpcs3.net/quickstart"};
  case SystemType::PS4:
    return {ps4Binary(), "PS4", "https://shadps4.net/"};
  case SystemType::PS5:
    return {ps5Binary(), "PS5",
            "https://github.com/Geckoboy-jo/OmniCon-mk-II#dependencies"};
  case SystemType::NintendoSwitch: {
    const char *configured = std::getenv("OMNICON_SWITCH_LAUNCHER");
    if (configured && *configured)
      return {configured, "Switch / Ryubing",
              "https://github.com/Geckoboy-jo/OmniCon-mk-II#dependencies"};
    const auto lichii = lichiiBinary();
    if (!lichii.empty())
      return {lichii, "Switch / Lichii",
              "https://github.com/Geckoboy-jo/OmniCon-mk-II#dependencies"};
    return {runningUnderWsl() &&
                    !external_launch::findExecutable("Ryubing-win").empty()
                ? "Ryubing-win"
                : "Ryubing",
            "Switch / Ryubing",
            "https://github.com/Geckoboy-jo/OmniCon-mk-II#dependencies"};
  }
  case SystemType::NintendoSwitch2:
    return {lichiiBinary(), "Switch 2 / Lichii",
            "https://github.com/Geckoboy-jo/OmniCon-mk-II#dependencies"};
  default:
    return {};
  }
}

inline std::string missingLauncher(SystemType system) {
  switch (system) {
  case SystemType::PS2:
    return "PS2: install PCSX2 or configure OMNICON_PS2_CORE.";
  case SystemType::PS3:
    return "PS3: install RPCS3 or set OMNICON_PS3_BIN to its executable.";
  case SystemType::PS4:
    return "PS4: install shadPS4 or set OMNICON_PS4_LAUNCHER to its "
           "executable.";
  case SystemType::PS5:
    return "PS5: install SharpEmu or set OMNICON_PS5_LAUNCHER to its "
           "executable.";
  case SystemType::NintendoSwitch:
    return "Switch: install Ryubing/Lichii or set OMNICON_SWITCH_LAUNCHER.";
  case SystemType::NintendoSwitch2:
    return "Switch 2: install Lichii or set OMNICON_SWITCH2_LAUNCHER.";
  default:
    return {};
  }
}
} // namespace modern_console

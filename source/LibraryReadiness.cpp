#include "LibraryReadiness.hpp"
#include "ExternalLaunchUtils.hpp"
#include "ModernConsoleLaunch.hpp"
#include "SystemFileRequirements.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unistd.h>

namespace {
namespace fs = std::filesystem;
constexpr const char *kHelp =
    "https://github.com/Geckoboy-jo/OmniCon-mk-II#dependencies";
constexpr const char *kStorageHelp =
    "https://github.com/Geckoboy-jo/"
    "OmniCon-mk-II#download-storage-and-favorites";

std::string trimSetting(const std::string &text) {
  const auto begin = text.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos)
    return {};
  return text.substr(begin, text.find_last_not_of(" \t\r\n") - begin + 1);
}

std::string profileSetting(const fs::path &config, const std::string &section,
                           const std::string &key, std::string &error) {
  error.clear();
  std::ifstream input(config);
  if (!input) {
    error = "Cannot read emulator configuration: " + config.string();
    return {};
  }
  std::string line, currentSection, result;
  while (std::getline(input, line)) {
    line = trimSetting(line);
    if (line.empty() || line.front() == '#' || line.front() == ';')
      continue;
    if (line.front() == '[' && line.back() == ']')
      currentSection = line.substr(1, line.size() - 2);
    const auto equals = line.find('=');
    if (currentSection != section || equals == std::string::npos ||
        trimSetting(line.substr(0, equals)) != key)
      continue;
    result = trimSetting(line.substr(equals + 1));
    if (result.size() >= 2 && result.front() == '"' && result.back() == '"')
      result = result.substr(1, result.size() - 2);
  }
  if (input.bad())
    error = "Cannot finish reading emulator configuration: " + config.string();
  return result;
}

fs::path configuredProfilePath(const std::string &value, const fs::path &base,
                               std::string &error) {
  error.clear();
  if (value.rfind("@ByteArray(", 0) == 0 || value.rfind("@Variant(", 0) == 0) {
    error =
        "Encoded emulator path cannot be checked; inspect it in the emulator.";
    return {};
  }
<<<<<<< Updated upstream
  if (value.size() >= 3 && std::isalpha(static_cast<unsigned char>(value[0])) &&
      value[1] == ':') {
=======
  if (value.rfind("\\\\", 0) == 0 ||
      (value.size() >= 2 &&
       std::isalpha(static_cast<unsigned char>(value[0])) && value[1] == ':')) {
    if (value[1] == ':' && (value.size() < 3 ||
                           (value[2] != '/' && value[2] != '\\'))) {
      error = "Drive-relative emulator path cannot be resolved.";
      return {};
    }
>>>>>>> Stashed changes
    std::string converted;
    if (!external_launch::posixPath(value, converted, error))
      return {};
    return converted;
  }
  if (value == "~" || value.rfind("~/", 0) == 0) {
    const char *home = std::getenv("HOME");
    if (!home || !*home) {
      error = "HOME is missing; cannot resolve the configured profile path.";
      return {};
    }
    return fs::path(std::string(home) + value.substr(1));
  }
  const fs::path path(value);
  return path.is_absolute() ? path : base / path;
}

fs::path modernProfile(SystemType system, const modern_console::Launcher &launcher,
                       const std::string &executable, std::string &error) {
  error.clear();
  const char *home = std::getenv("HOME");
  if (!home || !*home) {
    error = "HOME is missing; emulator profile cannot be resolved.";
    return {};
  }
  std::string name = fs::path(executable).filename().string();
  std::transform(name.begin(), name.end(), name.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  if (system == SystemType::PS2)
    return executable == "/snap/bin/pcsx2-emulator"
        ? fs::path(home) / "snap/pcsx2-emulator/common/.config/PCSX2"
        : fs::path(home) / ".config/PCSX2";
  if (system == SystemType::PS3) {
    if (name.rfind("rpcs3", 0) != 0) {
      error = "Custom RPCS3 wrapper's active profile cannot be resolved.";
      return {};
    }
    return executable == "/snap/bin/rpcs3-emulator"
        ? fs::path(home) / "snap/rpcs3-emulator/common/.config/rpcs3"
        : fs::path(home) / ".config/rpcs3";
  }
  if (system == SystemType::PS4 || system == SystemType::PS5) {
    error = "This backend's active profile layout is not supported by the checker.";
    return {};
  }
  if (launcher.name.find("Lichii") == std::string::npos) {
    if (fs::path(launcher.command).filename() == "Ryubing-win") {
      error = "Ryubing-win's Windows wrapper profile cannot be resolved here.";
      return {};
    }
    if (name.rfind("ryubing", 0) != 0 && name.rfind("ryujinx", 0) != 0) {
      error = "Custom launcher's active save/firmware profile cannot be resolved.";
      return {};
    }
    return fs::path(home) / ".config/Ryujinx";
  }
  if (name.rfind("lichii", 0) != 0) {
    error = "Custom Lichii wrapper's active profile cannot be resolved.";
    return {};
  }
  std::string extension = fs::path(executable).extension().string();
  std::transform(extension.begin(), extension.end(), extension.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  auto profile = extension == ".exe" ? fs::path(".config/lichii")
                                    : fs::path(home) / ".local/share/lichii";
  std::error_code ec;
  const auto portable = fs::path(executable).parent_path() / "user";
  if (fs::is_directory(portable, ec))
    profile = portable;
  else if (ec && ec != std::errc::no_such_file_or_directory) {
    error = "Cannot inspect portable Lichii profile: " + ec.message();
    return {};
  }
  if (extension == ".exe" && !fs::is_directory(profile, ec)) {
    error = "Windows Lichii profile is not available at " + profile.string() +
            ". Open Lichii's user folder to locate the active profile.";
    return {};
  }
  return profile;
}

fs::path lichiiDataPath(const fs::path &profile, const std::string &setting,
                        const fs::path &fallback, std::string &error) {
  const auto config = profile / "config/qt-config.ini";
  const auto useDefault = profileSetting(
      config, "Data%20Storage", setting + "\\default", error);
  if (!error.empty())
    return {};
  if (!useDefault.empty() && useDefault != "true" && useDefault != "false") {
    error = "Invalid Lichii default flag for " + setting + ".";
    return {};
  }
  const auto value = profileSetting(config, "Data%20Storage", setting, error);
  if (!error.empty())
    return {};
  if (useDefault == "false" && value.empty()) {
    error = "Custom Lichii " + setting + " is empty.";
    return {};
  }
  return useDefault != "true" && !value.empty()
      ? configuredProfilePath(value, profile, error) : fallback;
}

fs::path rpcs3VfsPath(const fs::path &profile, const std::string &key,
                      const fs::path &fallback, std::string &error) {
  error.clear();
  const fs::path vfs = profile / "vfs.yml";
  std::error_code ec;
  if (!fs::exists(vfs, ec)) {
    if (ec)
      error = "Cannot inspect RPCS3 VFS: " + ec.message();
    return ec ? fs::path{} : fallback;
  }
  std::ifstream input(vfs);
  if (!input) {
    error = "Cannot read RPCS3 VFS configuration: " + vfs.string();
    return {};
  }
  fs::path result = fallback;
  std::string line;
  while (std::getline(input, line)) {
    const auto colon = line.find(':');
    if (colon == std::string::npos || trimSetting(line.substr(0, colon)) != key)
      continue;
    auto value = trimSetting(line.substr(colon + 1));
    if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') &&
        value.back() == value.front())
      value = value.substr(1, value.size() - 2);
    const std::string prefix = "$(EmulatorDir)";
    if (value.rfind(prefix, 0) == 0)
      value.replace(0, prefix.size(), profile.string() + "/");
    if (value.empty() || value.find("$(") != std::string::npos) {
      error = "RPCS3 custom " + key + " mapping cannot be resolved; "
              "check Manage > Virtual File System.";
      return {};
    }
    result = configuredProfilePath(value, profile, error);
    if (!error.empty())
      return {};
  }
  if (input.bad()) {
    error = "Cannot finish reading RPCS3 VFS.";
    return {};
  }
  return result;
}

ReadinessState installedNcas(const fs::path &directory,
                             const std::atomic<bool> &cancel,
                             std::ostringstream &detail) {
  std::error_code ec;
  if (!fs::is_directory(directory, ec)) {
    detail << "MISSING/unreadable installed firmware directory: "
           << directory.string() << (ec ? " (" + ec.message() + ")" : "")
           << "\n";
    return ReadinessState::NeedsSetup;
  }
  size_t visited = 0;
  for (fs::recursive_directory_iterator files(directory, ec), end;
       !ec && files != end; files.increment(ec)) {
    if (cancel)
      return ReadinessState::NotChecked;
    if (++visited > 4096) {
      detail << "Firmware scan limit reached in " << directory.string()
             << "; verify this profile inside the emulator.\n";
      return ReadinessState::NotChecked;
    }
    if (files.depth() >= 2)
      files.disable_recursion_pending();
    const auto &path = files->path();
    if ((path.extension() == ".nca" ||
         (path.filename() == "00" &&
          path.parent_path().extension() == ".nca")) &&
        readableSystemFile(path)) {
      detail << "Installed firmware content found: " << path.string()
             << "\nPresence does not certify firmware completeness/version.\n";
      return ReadinessState::Ready;
    }
  }
  if (ec)
    detail << "Cannot inspect installed firmware: " << ec.message() << "\n";
  else
    detail << "MISSING: readable installed .nca content in "
           << directory.string() << "\n";
  return ReadinessState::NeedsSetup;
}

ReadinessState modernFirmware(SystemType system,
                              const modern_console::Launcher &launcher,
                              const std::string &executable,
                              const std::atomic<bool> &cancel,
                              std::ostringstream &detail) {
  const char *home = std::getenv("HOME");
  if (!home || !*home) {
    detail << "HOME is missing; emulator profile cannot be resolved.\n";
    return ReadinessState::NotChecked;
  }
  std::string error;
  if (system == SystemType::PS2) {
    if (launcher.core) {
      detail << "The in-process PS2 backend uses Misc BIOS when that directory "
                "exists, otherwise third_party/libretro/system. Core BIOS "
                "selection and runtime loading are not verified. PCSX2 is "
                "a fallback if the core cannot load.\n";
      return ReadinessState::NotChecked;
    }
<<<<<<< Updated upstream
    const fs::path profile =
        executable == "/snap/bin/pcsx2-emulator"
            ? fs::path(home) / "snap/pcsx2-emulator/common/.config/PCSX2"
            : configRoot / "PCSX2";
=======
    const fs::path profile = modernProfile(system, launcher, executable, error);
>>>>>>> Stashed changes
    const fs::path config = profile / "inis/PCSX2.ini";
    detail << "Default PCSX2 profile: " << profile.string() << "\n";
    const auto biosName = profileSetting(config, "Filenames", "BIOS", error);
    if (!error.empty() || biosName.empty()) {
      detail << (error.empty() ? "No BIOS selected in PCSX2." : error)
             << "\nOpen PCSX2 Settings > BIOS and select your console dump.\n";
      return ReadinessState::NeedsSetup;
    }
    const auto folder = profileSetting(config, "Folders", "Bios", error);
    if (!error.empty()) {
      detail << error << "\n";
      return ReadinessState::NotChecked;
    }
    const auto directory =
        configuredProfilePath(folder.empty() ? "bios" : folder, profile, error);
    if (!error.empty()) {
      detail << error << "\n";
      return ReadinessState::NotChecked;
    }
    const auto bios = configuredProfilePath(biosName, directory, error);
    if (!error.empty()) {
      detail << error << "\n";
      return ReadinessState::NotChecked;
    }
    const bool readable = readableSystemFile(bios);
    detail << (readable ? "Selected BIOS readable: "
                        : "MISSING/unreadable selected BIOS: ")
           << bios.string()
           << "\nBIOS authenticity/compatibility is not certified.\n";
    return readable ? ReadinessState::Ready : ReadinessState::NeedsSetup;
  }
  if (system == SystemType::PS3) {
<<<<<<< Updated upstream
    const fs::path profile =
        executable == "/snap/bin/rpcs3-emulator"
            ? fs::path(home) / "snap/rpcs3-emulator/common/.config/rpcs3"
            : configRoot / "rpcs3";
    detail << "Default RPCS3 profile: " << profile.string() << "\n";
    const fs::path vfs = profile / "vfs.yml";
    fs::path flash = profile / "dev_flash";
    std::error_code ec;
    if (fs::exists(vfs, ec)) {
      std::ifstream input(vfs);
      if (!input) {
        detail << "Cannot read RPCS3 VFS configuration: " << vfs.string()
               << "\n";
        return ReadinessState::NotChecked;
      }
      std::string line;
      while (std::getline(input, line)) {
        const auto colon = line.find(':');
        if (colon == std::string::npos ||
            trimSetting(line.substr(0, colon)) != "/dev_flash/")
          continue;
        auto value = trimSetting(line.substr(colon + 1));
        if (value.size() >= 2 &&
            (value.front() == '"' || value.front() == '\'') &&
            value.back() == value.front())
          value = value.substr(1, value.size() - 2);
        const std::string prefix = "$(EmulatorDir)";
        if (value.rfind(prefix, 0) == 0)
          value.replace(0, prefix.size(), profile.string() + "/");
        if (value.empty() || value.find("$(") != std::string::npos) {
          detail << "RPCS3 custom dev_flash mapping cannot be resolved; "
                    "check Manage > Virtual File System.\n";
          return ReadinessState::NotChecked;
        }
        flash = configuredProfilePath(value, profile, error);
      }
      if (input.bad() || !error.empty()) {
        detail << (error.empty() ? "Cannot finish reading RPCS3 VFS." : error)
               << "\n";
        return ReadinessState::NotChecked;
      }
    } else if (ec) {
      detail << "Cannot inspect RPCS3 VFS: " << ec.message() << "\n";
=======
    const fs::path profile = modernProfile(system, launcher, executable, error);
    if (!error.empty()) {
      detail << error << "\n";
      return ReadinessState::NotChecked;
    }
    detail << "Default RPCS3 profile: " << profile.string() << "\n";
    const auto flash = rpcs3VfsPath(profile, "/dev_flash/", profile / "dev_flash", error);
    if (!error.empty()) {
      detail << error << "\n";
>>>>>>> Stashed changes
      return ReadinessState::NotChecked;
    }
    const fs::path module = flash / "sys/external/liblv2.sprx";
    const bool readable = readableSystemFile(module);
    detail
        << (readable ? "Installed dev_flash module readable: "
                     : "MISSING/unreadable installed firmware module: ")
        << module.string()
        << "\nUse RPCS3 File > Install Firmware with your "
           "own firmware dump. Presence is not completeness certification.\n";
    return readable ? ReadinessState::Ready : ReadinessState::NeedsSetup;
  }
  if (system == SystemType::PS4 || system == SystemType::PS5) {
    detail << "Installed firmware/profile layout is not certified for this "
              "backend. Open the selected emulator's setup documentation and "
              "verify game-dependent system modules there. A Misc BIOS dump "
              "does not prove installation in this profile.\n";
    return ReadinessState::NotChecked;
  }
  const bool lichii = launcher.name.find("Lichii") != std::string::npos;
  const fs::path profile = modernProfile(system, launcher, executable, error);
  if (!error.empty()) {
    detail << error << "\n";
    return ReadinessState::NotChecked;
  }
<<<<<<< Updated upstream
  fs::path profile;
  if (lichii) {
    std::string extension = fs::path(executable).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    profile = extension == ".exe" ? fs::path(".config/lichii")
                                  : fs::path(home) / ".local/share/lichii";
    std::error_code ec;
    const auto portable = fs::path(executable).parent_path() / "user";
    if (fs::is_directory(portable, ec))
      profile = portable;
    else if (ec && ec != std::errc::no_such_file_or_directory) {
      detail << "Cannot inspect portable Lichii profile: " << ec.message()
             << "\n";
      return ReadinessState::NotChecked;
    }
    if (extension == ".exe" && !fs::is_directory(profile, ec)) {
      detail << "Windows Lichii profile is not available at "
             << profile.string()
             << ". Open Lichii's user folder and verify keys/nand there.\n";
      return ReadinessState::NotChecked;
    }
  } else
    profile = configRoot / "Ryujinx";
=======
>>>>>>> Stashed changes
  detail << "Profile checked: " << profile.string()
         << "\nCustom launcher wrappers/profile overrides are not certified.\n";
  const auto keys = profile / (lichii ? "keys" : "system") / "prod.keys";
  const bool keysReady = readableSystemFile(keys);
  detail << (keysReady ? "prod.keys readable: "
                       : "MISSING/unreadable prod.keys: ")
         << keys.string() << "\n";
  fs::path nand = profile / (lichii ? "nand" : "bis");
  if (lichii) {
<<<<<<< Updated upstream
    const auto config = profile / "config/qt-config.ini";
    const auto useDefault = profileSetting(config, "Data%20Storage",
                                           "nand_directory\\default", error);
    if (!error.empty()) {
      detail << error
             << "\nOpen Lichii once to initialize/configure this profile.\n";
      return keysReady ? ReadinessState::NotChecked
                       : ReadinessState::NeedsSetup;
    }
    const auto value =
        profileSetting(config, "Data%20Storage", "nand_directory", error);
    if (!error.empty() || (useDefault == "false" && value.empty())) {
      detail << (error.empty() ? "Custom Lichii NAND directory is empty."
                               : error)
             << "\n";
      return keysReady ? ReadinessState::NotChecked
                       : ReadinessState::NeedsSetup;
    }
    if (useDefault != "true" && !value.empty())
      nand = configuredProfilePath(value, profile, error);
=======
    nand = lichiiDataPath(profile, "nand_directory", nand, error);
>>>>>>> Stashed changes
    if (!error.empty()) {
      detail << error << "\n";
      return keysReady ? ReadinessState::NotChecked : ReadinessState::NeedsSetup;
    }
  }
  const auto firmware =
      installedNcas(nand / "system/Contents/registered", cancel, detail);
  detail << "Supply your own console keys and install your own firmware using "
            "the emulator. Setup never installs or overwrites these files.\n";
  return keysReady ? firmware : ReadinessState::NeedsSetup;
}

ReadinessCheck emulatorFilesCheck(const std::atomic<bool> &cancel) {
  ReadinessCheck check{"Cores, BIOS and firmware", ReadinessState::Ready, "",
                       "https://docs.libretro.com/guides/bios/",
                       "bash scripts/install_deps.sh --setup"};
  std::ostringstream detail;
  detail << "File checks only: presence does not certify compatibility, "
            "firmware version/completeness, or a valid BIOS dump.\n\n"
            "Default downloadable libretro catalog (optional; native backends "
            "and custom cores can be used instead):\n";
  std::ifstream catalog("scripts/libretro_cores.txt");
  std::string core;
  size_t total = 0, missing = 0;
  if (!catalog) {
    detail << "Cannot read scripts/libretro_cores.txt. Restore the dependency "
              "manifest from your checkout.\n";
    check.state = ReadinessState::NeedsSetup;
  } else {
    while (catalog >> core) {
      if (cancel)
        return check;
      ++total;
      const fs::path path =
          fs::path("third_party/libretro") / (core + "_libretro.so");
      std::ifstream input(path, std::ios::binary);
      char magic[4]{};
      input.read(magic, sizeof(magic));
      if (input.gcount() != 4 || std::memcmp(magic, "\177ELF", 4) != 0) {
        ++missing;
        detail << "Missing/unreadable/invalid core: " << path.string() << "\n";
      }
    }
    if (catalog.bad() || total == 0) {
      detail << "Cannot read a complete, nonempty libretro core manifest.\n";
      check.state = ReadinessState::NeedsSetup;
    }
    detail << total - missing << "/" << total
           << " default core files present (ELF header checked).\n";
    check.automaticInstall = missing != 0;
    if (missing)
      check.state = ReadinessState::NeedsSetup;
  }
  detail << "\nBIOS required by the built-in libretro launchers:\n";
  std::string error;
  const fs::path directory = retroArchSystemDirectory(error);
  if (!error.empty()) {
    detail << error << "\n";
    for (const auto &requirement : kSystemFileRequirements)
      detail << requirement.system << " requires: " << requirement.files
             << "\n";
    check.state = ReadinessState::NeedsSetup;
  } else {
    detail << "Configured system_directory: " << directory.string() << "\n";
    for (const auto &requirement : kSystemFileRequirements) {
      if (cancel)
        return check;
      const auto absent = missingSystemFiles(requirement.files, directory);
      detail << requirement.system << ": ";
      if (absent.empty())
        detail << "required files readable and nonempty.\n";
      else {
        check.state = ReadinessState::NeedsSetup;
        detail << "MISSING (| means choose one; each line is required):\n";
        for (const auto &name : absent)
          detail << "  " << name << " in " << directory.string() << "\n";
      }
    }
  }
  detail << "\nSwitch (Linux Ryubing/Ryujinx preparation):\n";
  if (readableSystemFile("Misc BIOS/prod.keys"))
    detail << "prod.keys: readable source file found.\n";
  else {
    detail
        << "MISSING: Misc BIOS/prod.keys (dump keys from your own console).\n";
    check.state = ReadinessState::NeedsSetup;
  }
  std::error_code ec;
  bool firmware = false;
  const fs::path firmwareDirectory = newestSwitchFirmwareDirectory(error);
  if (!firmwareDirectory.empty()) {
    detail << "Newest firmware source: " << firmwareDirectory.string() << "\n";
    for (fs::directory_iterator files(firmwareDirectory, ec), end;
         !ec && files != end; files.increment(ec)) {
      if (cancel)
        return check;
      if (files->path().extension() == ".nca" &&
          readableSystemFile(files->path()))
        firmware = true;
    }
  }
  if (!error.empty() || ec) {
    detail << (error.empty() ? "Cannot inspect Switch firmware: " + ec.message()
                             : error)
           << "\n";
    check.state = ReadinessState::NeedsSetup;
  } else if (firmware)
    detail << "Firmware source .nca files found in the newest dump. "
              "Installed profile/version completeness is not verified.\n";
  else {
    detail
        << "MISSING: readable .nca files in the newest Misc BIOS/Firmware "
           "X.Y.Z. "
           "Provide your own firmware dump; Ryubing installs it on launch.\n";
    check.state = ReadinessState::NeedsSetup;
  }
  detail << "\n3DS/Citra optional, game-dependent files (not required by every "
            "decrypted game):\n";
  for (const char *name : {"sysdata/boot11.bin", "sysdata/aes_keys.txt",
                           "sysdata/seeddb.bin", "sysdata/shared_font.bin"}) {
    const fs::path path = fs::path("Misc BIOS/user_directory") / name;
    detail << (readableSystemFile(path) ? "Found: "
                                        : "Not supplied (optional): ")
           << path.string() << "\n";
  }
  detail
      << "\nStandalone PS2/PS3/PS4/PS5, Switch 2 and xemu firmware is not "
         "validated by this default-core/BIOS catalog check. Selected modern "
         "sources have separate launcher/profile diagnostic rows. Configure "
         "BIOS/firmware inside "
         "the selected emulator (PCSX2 BIOS, RPCS3 installed dev_flash, "
         "xemu flash/MCPX/HDD, or that emulator's supported console dump). "
         "A file in Misc BIOS is not proof it is installed in those apps.\n"
         "Automatic setup downloads runtime tools/default cores only. "
         "BIOS, console keys and proprietary firmware are never downloaded.";
  check.detail = detail.str();
  if (check.automaticInstall)
    check.action = ReadinessAction::RuntimeDependencies;
  return check;
}

bool existingDirectory(const fs::path &requested, fs::path &directory,
                       std::string &error) {
  std::error_code ec;
  directory = fs::absolute(requested, ec);
  if (ec) {
    error = "Cannot resolve directory: " + ec.message();
    return false;
  }
  while (!fs::exists(directory, ec)) {
    if (ec) {
      error = "Cannot inspect directory: " + ec.message();
      return false;
    }
    const auto link = fs::symlink_status(directory, ec);
    if (ec && ec != std::errc::no_such_file_or_directory) {
      error = "Cannot inspect directory: " + ec.message();
      return false;
    }
    if (fs::is_symlink(link)) {
      error = "Broken directory symlink: " + directory.string();
      return false;
    }
    ec.clear();
    const fs::path parent = directory.parent_path();
    if (parent == directory) {
      error = "No existing parent directory.";
      return false;
    }
    directory = parent;
  }
  if (!fs::is_directory(directory, ec)) {
    error =
        ec ? ec.message() : "Path is not a directory: " + directory.string();
    return false;
  }
  return true;
}

ReadinessCheck writableCheck(const std::string &name, const fs::path &path,
                             bool atomicReplace = false) {
  ReadinessCheck check{name, ReadinessState::NeedsSetup, "", kStorageHelp};
  fs::path directory;
  std::string error;
  if (!existingDirectory(path, directory, error)) {
    check.detail = error + "\nChoose a writable directory before saving.";
    return check;
  }
  std::error_code ec;
  const auto permissions = fs::status(directory, ec).permissions();
  constexpr auto writeBits = fs::perms::owner_write | fs::perms::group_write |
                             fs::perms::others_write;
  constexpr auto executeBits = fs::perms::owner_exec | fs::perms::group_exec |
                               fs::perms::others_exec;
  if (ec || (permissions & writeBits) == fs::perms::none ||
      (permissions & executeBits) == fs::perms::none) {
    check.detail = "Directory is not writable/searchable: " + directory.string() +
                   (ec ? " (" + ec.message() + ")" : "") +
                   "\nCheck ownership and permissions. Privileged users may "
                   "bypass mode bits; this does not certify ordinary-user access.";
    return check;
  }
  std::string pattern = (directory / ".omnicon_write_probe_XXXXXX").string();
  std::vector<char> buffer(pattern.begin(), pattern.end());
  buffer.push_back('\0');
  const int fd = mkostemp(buffer.data(), O_CLOEXEC);
  if (fd < 0) {
    check.detail = "Cannot write to " + directory.string() + ": " +
                   std::strerror(errno) +
                   "\nCheck directory permissions and free space.";
    return check;
  }
  const bool written = write(fd, "1", 1) == 1;
  const int writeError = written ? 0 : errno ? errno : EIO;
  const int closeResult = close(fd);
  const int closeError = closeResult == 0 ? 0 : errno;
  std::string replacement;
  int renameError = 0;
  bool moved = false;
  if (atomicReplace && written && closeResult == 0) {
    std::vector<char> target(pattern.begin(), pattern.end());
    target.push_back('\0');
    const int targetFd = mkostemp(target.data(), O_CLOEXEC);
    if (targetFd < 0)
      renameError = errno;
    else {
      replacement = target.data();
      if (close(targetFd) != 0)
        renameError = errno;
      else if (rename(buffer.data(), replacement.c_str()) != 0)
        renameError = errno;
      else
        moved = true;
    }
  }
  int removeError = 0;
  std::string cleanupFailures;
  if (!moved && unlink(buffer.data()) != 0) {
    removeError = errno;
    cleanupFailures += "\nCannot remove temporary probe: " + std::string(buffer.data());
  }
  if (!replacement.empty() && unlink(replacement.c_str()) != 0) {
    removeError = errno;
    cleanupFailures += "\nCannot remove temporary probe: " + replacement;
  }
  if (!written || closeResult != 0 || renameError || removeError) {
    check.detail = "Write probe failed in " + directory.string() + ": " +
<<<<<<< Updated upstream
                   std::strerror(writeError   ? writeError
                                 : closeError ? closeError
                                              : removeError);
    return check;
  }
  check.state = ReadinessState::Ready;
  check.detail =
      "Writable: " + path.string() +
      "\nMissing directories can be created when needed. "
      "This checks directory access, not existing save-file permissions.";
=======
                   std::strerror(writeError ? writeError
                                           : closeError ? closeError
                                           : renameError ? renameError : removeError) +
                   cleanupFailures;
    return check;
  }
  check.state = ReadinessState::Ready;
  check.detail = "Writable: " + path.string() +
                 (atomicReplace ? "\nTemporary create/replace/remove probe passed."
                                : "\nTemporary create/remove probe passed.") +
                 "\nMissing directories can be created when needed.";
  return check;
}

ReadinessCheck fileAccessCheck(const fs::path &path, bool atomicReplace) {
  ReadinessCheck check{"", ReadinessState::NeedsSetup, "", kStorageHelp};
  std::error_code ec;
  auto status = fs::symlink_status(path, ec);
  if (ec && ec != std::errc::no_such_file_or_directory) {
    check.detail = "Cannot inspect " + path.string() + ": " + ec.message();
    return check;
  }
  if (status.type() == fs::file_type::not_found) {
    check.state = ReadinessState::Ready;
    check.detail = "Not created yet: " + path.string();
    return check;
  }
  const bool link = fs::is_symlink(status);
  if (link)
    status = fs::status(path, ec);
  if (ec || !fs::is_regular_file(status)) {
    check.detail = "Not a readable regular file (possibly a broken link): " +
                   path.string() + (ec ? " (" + ec.message() + ")" : "");
    return check;
  }
  constexpr auto readBits = fs::perms::owner_read | fs::perms::group_read |
                            fs::perms::others_read;
  constexpr auto writeBits = fs::perms::owner_write | fs::perms::group_write |
                             fs::perms::others_write;
  if ((status.permissions() & readBits) == fs::perms::none) {
    check.detail = "No read permission bits: " + path.string();
    return check;
  }
  const auto canOpen = [&](int flags) {
    const int fd = open(path.c_str(), flags | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
      check.detail = "Cannot open " + path.string() + ": " + std::strerror(errno);
      return false;
    }
    if (close(fd) != 0) {
      check.detail = "Cannot close access check for " + path.string() + ": " +
                     std::strerror(errno);
      return false;
    }
    return true;
  };
  if (!canOpen(O_RDONLY))
    return check;
  if (atomicReplace && link) {
    check.state = ReadinessState::NotChecked;
    check.detail = "Symlink requires confirmation: " + path.string() +
                   ". Atomic saving replaces the link, not its target.";
    return check;
  }
  if ((status.permissions() & writeBits) == fs::perms::none) {
    check.state = atomicReplace ? ReadinessState::NotChecked
                                : ReadinessState::NeedsSetup;
    check.detail = "Read-only file: " + path.string() +
        (atomicReplace ? ". Linux atomic replacement may work, but host "
                         "read-only attributes/ACLs require confirmation."
                       : ". This writer needs direct file-write access.");
    return check;
  }
  if (!atomicReplace && !canOpen(O_WRONLY))
    return check;
  check.state = ReadinessState::Ready;
  check.detail = std::string(atomicReplace ? "Readable; parent replacement checked: "
                                         : "Read/write access checked: ") +
                 path.string();
  return check;
}

struct SaveScanStats {
  size_t visited = 0;
  size_t successful = 0;
  size_t problems = 0;
  size_t omitted = 0;
};

ReadinessCheck saveDirectoryAccess(const fs::path &root,
                                   const std::atomic<bool> &cancel,
                                   SaveScanStats &stats) {
  auto check = writableCheck("", root);
  if (check.state != ReadinessState::Ready)
    return check;
  std::ostringstream detail;
  detail << check.detail << "\n";
  const auto report = [&](const ReadinessCheck &result) {
    if (result.state == ReadinessState::NeedsSetup ||
        (result.state == ReadinessState::NotChecked && check.state == ReadinessState::Ready))
      check.state = result.state;
    detail << result.detail << "\n";
  };
  std::error_code ec;
  const bool exists = fs::exists(root, ec);
  if (ec)
    report({"", ReadinessState::NeedsSetup,
            "Cannot inspect " + root.string() + ": " + ec.message(), kStorageHelp});
  else if (exists) {
    for (fs::recursive_directory_iterator files(root, ec), end;
         !ec && files != end; files.increment(ec)) {
      if (cancel)
        return {"", ReadinessState::NotChecked, "Save access check cancelled.", kStorageHelp};
      if (++stats.visited > 1024) {
        report({"", ReadinessState::NotChecked,
                "Native save scan stopped after 1024 entries; remaining files "
                "are unverified in " + root.string(), kStorageHelp});
        break;
      }
      const auto status = files->symlink_status(ec);
      if (ec)
        break;
      ReadinessCheck result;
      if (fs::is_directory(status))
        result = writableCheck("", files->path());
      else {
        const bool directoryLink = fs::is_symlink(status) && files->is_directory(ec);
        result = directoryLink
            ? ReadinessCheck{"", ReadinessState::NotChecked,
                             "Linked save directory not scanned: " + files->path().string(),
                             kStorageHelp}
            : fileAccessCheck(files->path(), false);
      }
      if (result.state != ReadinessState::Ready && stats.problems++ >= 64) {
        if (result.state == ReadinessState::NeedsSetup || check.state == ReadinessState::Ready)
          check.state = result.state;
        ++stats.omitted;
      } else if (result.state != ReadinessState::Ready || stats.successful++ < 16)
        report(result);
    }
    if (ec)
      report({"", ReadinessState::NeedsSetup,
              "Cannot scan " + root.string() + ": " + ec.message(), kStorageHelp});
  }
  check.detail = detail.str();
  return check;
}

std::string saveScanSummary(const SaveScanStats &stats) {
  return "Save entries inspected: " + std::to_string(std::min(stats.visited, size_t{1024})) +
         ". Successful per-file details are limited to the first 16.\n" +
         (stats.omitted ? std::to_string(stats.omitted) +
              " additional problems omitted after the first 64; inspect the listed directories.\n"
                        : "");
}

ReadinessCheck saveAccessCheck(const std::atomic<bool> &cancel) {
  auto check = writableCheck("Save directory and local files (required for saving)",
                             "saves", true);
  if (check.state != ReadinessState::Ready)
    return check;
  std::ostringstream detail;
  detail << check.detail << "\n\nManaged local databases and settings:\n";
  const auto report = [&](const ReadinessCheck &result) {
    if (result.state == ReadinessState::NeedsSetup ||
        (result.state == ReadinessState::NotChecked &&
         check.state == ReadinessState::Ready))
      check.state = result.state;
    detail << result.detail << "\n";
  };
  for (const char *name : {"saves/saves.db", "saves/game_progress.txt",
                           "saves/game_collections.txt", "saves/download_queue.json",
                           "saves/downloaded.json", "saves/download_settings.json",
                           "saves/library_favorites_only", "saves/controller_sdlmap.txt",
                           "saves/console_bindings.conf"}) {
    if (cancel)
      return check;
    const std::string path(name);
    const bool atomic = path == "saves/saves.db" ||
                        path == "saves/game_progress.txt" ||
                        path == "saves/game_collections.txt";
    report(fileAccessCheck(path, atomic));
    if (atomic) {
      const auto staging = path + ".tmp." + std::to_string(getpid());
      std::error_code ec;
      const auto status = fs::symlink_status(staging, ec);
      if (ec && ec != std::errc::no_such_file_or_directory)
        report({"", ReadinessState::NeedsSetup,
                "Cannot inspect staging path " + staging + ": " + ec.message(), kStorageHelp});
      else if (status.type() != fs::file_type::not_found)
        report({"", fs::is_regular_file(status) ? ReadinessState::NotChecked
                                              : ReadinessState::NeedsSetup,
                "Busy/stale save staging path: " + staging +
                    ". Refresh after saving finishes; close OmniCon before "
                    "investigating a persistent obstruction.", kStorageHelp});
    }
  }
  detail << "\nKnown native save directories (not standalone emulator profiles):\n";
  SaveScanStats stats;
  for (const char *root : {"saves/n64/config/save", "third_party/libretro/save",
                           ".omnicon/atari800/save"}) {
    if (cancel)
      return check;
    report(saveDirectoryAccess(root, cancel, stats));
  }
  detail << "\nConfigured RetroArch save directories:\n";
  for (const char *setting : {"savefile_directory", "savestate_directory"}) {
    if (cancel)
      return check;
    std::string error;
    const auto configured = retroArchConfiguredDirectory(setting, error);
    if (!error.empty()) {
      report({"", ReadinessState::NotChecked, error, kStorageHelp});
      continue;
    }
    const auto path = configuredProfilePath(configured.string(), fs::current_path(), error);
    if (!error.empty())
      report({"", ReadinessState::NotChecked, error, kStorageHelp});
    else {
      detail << setting << ": " << path.string() << "\n";
      report(saveDirectoryAccess(path, cancel, stats));
    }
  }
  detail << saveScanSummary(stats);
  detail << "\nChecks never write/truncate existing files or change permissions. "
            "Only uniquely named temporary directory probes are created/replaced/removed. "
            "Read-only/no-read mode bits are reported even if a privileged user "
            "can bypass them. "
            "Check file ownership and host read-only attributes, then Refresh. "
            "Content validity, locks, disk-full races and per-game/wrapper "
            "profile overrides are not certified. Selected standalone save "
            "profiles and remote database access have separate diagnostic rows.";
  check.detail = detail.str();
  return check;
}

ReadinessCheck standaloneSaveCheck(SystemType system,
                                   const modern_console::Launcher &launcher,
                                   const std::string &executable,
                                   const std::atomic<bool> &cancel) {
  ReadinessCheck check{launcher.name + " save profile access",
                       ReadinessState::Ready, "", launcher.helpUrl};
  if (executable.empty() || launcher.core) {
    check.state = ReadinessState::NotChecked;
    check.detail = "Standalone save profile cannot be selected until its "
                   "launcher is available. In-process native save directories "
                   "are checked in the local save-access row.";
    return check;
  }
  std::string error;
  const auto profile = modernProfile(system, launcher, executable, error);
  if (!error.empty()) {
    check.state = ReadinessState::NotChecked;
    check.detail = error + " Custom wrapper/unsupported backend paths are not guessed.";
    return check;
  }
  SaveScanStats stats;
  std::ostringstream detail;
  detail << "Emulator profile: " << profile.string()
         << "\nConfigured global save paths; per-game/wrapper overrides are not certified.\n";
  const auto report = [&](const ReadinessCheck &result) {
    if (result.state == ReadinessState::NeedsSetup ||
        (result.state == ReadinessState::NotChecked && check.state == ReadinessState::Ready))
      check.state = result.state;
    detail << result.detail << "\n";
  };
  if (system == SystemType::PS2) {
    const auto config = profile / "inis/PCSX2.ini";
    const auto cards = profileSetting(config, "Folders", "MemoryCards", error);
    if (!error.empty())
      report({"", ReadinessState::NotChecked, error, launcher.helpUrl});
    else {
      const auto directory = configuredProfilePath(cards.empty() ? "memcards" : cards,
                                                    profile, error);
      if (!error.empty())
        report({"", ReadinessState::NotChecked, error, launcher.helpUrl});
      else {
        report(writableCheck("", directory));
        for (int slot = 1; slot <= 8 && !cancel; ++slot) {
          const auto prefix = "Slot" + std::to_string(slot) + "_";
          const auto enabled = profileSetting(config, "MemoryCards", prefix + "Enable", error);
          if (!error.empty()) {
            report({"", ReadinessState::NotChecked, error, launcher.helpUrl});
            break;
          }
          if (enabled == "false" || enabled == "0" || (enabled.empty() && slot > 2))
            continue;
          if (!enabled.empty() && enabled != "true" && enabled != "1") {
            report({"", ReadinessState::NotChecked,
                    "Invalid memory-card enable flag for " + prefix, launcher.helpUrl});
            continue;
          }
          auto filename = profileSetting(config, "MemoryCards", prefix + "Filename", error);
          if (filename.empty() && slot <= 2)
            filename = slot == 1 ? "Mcd001.ps2" : "Mcd002.ps2";
          if (!error.empty() || filename.empty()) {
            report({"", ReadinessState::NotChecked,
                    error.empty() ? "No filename for enabled memory-card slot." : error,
                    launcher.helpUrl});
            continue;
          }
          const auto card = configuredProfilePath(filename, directory, error);
          if (!error.empty()) {
            report({"", ReadinessState::NotChecked, error, launcher.helpUrl});
            continue;
          }
          report(writableCheck("", card.parent_path()));
          std::error_code ec;
          if (fs::is_directory(card, ec))
            report(saveDirectoryAccess(card, cancel, stats));
          else
            report(fileAccessCheck(card, false));
        }
      }
    }
    const auto states = profileSetting(config, "Folders", "Savestates", error);
    if (!error.empty())
      report({"", ReadinessState::NotChecked, error, launcher.helpUrl});
    else {
      const auto path = configuredProfilePath(states.empty() ? "sstates" : states,
                                               profile, error);
      if (!error.empty())
        report({"", ReadinessState::NotChecked, error, launcher.helpUrl});
      else
        report(saveDirectoryAccess(path, cancel, stats));
    }
  } else if (system == SystemType::PS3) {
    const auto hdd = rpcs3VfsPath(profile, "/dev_hdd0/", profile / "dev_hdd0", error);
    if (!error.empty())
      report({"", ReadinessState::NotChecked, error, launcher.helpUrl});
    else {
      detail << "RPCS3 local user save profiles (all existing users):\n";
      report(saveDirectoryAccess(hdd / "home", cancel, stats));
    }
  } else if (launcher.name.find("Lichii") != std::string::npos) {
    const auto nand = lichiiDataPath(profile, "nand_directory", profile / "nand", error);
    if (!error.empty())
      report({"", ReadinessState::NotChecked, error, launcher.helpUrl});
    else {
      const auto saves = lichiiDataPath(profile, "save_directory", nand / "user/save", error);
      if (!error.empty())
        report({"", ReadinessState::NotChecked, error, launcher.helpUrl});
      else
        report(saveDirectoryAccess(saves, cancel, stats));
    }
  } else
    report(saveDirectoryAccess(profile / "bis/user/save", cancel, stats));
  if (cancel)
    return {check.name, ReadinessState::NotChecked, "Save access check cancelled.",
            launcher.helpUrl};
  detail << saveScanSummary(stats)
         << "Existing save contents and permissions are never changed. "
            "Locks, save validity, quotas and unsupported custom launcher arguments "
            "remain unverified.";
  check.detail = detail.str();
>>>>>>> Stashed changes
  return check;
}

bool markerPath(fs::path &path, std::string &error) {
  const char *home = std::getenv("HOME");
  if (!home || !*home) {
    error = "HOME is not configured; cannot remember first-run setup.";
    return false;
  }
  path = fs::path(home) / ".omnicon" / "setup_seen";
  return true;
}
} // namespace

std::vector<ReadinessCheck>
checkLibraryReadiness(const std::string &coversDir,
                      const std::atomic<bool> &cancel,
                      std::atomic<size_t> *completed) {
  std::vector<ReadinessCheck> checks;
  if (completed)
    *completed = 0;
  const auto add = [&](ReadinessCheck check) {
    checks.push_back(std::move(check));
    if (completed)
      ++*completed;
  };
  if (cancel)
    return checks;
  auto saves = saveAccessCheck(cancel);
  saves.required = true;
  saves.helpUrl =
      "https://github.com/Geckoboy-jo/OmniCon-mk-II#nes-save-states";
  add(std::move(saves));
  if (cancel)
    return checks;
  add(writableCheck("Cover cache (optional)", coversDir));
  if (cancel)
    return checks;
  std::error_code ec;
  const bool roms = fs::is_directory("Roms", ec);
  add({"Local ROM library",
       roms ? ReadinessState::Ready : ReadinessState::Optional,
       ec     ? "Cannot inspect Roms: " + ec.message()
       : roms ? "Roms is available. Game compatibility is checked "
                "by the selected launcher."
              : "Add your game files under Roms or use the import "
                "commands. Store browsing does not require this directory.",
       "https://github.com/Geckoboy-jo/OmniCon-mk-II#bulk-game-imports"});
  if (cancel)
    return checks;
  fs::path storage;
  std::string error;
  if (existingDirectory("Roms", storage, error)) {
    const auto space = fs::space(storage, ec);
    if (ec)
      error = "Cannot check disk space: " + ec.message();
    else {
      std::ostringstream detail;
      detail << std::fixed << std::setprecision(1)
             << static_cast<double>(space.available) / (1024 * 1024 * 1024)
             << " GB available on the download filesystem.\n"
                "Each download also checks its size and the configured storage "
                "limit.";
      add({"Download disk space",
           space.available ? ReadinessState::Ready : ReadinessState::NeedsSetup,
           detail.str(), kStorageHelp});
    }
  }
  if (!error.empty())
    add({"Download disk space", ReadinessState::NeedsSetup, error,
         kStorageHelp});
  for (const char *tool : {"curl", "retroarch", "7z", "unzip"}) {
    if (cancel)
      return checks;
    const char *configured = std::string(tool) == "retroarch"
                                 ? std::getenv("OMNICON_RETROARCH_LAUNCHER")
                                 : nullptr;
    const std::string executable =
        configured && *configured ? configured : tool;
    std::string found = external_launch::findExecutable(executable);
    if (std::string(tool) == "7z" && found.empty())
      for (const char *alias : {"7zz", "7zr"})
        if (!(found = external_launch::findExecutable(alias)).empty())
          break;
    const bool retroarch = std::string(tool) == "retroarch";
    ReadinessCheck toolCheck{
        std::string(tool) + " (optional capability)",
        found.empty() ? ReadinessState::NeedsSetup : ReadinessState::Ready,
        found.empty()
            ? executable + " is not on PATH. Build tools: make deps. "
                           "Runtime tools: bash scripts/install_deps.sh "
                           "--runtime. Local browsing remains available."
            : "Found: " + found +
                  "\nTool presence does not verify cores, firmware, "
                  "content compatibility, or account access.",
        retroarch ? "https://docs.libretro.com/guides/install-gnu/" : kHelp,
        "bash scripts/install_deps.sh --setup"};
    toolCheck.automaticInstall = found.empty();
    if (toolCheck.automaticInstall)
      toolCheck.action = ReadinessAction::RuntimeDependencies;
    add(std::move(toolCheck));
  }
  add(emulatorFilesCheck(cancel));
  return checks;
}

std::vector<ReadinessCheck>
checkModernConsoleReadiness(const std::vector<SystemType> &systems,
                            const std::atomic<bool> &cancel,
                            std::atomic<size_t> *completed) {
  std::vector<ReadinessCheck> checks;
  std::vector<SystemType> seen;
  for (const auto system : systems) {
    if (cancel)
      break;
    if (!modern_console::supports(system) ||
        std::find(seen.begin(), seen.end(), system) != seen.end())
      continue;
    seen.push_back(system);
    const auto launcher = modern_console::launcher(system);
    ReadinessCheck check{launcher.name + " launcher and installed firmware",
                         ReadinessState::NeedsSetup, "", launcher.helpUrl};
    std::ostringstream detail;
    detail << "Selected title/source runtime. Browsing remains available.\n";
    std::string executable;
    if (launcher.core) {
      std::ifstream core(launcher.command, std::ios::binary);
      char magic[4]{};
      core.read(magic, sizeof(magic));
      if (core.gcount() == 4 && std::memcmp(magic, "\177ELF", 4) == 0)
        executable = launcher.command;
      else
        detail << "Missing/unreadable/invalid selected PS2 core: "
               << launcher.command << "\n";
    } else
      executable = external_launch::findExecutable(launcher.command);
    if (executable.empty())
      detail << "MISSING executable/core. "
             << modern_console::missingLauncher(system)
             << "\nConfigured overrides are not repaired by downloading a "
                "different emulator. Open this row's setup documentation.\n";
    else {
      detail << (launcher.core ? "Selected core: " : "Selected executable: ")
             << executable << "\n";
      check.state =
          modernFirmware(system, launcher, executable, cancel, detail);
    }
    detail << "Checks are read-only: no emulator is started, and no BIOS, "
              "keys, firmware, saves, or account files are changed.";
    check.detail = detail.str();
    checks.push_back(std::move(check));
    if (completed)
      ++*completed;
    checks.push_back(standaloneSaveCheck(system, launcher, executable, cancel));
    if (completed)
      ++*completed;
  }
  return checks;
}

pid_t startDependencyInstall(std::string &logPath, std::string &error) {
  error.clear();
  const std::string bash = external_launch::findExecutable("bash");
  const std::string timeout = external_launch::findExecutable("timeout");
  if (bash.empty() || timeout.empty()) {
    error = "Automatic setup needs bash and coreutils timeout on PATH.";
    return -1;
  }
  if (!readableSystemFile("scripts/install_deps.sh")) {
    error = "Automatic setup cannot read scripts/install_deps.sh. "
            "Run OmniCon from its repository directory.";
    return -1;
  }
  const char *home = std::getenv("HOME");
  if (!home || !*home) {
    error = "HOME is missing; cannot create the private setup log.";
    return -1;
  }
  std::error_code ec;
  const fs::path directory = fs::path(home) / ".omnicon";
  fs::create_directories(directory, ec);
  if (ec) {
    error = "Cannot create setup log directory: " + ec.message();
    return -1;
  }
  std::string pattern = (directory / "dependencies_XXXXXX.log").string();
  std::vector<char> name(pattern.begin(), pattern.end());
  name.push_back('\0');
  const int log = mkstemps(name.data(), 4);
  if (log < 0) {
    error =
        "Cannot create private setup log: " + std::string(std::strerror(errno));
    return -1;
  }
  std::vector<std::string> args = {
      timeout, "--kill-after=30s",        "15m",
      bash,    "scripts/install_deps.sh", "--setup"};
  std::vector<char *> argv;
  for (auto &arg : args)
    argv.push_back(arg.data());
  argv.push_back(nullptr);
  const pid_t pid = fork();
  if (pid == 0) {
    if (setsid() < 0 || dup2(log, STDOUT_FILENO) < 0 ||
        dup2(log, STDERR_FILENO) < 0)
      _exit(127);
    if (log > STDERR_FILENO)
      close(log);
    const int null = ::open("/dev/null", O_RDONLY);
    if (null < 0 || dup2(null, STDIN_FILENO) < 0)
      _exit(127);
    if (null != STDIN_FILENO)
      close(null);
    execv(argv[0], argv.data());
    _exit(127);
  }
  const int forkError = errno;
  close(log);
  if (pid < 0) {
    unlink(name.data());
    error = "Cannot start automatic setup: " +
            std::string(std::strerror(forkError));
    return -1;
  }
  logPath = name.data();
  return pid;
}

bool readSetupSeen(bool &seen, std::string &error) {
  seen = false;
  error.clear();
  fs::path path;
  if (!markerPath(path, error))
    return false;
  std::error_code ec;
  const auto status = fs::symlink_status(path, ec);
  if (status.type() == fs::file_type::not_found &&
      (!ec || ec == std::errc::no_such_file_or_directory))
    return true;
  if (ec || !fs::is_regular_file(status)) {
    error = "Cannot read first-run setup marker: " +
            (ec ? ec.message() : "expected a regular file.");
    return false;
  }
  std::ifstream file(path);
  std::string line;
  if (!std::getline(file, line) || line != "1") {
    error =
        "Cannot read first-run setup marker: unreadable or invalid content.";
    return false;
  }
  seen = true;
  return true;
}

bool rememberSetupSeen(std::string &error) {
  error.clear();
  fs::path path;
  if (!markerPath(path, error))
    return false;
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  if (ec) {
    error = "Cannot create setup settings directory: " + ec.message();
    return false;
  }
  std::string pattern = path.string() + ".XXXXXX";
  std::vector<char> buffer(pattern.begin(), pattern.end());
  buffer.push_back('\0');
  const int fd = mkstemp(buffer.data());
  if (fd < 0) {
    error = "Cannot create setup marker: " + std::string(std::strerror(errno));
    return false;
  }
  const bool written = write(fd, "1\n", 2) == 2;
  const int writeError = written ? 0 : errno ? errno : EIO;
  const int closeResult = close(fd);
  const int closeError = closeResult == 0 ? 0 : errno;
  if (!written || closeResult != 0) {
    error = "Cannot write setup marker: " +
            std::string(std::strerror(writeError ? writeError : closeError));
  } else {
    fs::rename(buffer.data(), path, ec);
    if (ec)
      error = "Cannot save setup marker: " + ec.message();
  }
  if (!error.empty()) {
    if (unlink(buffer.data()) != 0)
      error += "; cannot remove temporary marker: " +
               std::string(std::strerror(errno));
    return false;
  }
  return true;
}

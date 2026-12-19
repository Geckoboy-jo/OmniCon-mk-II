#include "LibraryReadiness.hpp"
#include "ExternalLaunchUtils.hpp"
#include "SystemFileRequirements.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <fcntl.h>
#include <iomanip>
#include <sstream>
#include <unistd.h>

namespace {
namespace fs = std::filesystem;
constexpr const char *kHelp =
    "https://github.com/Geckoboy-jo/OmniCon-mk-II#dependencies";
constexpr const char *kStorageHelp =
    "https://github.com/Geckoboy-jo/OmniCon-mk-II#download-storage-and-favorites";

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
      const fs::path path = fs::path("third_party/libretro") /
                            (core + "_libretro.so");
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
      detail << requirement.system << " requires: " << requirement.files << "\n";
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
    detail << "MISSING: Misc BIOS/prod.keys (dump keys from your own console).\n";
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
                            : error) << "\n";
    check.state = ReadinessState::NeedsSetup;
  } else if (firmware)
    detail << "Firmware source .nca files found in the newest dump. "
              "Installed profile/version completeness is not verified.\n";
  else {
    detail << "MISSING: readable .nca files in the newest Misc BIOS/Firmware X.Y.Z. "
              "Provide your own firmware dump; Ryubing installs it on launch.\n";
    check.state = ReadinessState::NeedsSetup;
  }
  detail << "\n3DS/Citra optional, game-dependent files (not required by every "
            "decrypted game):\n";
  for (const char *name : {"sysdata/boot11.bin", "sysdata/aes_keys.txt",
                           "sysdata/seeddb.bin", "sysdata/shared_font.bin"}) {
    const fs::path path = fs::path("Misc BIOS/user_directory") / name;
    detail << (readableSystemFile(path) ? "Found: " : "Not supplied (optional): ")
           << path.string() << "\n";
  }
  detail << "\nStandalone PS2/PS3/PS4/PS5, Switch 2 and xemu firmware is not "
            "validated by these file checks. Configure BIOS/firmware inside "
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
    const fs::path parent = directory.parent_path();
    if (parent == directory) {
      error = "No existing parent directory.";
      return false;
    }
    directory = parent;
  }
  if (!fs::is_directory(directory, ec)) {
    error = ec ? ec.message() : "Path is not a directory: " + directory.string();
    return false;
  }
  return true;
}

ReadinessCheck writableCheck(const std::string &name, const fs::path &path) {
  ReadinessCheck check{name, ReadinessState::NeedsSetup, "", kStorageHelp};
  fs::path directory;
  std::string error;
  if (!existingDirectory(path, directory, error)) {
    check.detail = error + "\nChoose a writable directory before saving.";
    return check;
  }
  std::string pattern = (directory / ".omnicon_write_probe_XXXXXX").string();
  std::vector<char> buffer(pattern.begin(), pattern.end());
  buffer.push_back('\0');
  const int fd = mkstemp(buffer.data());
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
  const int removeResult = unlink(buffer.data());
  const int removeError = removeResult == 0 ? 0 : errno;
  if (!written || closeResult != 0 || removeResult != 0) {
    check.detail = "Write probe failed in " + directory.string() + ": " +
                   std::strerror(writeError ? writeError
                                           : closeError ? closeError : removeError);
    return check;
  }
  check.state = ReadinessState::Ready;
  check.detail = "Writable: " + path.string() +
                 "\nMissing directories can be created when needed. "
                 "This checks directory access, not existing save-file permissions.";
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
  auto saves = writableCheck("Save directory (required for saving)", "saves");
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
  add({"Local ROM library", roms ? ReadinessState::Ready
                                             : ReadinessState::Optional,
                    ec ? "Cannot inspect Roms: " + ec.message()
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
                "Each download also checks its size and the configured storage limit.";
      add({"Download disk space",
                        space.available ? ReadinessState::Ready
                                        : ReadinessState::NeedsSetup,
                        detail.str(), kStorageHelp});
    }
  }
  if (!error.empty())
    add({"Download disk space", ReadinessState::NeedsSetup,
         error, kStorageHelp});
  for (const char *tool : {"curl", "retroarch", "7z", "unzip"}) {
    if (cancel)
      return checks;
    const char *configured = std::string(tool) == "retroarch"
                                 ? std::getenv("OMNICON_RETROARCH_LAUNCHER")
                                 : nullptr;
    const std::string executable = configured && *configured ? configured : tool;
    std::string found = external_launch::findExecutable(executable);
    if (std::string(tool) == "7z" && found.empty())
      for (const char *alias : {"7zz", "7zr"})
        if (!(found = external_launch::findExecutable(alias)).empty())
          break;
    const bool retroarch = std::string(tool) == "retroarch";
    ReadinessCheck toolCheck{std::string(tool) + " (optional capability)",
                      found.empty() ? ReadinessState::NeedsSetup
                                    : ReadinessState::Ready,
                      found.empty()
                          ? executable +
                                " is not on PATH. Build tools: make deps. "
                                "Runtime tools: bash scripts/install_deps.sh "
                                "--runtime. Local browsing remains available."
                          : "Found: " + found +
                                "\nTool presence does not verify cores, firmware, "
                                "content compatibility, or account access.",
                      retroarch ? "https://docs.libretro.com/guides/install-gnu/"
                                : kHelp,
                      "bash scripts/install_deps.sh --setup"};
    toolCheck.automaticInstall = found.empty();
    if (toolCheck.automaticInstall)
      toolCheck.action = ReadinessAction::RuntimeDependencies;
    add(std::move(toolCheck));
  }
  add(emulatorFilesCheck(cancel));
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
    error = "Cannot create private setup log: " + std::string(std::strerror(errno));
    return -1;
  }
  std::vector<std::string> args = {
      timeout, "--kill-after=30s", "15m", bash, "scripts/install_deps.sh", "--setup"};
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
    error = "Cannot read first-run setup marker: unreadable or invalid content.";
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

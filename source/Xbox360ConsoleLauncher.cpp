#include "ConsoleLaunchers.hpp"
#include "ShellMessage.hpp"
#include "Xbox360Content.hpp"

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <gnu/libc-version.h>
#include <iostream>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace {

// First of the given command names that is executable somewhere on PATH.
std::string findOnPath(std::initializer_list<const char *> names) {
  const char *pathEnv = std::getenv("PATH");
  if (!pathEnv)
    return "";
  for (const char *name : names) {
    std::stringstream dirs(pathEnv);
    std::string dir;
    while (std::getline(dirs, dir, ':')) {
      if (dir.empty())
        continue;
      const std::filesystem::path candidate = std::filesystem::path(dir) / name;
      if (access(candidate.c_str(), X_OK) == 0)
        return name;
    }
  }
  return "";
}

bool glibcAtLeast(int major, int minor) {
  int haveMajor = 0, haveMinor = 0;
  if (std::sscanf(gnu_get_libc_version(), "%d.%d", &haveMajor, &haveMinor) != 2)
    return true;
  return haveMajor > major || (haveMajor == major && haveMinor >= minor);
}

bool sharedWslPath(const std::filesystem::path &path) {
  const auto normalized = std::filesystem::absolute(path).lexically_normal();
  const auto relative = normalized.lexically_relative("/mnt");
  if (relative.empty())
    return false;
  const std::string drive = relative.begin()->string();
  return drive.size() == 1 &&
         std::isalpha(static_cast<unsigned char>(drive[0]));
}

bool wslHasXenia(const std::string &wsl, const std::string &distro) {
  const pid_t pid = fork();
  if (pid < 0)
    return false;
  if (pid == 0) {
    execlp(wsl.c_str(), wsl.c_str(), "-d", distro.c_str(), "--exec", "sh", "-c",
           "test -x \"$HOME/.local/bin/xenia_canary\" || "
           "command -v xenia_canary >/dev/null",
           static_cast<char *>(nullptr));
    _exit(127);
  }
  int status = 0;
  while (waitpid(pid, &status, 0) < 0) {
    if (errno != EINTR)
      return false;
  }
  return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

} // namespace

bool Xbox360ConsoleLauncher::launch(const std::string &contentPath) const {
  xbox360::XeniaSettings settings;
  std::string settingsError;
  if (!xbox360::xeniaSettings(settings, settingsError)) {
    std::cerr << "[Xbox 360] " << settingsError << "\n";
    postShellMessage("Xbox 360: " + settingsError);
    return false;
  }
  if ((settings.launcher.empty() || !settings.wslDistro.empty()) &&
      xbox360::isNonXboxIso(contentPath)) {
    const std::string message =
        "Xbox 360: This is an ISO-9660 disc, not a recognized Xbox 360 disc "
        "image. Xenia needs an Xbox 360 game dump.";
    std::cerr << "[Xbox 360] " << message << "\n";
    postShellMessage(message);
    return false;
  }
  if (!settings.wslDistro.empty()) {
    const std::string wsl = findOnPath({"wsl.exe"});
    if (settings.contentRoot.empty() || !sharedWslPath(settings.contentRoot) ||
        !sharedWslPath(contentPath) || wsl.empty()) {
      postShellMessage("Xbox 360: WSL launcher requires wsl.exe and game and "
                       "OMNICON_XENIA_CONTENT_ROOT paths under /mnt/<drive>.");
      return false;
    }
    if (!wslHasXenia(wsl, settings.wslDistro)) {
      postShellMessage("Xbox 360: install Xenia in the selected WSL "
                       "distribution with scripts/install_deps.sh --xenia.");
      return false;
    }
    return launchExternalApplication(
        wsl, {"-d", settings.wslDistro, "--exec", "sh", "-c",
              "if [ -x \"$HOME/.local/bin/xenia_canary\" ]; then "
              "exec \"$HOME/.local/bin/xenia_canary\" \"$@\"; "
              "else exec xenia_canary \"$@\"; fi",
              "omnicon-xenia",
              "--fullscreen=true",
              "--content_root=" +
                  std::filesystem::absolute(settings.contentRoot).string(),
              std::filesystem::absolute(contentPath).string()});
  }
  const std::string launcher = !settings.launcher.empty()
                                   ? settings.launcher
                                   : findOnPath({"xenia_canary", "xenia"});
  if (launcher.empty()) {
    std::cerr << "[Xbox 360] Xenia was not found. Run scripts/install_deps.sh "
                 "--runtime "
                 "(installs xenia_canary) or set OMNICON_XBOX360_LAUNCHER.\n";
    postShellMessage(
        "Xbox 360: Xenia is not installed. Run scripts/install_deps.sh "
        "--runtime or set OMNICON_XBOX360_LAUNCHER.");
    return false;
  }
  // The xenia_canary Linux build needs glibc 2.38+ (Ubuntu 24.04 or newer).
  if (launcher == "xenia_canary" && !glibcAtLeast(2, 38)) {
    std::cerr
        << "[Xbox 360] xenia_canary needs glibc 2.38+ but this system has "
        << gnu_get_libc_version()
        << ". Upgrade to Ubuntu 24.04+ or set "
           "OMNICON_XBOX360_LAUNCHER to a working Xenia.\n";
    postShellMessage(
        std::string(
            "Xbox 360: xenia_canary needs glibc 2.38+ (this system has ") +
        gnu_get_libc_version() + "). Upgrade to Ubuntu 24.04 or newer.");
    return false;
  }
  std::vector<std::string> arguments;
  arguments.push_back("--fullscreen=true");
  if (!settings.contentRoot.empty())
    arguments.push_back(
        "--content_root=" +
        std::filesystem::absolute(settings.contentRoot).string());
  arguments.push_back(std::filesystem::absolute(contentPath).string());
  return launchExternalApplication(launcher, arguments);
}

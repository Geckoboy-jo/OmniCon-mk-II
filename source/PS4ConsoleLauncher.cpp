#include "PS4ConsoleLauncher.hpp"
#include "PS4Content.hpp"
#include "ShellMessage.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace {
namespace fs = std::filesystem;

std::string findExecutable(const std::string &name) {
  const auto executableFile = [](const fs::path &path) {
    std::error_code ec;
    return fs::is_regular_file(path, ec) && access(path.c_str(), X_OK) == 0;
  };
  if (name.find('/') != std::string::npos)
    return executableFile(name) ? name : "";
  const char *path = std::getenv("PATH");
  if (!path)
    return "";
  std::stringstream dirs(path);
  std::string dir;
  while (std::getline(dirs, dir, ':')) {
    const fs::path candidate = fs::path(dir.empty() ? "." : dir) / name;
    if (executableFile(candidate))
      return candidate.string();
  }
  return "";
}

bool windowsPath(const fs::path &path, std::string &result, std::string &error) {
  int output[2];
  if (pipe(output) != 0) {
    error = std::string("Cannot create wslpath pipe: ") + std::strerror(errno);
    return false;
  }
  const pid_t pid = fork();
  if (pid < 0) {
    error = std::string("Cannot start wslpath: ") + std::strerror(errno);
    close(output[0]);
    close(output[1]);
    return false;
  }
  if (pid == 0) {
    close(output[0]);
    if (dup2(output[1], STDOUT_FILENO) < 0)
      _exit(127);
    close(output[1]);
    execlp("wslpath", "wslpath", "-w", path.c_str(), nullptr);
    _exit(127);
  }
  close(output[1]);
  result.clear();
  char buf[1024];
  ssize_t size;
  do {
    size = read(output[0], buf, sizeof(buf));
    if (size > 0)
      result.append(buf, static_cast<size_t>(size));
  } while (size > 0 || (size < 0 && errno == EINTR));
  const int readError = size < 0 ? errno : 0;
  close(output[0]);
  int status = 0;
  pid_t waited;
  do {
    waited = waitpid(pid, &status, 0);
  } while (waited < 0 && errno == EINTR);
  while (!result.empty() && (result.back() == '\n' || result.back() == '\r'))
    result.pop_back();
  if (readError || waited < 0 || !WIFEXITED(status) ||
      WEXITSTATUS(status) != 0 || result.empty()) {
    error = "Cannot convert game path for Windows shadPS4 using wslpath.";
    return false;
  }
  return true;
}
} // namespace

bool PS4ConsoleLauncher::launch(const std::string &contentPath) const {
  auto fail = [](const std::string &reason) {
    std::cerr << "[PS4] " << reason << "\n";
    postShellMessage("PS4: " + reason);
    return false;
  };
  fs::path target;
  std::string error;
  fs::path package;
  std::error_code contentError;
  if (fs::is_regular_file(contentPath, contentError) &&
      ps4::lower(fs::path(contentPath).extension().string()) == ".pkg") {
    package = contentPath;
  } else if (!ps4::resolveGame(contentPath, target, error)) {
    if (error.rfind("PS4 PKG", 0) != 0 ||
        !ps4::findContainer(contentPath, package, error) ||
        ps4::lower(package.extension().string()) != ".pkg")
      return fail(error);
  }

  const char *configured = std::getenv("OMNICON_PS4_LAUNCHER");
  std::string launcher;
  if (configured && *configured) {
    launcher = findExecutable(configured);
    if (launcher.empty())
      return fail(std::string("Configured shadPS4 executable not found: ") +
                  configured);
  } else {
    const char *interop = std::getenv("WSL_INTEROP");
    if (interop && *interop)
      launcher = findExecutable("third_party/shadps4-windows/shadPS4.exe");
    if (launcher.empty())
      launcher = findExecutable("third_party/shadps4-linux/Shadps4-sdl.AppImage");
    if (launcher.empty())
      launcher = findExecutable("shadPS4");
    if (launcher.empty())
      launcher = findExecutable("shadps4");
  }
  if (launcher.empty())
    return fail("Install shadPS4 and set OMNICON_PS4_LAUNCHER to its "
                "executable.");

  std::error_code ec;
  if (!package.empty()) {
    std::string extractor;
    const char *configuredExtractor = std::getenv("OMNICON_PS4_PKG_EXTRACTOR");
    if (configuredExtractor && *configuredExtractor) {
      extractor = findExecutable(configuredExtractor);
      if (extractor.empty())
        return fail(std::string("Configured PS4 PKG extractor not found: ") +
                    configuredExtractor);
    } else {
      extractor = findExecutable("third_party/orbis/orbis.AppImage");
      if (extractor.empty())
        extractor = findExecutable("orbis");
    }
    if (extractor.empty())
      return fail("PS4 PKG extractor not found; run "
                  "scripts/install_ps4_pkg_extractor.sh or set "
                  "OMNICON_PS4_PKG_EXTRACTOR.");
    const fs::path script = fs::absolute("scripts/ps4_pkg_launch.sh", ec);
    if (ec || !fs::is_regular_file(script, ec) || ec)
      return fail("PS4 PKG launch helper not found.");
    const fs::path absolutePackage = fs::absolute(package, ec);
    if (ec)
      return fail("Cannot resolve PS4 package path: " + ec.message());
    if (launcher.find('/') != std::string::npos) {
      launcher = fs::absolute(launcher, ec).string();
      if (ec)
        return fail("Cannot resolve shadPS4 path: " + ec.message());
    }
    if (extractor.find('/') != std::string::npos) {
      extractor = fs::absolute(extractor, ec).string();
      if (ec)
        return fail("Cannot resolve PS4 extractor path: " + ec.message());
    }
    if (!launchExternalApplication("bash", {script.string(),
                                             absolutePackage.string(),
                                             extractor, launcher}))
      return fail("Could not start PS4 package preparation.");
    postShellMessage("Preparing PS4 package; see terminal for progress.");
    return true;
  }
  const fs::path absolute = fs::absolute(target, ec);
  if (ec)
    return fail("Cannot resolve PS4 game path: " + ec.message());
  std::string argument = absolute.string();
  if (ps4::lower(fs::path(launcher).extension().string()) == ".exe" &&
      !windowsPath(absolute, argument, error))
    return fail(error);

  std::cerr << "[PS4] Starting shadPS4: " << launcher << "\n";
  if (!launchExternalApplication(launcher, {"--fullscreen", "true", argument}))
    return fail("Could not start shadPS4; see the terminal for details.");
  return true;
}

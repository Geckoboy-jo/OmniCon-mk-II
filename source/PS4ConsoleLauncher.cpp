#include "PS4ConsoleLauncher.hpp"
#include "ExternalLaunchUtils.hpp"
#include "PS4Content.hpp"
#include "ShellMessage.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <unistd.h>

namespace {
namespace fs = std::filesystem;
using external_launch::findExecutable;
using external_launch::windowsPath;
} // namespace

bool PS4ConsoleLauncher::launch(const std::string &contentPath) const {
  return launch(contentPath, -1);
}

bool PS4ConsoleLauncher::launch(const std::string &contentPath,
                                int readyFd) const {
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
    std::vector<std::string> arguments = {script.string(),
                                          absolutePackage.string(), extractor,
                                          launcher};
    if (readyFd >= 0)
      arguments.push_back(std::to_string(readyFd));
    const bool started =
        readyFd >= 0
            ? launchExternalApplicationWithFd("bash", arguments, readyFd)
            : launchExternalApplication("bash", arguments);
    if (!started)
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
  if (readyFd >= 0) {
    const char ready = 'R';
    ssize_t written;
    do {
      written = write(readyFd, &ready, 1);
    } while (written < 0 && errno == EINTR);
    if (written != 1) {
      std::cerr << "[PS4] Could not notify the library that shadPS4 started.\n";
      postShellMessage("PS4 started, but the library could not be hidden.");
    }
  }
  return true;
}

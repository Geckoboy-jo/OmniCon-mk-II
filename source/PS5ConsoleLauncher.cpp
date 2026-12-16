#include "PS5ConsoleLauncher.hpp"
#include "ExternalLaunchUtils.hpp"
#include "PS5Content.hpp"
#include "ShellMessage.hpp"

#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <unistd.h>

namespace fs = std::filesystem;

bool PS5ConsoleLauncher::launch(const std::string &contentPath) const {
  return launch(contentPath, -1);
}

bool PS5ConsoleLauncher::launch(const std::string &contentPath,
                                int readyFd) const {
  auto fail = [](const std::string &reason) {
    std::cerr << "[PS5] " << reason << "\n";
    postShellMessage("PS5: " + reason);
    return false;
  };
  fs::path target;
  std::string error;
  if (!ps5::resolveGame(contentPath, target, error))
    return fail(error);

  const char *configured = std::getenv("OMNICON_PS5_LAUNCHER");
  std::string launcher;
  if (configured && *configured) {
    launcher = external_launch::findExecutable(configured);
    if (launcher.empty())
      return fail(std::string("Configured SharpEmu executable not found: ") +
                  configured);
  } else {
    const char *interop = std::getenv("WSL_INTEROP");
    if (interop && *interop)
      launcher = external_launch::findExecutable(
          "third_party/sharpemu-windows/SharpEmu.exe");
    if (launcher.empty())
      launcher = external_launch::findExecutable(
          "third_party/sharpemu-linux/SharpEmu");
    if (launcher.empty())
      launcher = external_launch::findExecutable("SharpEmu");
  }
  if (launcher.empty())
    return fail("Install SharpEmu and set OMNICON_PS5_LAUNCHER to its "
                "executable.");

  std::error_code ec;
  const fs::path absolute = fs::absolute(target, ec);
  if (ec)
    return fail("Cannot resolve PS5 game path: " + ec.message());
  std::string argument = absolute.string();
  if (ps4::lower(fs::path(launcher).extension().string()) == ".exe" &&
      !external_launch::windowsPath(absolute, argument, error))
    return fail(error);

  std::cerr << "[PS5] Starting SharpEmu: " << launcher << "\n";
  if (!launchExternalApplication(launcher,
                                 {argument, "--window-mode=borderless"}))
    return fail("Could not start SharpEmu; see the terminal for details.");
  if (readyFd >= 0) {
    const char ready = 'R';
    ssize_t written;
    do {
      written = write(readyFd, &ready, 1);
    } while (written < 0 && errno == EINTR);
    if (written != 1) {
      std::cerr
          << "[PS5] Could not notify the library that SharpEmu started.\n";
      postShellMessage("PS5 started, but the library could not be hidden.");
    }
  }
  return true;
}

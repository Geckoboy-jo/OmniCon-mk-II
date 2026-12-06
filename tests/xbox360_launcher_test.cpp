#include "../source/ConsoleLaunchers.hpp"
#include "../source/Xbox360Content.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
static std::string message;
static std::string launched;
static std::vector<std::string> arguments;

void postShellMessage(const std::string &text) { message = text; }

bool ConsoleLauncher::launchExternalApplication(
    const std::string &launcher, const std::vector<std::string> &args) {
  launched = launcher;
  arguments = args;
  return true;
}

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path directory(argv[1]);
  const fs::path fakeWsl = directory / "wsl.exe";
  std::ofstream(fakeWsl) << "#!/bin/sh\nexit 0\n";
  fs::permissions(fakeWsl, fs::perms::owner_all);
  assert(setenv("PATH", directory.c_str(), 1) == 0);
  assert(setenv("OMNICON_XENIA_WSL_DISTRO", "Ubuntu-24.04", 1) == 0);
  assert(unsetenv("OMNICON_XENIA_CONTENT_ROOT") == 0);
  Xbox360ConsoleLauncher launcher;
  assert(!launcher.launch("/mnt/c/game.iso"));
  assert(message.find("CONTENT_ROOT") != std::string::npos);
  assert(setenv("OMNICON_XENIA_CONTENT_ROOT", "/mnt/c/content", 1) == 0);
  assert(!launcher.launch("/home/user/game.iso"));
  assert(launcher.launch("/mnt/c/game.iso"));
  assert(launched == "wsl.exe");
  assert(arguments.size() == 9);
  assert(arguments[0] == "-d" && arguments[1] == "Ubuntu-24.04");
  assert(arguments[7] == "--content_root=/mnt/c/content");
  assert(arguments[8] == "/mnt/c/game.iso");
  std::string error;
  assert(xbox360::contentRoot(error) == "/mnt/c/content");
  assert(unsetenv("OMNICON_XENIA_WSL_DISTRO") == 0);
  assert(setenv("OMNICON_XBOX360_LAUNCHER", "/bin/true", 1) == 0);
  assert(launcher.launch("/mnt/c/game.iso"));
  assert(launched == "/bin/true");
  assert(arguments.size() == 2);
  assert(arguments[0] == "--content_root=/mnt/c/content");
}

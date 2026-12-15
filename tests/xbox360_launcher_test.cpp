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
    const std::string &launcher, const std::vector<std::string> &args,
    const std::string &) {
  launched = launcher;
  arguments = args;
  return true;
}

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path directory(argv[1]);
  assert(setenv("HOME", directory.c_str(), 1) == 0);
  assert(unsetenv("OMNICON_XBOX360_LAUNCHER") == 0);
  const fs::path iso = directory / "pc.iso";
  {
    std::ofstream out(iso, std::ios::binary);
    out.seekp(0x8001);
    out << "CD001";
  }
  assert(xbox360::isNonXboxIso(iso));
  Xbox360ConsoleLauncher launcher;
  assert(!launcher.launch(iso.string()));
  assert(message.find("ISO-9660") != std::string::npos);
  {
    std::fstream out(iso, std::ios::binary | std::ios::in | std::ios::out);
    out.seekp(0x10000);
    out << "MICROSOFT*XBOX*MEDIA";
  }
  assert(!xbox360::isNonXboxIso(iso));
  const fs::path fakeWsl = directory / "wsl.exe";
  std::ofstream(fakeWsl) << "#!/bin/sh\n[ \"$3\" = --exec ]\n";
  fs::permissions(fakeWsl, fs::perms::owner_all);
  assert(setenv("PATH", directory.c_str(), 1) == 0);
  assert(setenv("OMNICON_XENIA_WSL_DISTRO", "Ubuntu-24.04", 1) == 0);
  assert(unsetenv("OMNICON_XENIA_CONTENT_ROOT") == 0);
  assert(!launcher.launch("/mnt/c/game.iso"));
  assert(message.find("CONTENT_ROOT") != std::string::npos);
  assert(setenv("OMNICON_XENIA_CONTENT_ROOT", "/mnt/c/content", 1) == 0);
  assert(!launcher.launch("/home/user/game.iso"));
  assert(launcher.launch("/mnt/c/game.iso"));
  assert(launched == "wsl.exe");
  assert(arguments.size() == 10);
  assert(arguments[0] == "-d" && arguments[1] == "Ubuntu-24.04");
  assert(arguments[2] == "--exec");
  assert(arguments[7] == "--fullscreen=true");
  assert(arguments[8] == "--content_root=/mnt/c/content");
  assert(arguments[9] == "/mnt/c/game.iso");
  std::string error;
  assert(xbox360::contentRoot(error) == "/mnt/c/content");
  assert(unsetenv("OMNICON_XENIA_WSL_DISTRO") == 0);
  assert(setenv("OMNICON_XBOX360_LAUNCHER", "/bin/true", 1) == 0);
  assert(launcher.launch("/mnt/c/game.iso"));
  assert(launched == "/bin/true");
  assert(arguments.size() == 3);
  assert(arguments[0] == "--fullscreen=true");
  assert(arguments[1] == "--content_root=/mnt/c/content");

  assert(unsetenv("OMNICON_XBOX360_LAUNCHER") == 0);
  assert(unsetenv("OMNICON_XENIA_CONTENT_ROOT") == 0);
  fs::create_directories(directory / ".omnicon");
  {
    std::ofstream config(directory / ".omnicon" / "xenia.conf");
    config << "wsl_distro=Ubuntu-24.04\ncontent_root=/mnt/c/config content\n";
  }
  assert(launcher.launch("/mnt/c/game.iso"));
  assert(launched == "wsl.exe");
  assert(arguments[1] == "Ubuntu-24.04");
  assert(arguments[2] == "--exec");
  assert(arguments[8] == "--content_root=/mnt/c/config content");
  assert(xbox360::contentRoot(error) == "/mnt/c/config content");
  assert(setenv("OMNICON_XENIA_CONTENT_ROOT", "/mnt/c/override", 1) == 0);
  assert(xbox360::contentRoot(error) == "/mnt/c/override");
  assert(launcher.launch("/mnt/c/game.iso"));
  assert(arguments[8] == "--content_root=/mnt/c/override");
  assert(setenv("OMNICON_XBOX360_LAUNCHER", "/bin/true", 1) == 0);
  assert(launcher.launch("/mnt/c/game.iso"));
  assert(launched == "/bin/true");
  assert(unsetenv("OMNICON_XBOX360_LAUNCHER") == 0);
  {
    std::ofstream config(directory / ".omnicon" / "xenia.conf");
    config << "launcher=/bin/true\ncontent_root=/mnt/c/native-content\n";
  }
  assert(unsetenv("OMNICON_XENIA_CONTENT_ROOT") == 0);
  assert(launcher.launch("/mnt/c/game.iso"));
  assert(launched == "/bin/true");
  assert(arguments[1] == "--content_root=/mnt/c/native-content");
  assert(xbox360::contentRoot(error) == "/mnt/c/native-content");
  {
    std::ofstream config(directory / ".omnicon" / "xenia.conf");
    config << "invalid-setting\n";
  }
  assert(!launcher.launch("/mnt/c/game.iso"));
  assert(message.find("Invalid Xenia settings") != std::string::npos);
}

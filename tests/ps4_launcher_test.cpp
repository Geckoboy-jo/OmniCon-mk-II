#include "../source/PS4ConsoleLauncher.hpp"
#include "../source/PS4Content.hpp"
#include "../source/GameLibrary.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

static std::string launched;
static std::vector<std::string> arguments;
static std::string message;
static int inherited = -1;

bool ConsoleLauncher::launchExternalApplication(
    const std::string &launcher, const std::vector<std::string> &args,
    const std::string &) {
  launched = launcher;
  arguments = args;
  return true;
}

bool ConsoleLauncher::launchExternalApplicationWithFd(
    const std::string &launcher, const std::vector<std::string> &args, int fd) {
  inherited = fd;
  return launchExternalApplication(launcher, args);
}

void postShellMessage(const std::string &text) { message = text; }

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root = fs::absolute(argv[1]);
  fs::current_path(root);
  const fs::path games = root / "roms/ps4";
  fs::create_directories(games / "Game/sce_sys");
  fs::create_directories(games / "Game-patch");
  fs::create_directories(games / "Multiple/A");
  fs::create_directories(games / "Multiple/B");
  std::ofstream(games / "Game/eboot.bin") << "game";
  std::ofstream(games / "Game/sce_sys/param.sfo") << "metadata";
  std::ofstream(games / "Game-patch/eboot.bin") << "update";
  std::ofstream(games / "Multiple/A/eboot.bin") << "first";
  std::ofstream(games / "Multiple/B/eboot.bin") << "second";
  std::ofstream(games / "install.pkg") << "package";
  std::ofstream(games / "unsupported.iso") << "disc";
  std::ofstream(games / "not-game.txt") << "ignored";
  fs::create_directories(games / "_omnicon_ps4_Managed Game");
  std::ofstream(games / "_omnicon_ps4_Managed Game/.omnicon-ps4") << "managed";
  std::ofstream(games / "_omnicon_ps4_Managed Game/eboot.bin") << "game";

  assert(GameLibrary::systemFromName("PS4") == SystemType::PS4);
  assert(GameLibrary::systemFromName("PlayStation 4") == SystemType::PS4);
  assert(GameLibrary::systemFromUrl("https://example.test/roms_ps4/games") ==
         SystemType::PS4);
  assert(GameLibrary::systemFromExtension(".pkg") == SystemType::PS3);
  assert(GameLibrary::systemDirName(SystemType::PS4) == "ps4");
  GameLibrary library;
  library.scan((root / "roms").string());
  const auto entries = library.gamesForSystem(SystemType::PS4);
  assert(entries.size() == 4);
  bool foundManaged = false;
  for (const auto &entry : entries)
    if (entry.displayName == "Managed Game")
      foundManaged = true;
  assert(foundManaged);

  fs::path target;
  std::string error;
  assert(ps4::resolveGame(games / "Game", target, error));
  assert(target == games / "Game/eboot.bin");
  assert(!ps4::resolveGame(games / "Multiple", target, error));
  assert(error.find("Multiple") != std::string::npos);
  assert(!ps4::resolveGame(games / "Game-patch", target, error));
  assert(!ps4::resolveGame(games / "install.pkg", target, error));
  assert(error.find("installed") != std::string::npos);
  assert(!ps4::resolveGame(games / "unsupported.iso", target, error));
  assert(error.find("disc images") != std::string::npos);

  const fs::path linuxEmu = root / "shadPS4";
  std::ofstream(linuxEmu) << "#!/bin/sh\nexit 0\n";
  fs::permissions(linuxEmu, fs::perms::owner_all);
  assert(unsetenv("OMNICON_PS4_PKG_EXTRACTOR") == 0);
  assert(setenv("OMNICON_PS4_LAUNCHER", linuxEmu.c_str(), 1) == 0);
  PS4ConsoleLauncher launcher;
  assert(launcher.launch((games / "Game").string()));
  assert(launched == linuxEmu.string());
  assert(arguments == std::vector<std::string>(
                          {"--fullscreen", "true", (games / "Game/eboot.bin").string()}));
  int ready[2];
  assert(pipe(ready) == 0);
  assert(launcher.launch((games / "Game").string(), ready[1]));
  char notification = 0;
  assert(read(ready[0], &notification, 1) == 1 && notification == 'R');
  close(ready[0]);
  close(ready[1]);
  assert(!launcher.launch((games / "install.pkg").string()));
  assert(message.find("extractor") != std::string::npos);
  fs::create_directories(root / "scripts");
  std::ofstream(root / "scripts/ps4_pkg_launch.sh") << "test helper";
  const fs::path extractor = root / "orbis";
  std::ofstream(extractor) << "test extractor";
  fs::permissions(extractor, fs::perms::owner_all);
  assert(setenv("OMNICON_PS4_PKG_EXTRACTOR", extractor.c_str(), 1) == 0);
  assert(launcher.launch((games / "install.pkg").string()));
  assert(launched == "bash");
  assert(arguments == std::vector<std::string>(
                          {(root / "scripts/ps4_pkg_launch.sh").string(),
                           (games / "install.pkg").string(), extractor.string(),
                           linuxEmu.string()}));
  assert(pipe(ready) == 0);
  assert(launcher.launch((games / "install.pkg").string(), ready[1]));
  assert(inherited == ready[1]);
  assert(arguments.back() == std::to_string(ready[1]));
  close(ready[0]);
  close(ready[1]);
  fs::create_directories(games / "packaged");
  std::ofstream(games / "packaged/base.pkg") << "package";
  assert(launcher.launch((games / "packaged").string()));
  assert(arguments[1] == (games / "packaged/base.pkg").string());

  const fs::path tools = root / "tools";
  fs::create_directories(tools);
  std::ofstream(tools / "wslpath")
      << "#!/bin/sh\nprintf '%s\\n' 'C:\\Game Folder\\eboot.bin'\n";
  fs::permissions(tools / "wslpath", fs::perms::owner_all);
  const std::string path = tools.string() + ":" + std::getenv("PATH");
  assert(setenv("PATH", path.c_str(), 1) == 0);
  const fs::path winEmu = root / "shadPS4.exe";
  std::ofstream(winEmu) << "fake Windows launcher";
  fs::permissions(winEmu, fs::perms::owner_all);
  assert(setenv("OMNICON_PS4_LAUNCHER", winEmu.c_str(), 1) == 0);
  assert(launcher.launch((games / "Game/eboot.bin").string()));
  assert(launched == winEmu.string());
  assert(arguments.back() == "C:\\Game Folder\\eboot.bin");
  std::ofstream(tools / "wslpath", std::ios::trunc) << "#!/bin/sh\nexit 1\n";
  assert(!launcher.launch((games / "Game").string()));
  assert(message.find("wslpath") != std::string::npos);
  assert(setenv("OMNICON_PS4_LAUNCHER", "/missing/shadPS4", 1) == 0);
  assert(!launcher.launch((games / "Game").string()));
  assert(setenv("OMNICON_PS4_LAUNCHER", root.c_str(), 1) == 0);
  assert(!launcher.launch((games / "Game").string()));
  fs::create_directories(root / "third_party/shadps4-windows");
  fs::create_directories(root / "third_party/shadps4-linux");
  const fs::path defaultWindows =
      root / "third_party/shadps4-windows/shadPS4.exe";
  const fs::path defaultLinux =
      root / "third_party/shadps4-linux/Shadps4-sdl.AppImage";
  std::ofstream(defaultWindows) << "Windows";
  std::ofstream(defaultLinux) << "Linux";
  fs::permissions(defaultWindows, fs::perms::owner_all);
  fs::permissions(defaultLinux, fs::perms::owner_all);
  std::ofstream(tools / "wslpath", std::ios::trunc)
      << "#!/bin/sh\nprintf '%s\\n' 'C:\\Game Folder\\eboot.bin'\n";
  assert(unsetenv("OMNICON_PS4_LAUNCHER") == 0);
  assert(unsetenv("WSL_INTEROP") == 0);
  assert(launcher.launch((games / "Game").string()));
  assert(launched == "third_party/shadps4-linux/Shadps4-sdl.AppImage");
  assert(setenv("WSL_INTEROP", "available", 1) == 0);
  assert(launcher.launch((games / "Game").string()));
  assert(launched == "third_party/shadps4-windows/shadPS4.exe");
  assert(arguments.back() == "C:\\Game Folder\\eboot.bin");
  std::cout << "PS4 launcher tests passed.\n";
}

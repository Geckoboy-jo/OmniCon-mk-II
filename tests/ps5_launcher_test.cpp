#include "../source/PS5ConsoleLauncher.hpp"
#include "../source/PS5Content.hpp"
#include "../source/GameLibrary.hpp"
#include "../source/ExtraSystems.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <unistd.h>

namespace fs = std::filesystem;

static std::string launched;
static std::vector<std::string> arguments;
static std::string message;

bool ConsoleLauncher::launchExternalApplication(
    const std::string &launcher, const std::vector<std::string> &args,
    const std::string &) {
  launched = launcher;
  arguments = args;
  return true;
}

void postShellMessage(const std::string &text) { message = text; }

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root = fs::absolute(argv[1]);
  fs::current_path(root);
  const fs::path games = root / "roms/ps5";
  fs::create_directories(games / "Game/sce_sys");
  fs::create_directories(games / "Game-patch");
  fs::create_directories(games / "Multiple/A");
  fs::create_directories(games / "Multiple/B");
  std::ofstream(games / "Game/eboot.bin") << "game";
  std::ofstream(games / "Game/sce_sys/param.sfo") << "metadata";
  std::ofstream(games / "Game-patch/eboot.bin") << "update";
  std::ofstream(games / "Multiple/A/eboot.bin") << "first";
  std::ofstream(games / "Multiple/B/eboot.bin") << "second";
  std::ofstream(games / "game.pkg") << "package";
  std::ofstream(games / "game.exfat") << "image";
  std::ofstream(games / "game.zar") << "archive";
  std::ofstream(games / "unsupported.iso") << "disc";
  fs::create_directories(games / "_omnicon_ps5_Managed Game");
  std::ofstream(games / "_omnicon_ps5_Managed Game/.omnicon-ps5") << "managed";
  std::ofstream(games / "_omnicon_ps5_Managed Game/eboot.bin") << "game";

  assert(GameLibrary::systemFromName("PS5") == SystemType::PS5);
  assert(GameLibrary::systemFromName("PlayStation 5") == SystemType::PS5);
  assert(GameLibrary::systemFromUrl("https://example.test/roms_ps5/games") ==
         SystemType::PS5);
  assert(GameLibrary::systemDirName(SystemType::PS5) == "ps5");
  assert(systemFamily(SystemType::PS5) == SystemFamily::Sony);
  GameLibrary library;
  library.scan((root / "roms").string());
  const auto entries = library.gamesForSystem(SystemType::PS5);
  assert(entries.size() == 5);
  bool foundManaged = false;
  for (const auto &entry : entries)
    if (entry.displayName == "Managed Game")
      foundManaged = true;
  assert(foundManaged);

  fs::path target;
  std::string error;
  assert(ps5::resolveGame(games / "Game", target, error));
  assert(target == games / "Game/eboot.bin");
  assert(ps5::resolveGame(games / "game.pkg", target, error));
  assert(ps5::resolveGame(games / "game.exfat", target, error));
  assert(ps5::resolveGame(games / "game.zar", target, error));
  assert(!ps5::resolveGame(games / "Game-patch", target, error));
  assert(!ps5::resolveGame(games / "Multiple", target, error));
  assert(error.find("Multiple") != std::string::npos);
  assert(!ps5::resolveGame(games / "unsupported.iso", target, error));
  fs::create_directories(games / "Packages");
  std::ofstream(games / "Packages/one.pkg") << "one";
  std::ofstream(games / "Packages/two.exfat") << "two";
  assert(!ps5::resolveGame(games / "Packages", target, error));
  assert(error.find("Multiple") != std::string::npos);

  const fs::path emulator = root / "SharpEmu";
  std::ofstream(emulator) << "#!/bin/sh\nexit 0\n";
  fs::permissions(emulator, fs::perms::owner_all);
  assert(setenv("OMNICON_PS5_LAUNCHER", emulator.c_str(), 1) == 0);
  PS5ConsoleLauncher launcher;
  int ready[2];
  assert(pipe(ready) == 0);
  assert(launcher.launch((games / "Game").string(), ready[1]));
  char notification = 0;
  assert(read(ready[0], &notification, 1) == 1 && notification == 'R');
  close(ready[0]);
  close(ready[1]);
  assert(launched == emulator.string());
  assert(arguments == std::vector<std::string>(
                          {(games / "Game/eboot.bin").string(),
                           "--window-mode=borderless"}));
  assert(launcher.launch((games / "game.pkg").string()));
  assert(arguments.front() == (games / "game.pkg").string());

  const fs::path tools = root / "tools";
  fs::create_directories(tools);
  std::ofstream(tools / "wslpath")
      << "#!/bin/sh\nprintf '%s\\n' 'C:\\Game Folder\\eboot.bin'\n";
  fs::permissions(tools / "wslpath", fs::perms::owner_all);
  const std::string path = tools.string() + ":" + std::getenv("PATH");
  assert(setenv("PATH", path.c_str(), 1) == 0);
  const fs::path windows = root / "SharpEmu.exe";
  std::ofstream(windows) << "Windows emulator";
  fs::permissions(windows, fs::perms::owner_all);
  assert(setenv("OMNICON_PS5_LAUNCHER", windows.c_str(), 1) == 0);
  assert(launcher.launch((games / "Game").string()));
  assert(arguments.front() == "C:\\Game Folder\\eboot.bin");
  std::ofstream(tools / "wslpath", std::ios::trunc) << "#!/bin/sh\nexit 1\n";
  assert(!launcher.launch((games / "Game").string()));
  assert(message.find("wslpath") != std::string::npos);
  assert(setenv("OMNICON_PS5_LAUNCHER", "/missing/SharpEmu", 1) == 0);
  assert(!launcher.launch((games / "Game").string()));
  fs::create_directories(root / "third_party/sharpemu-windows");
  fs::create_directories(root / "third_party/sharpemu-linux");
  const fs::path defaultWindows =
      root / "third_party/sharpemu-windows/SharpEmu.exe";
  const fs::path defaultLinux = root / "third_party/sharpemu-linux/SharpEmu";
  std::ofstream(defaultWindows) << "Windows";
  std::ofstream(defaultLinux) << "Linux";
  fs::permissions(defaultWindows, fs::perms::owner_all);
  fs::permissions(defaultLinux, fs::perms::owner_all);
  std::ofstream(tools / "wslpath", std::ios::trunc)
      << "#!/bin/sh\nprintf '%s\\n' 'C:\\Game Folder\\eboot.bin'\n";
  assert(unsetenv("OMNICON_PS5_LAUNCHER") == 0);
  assert(unsetenv("WSL_INTEROP") == 0);
  assert(launcher.launch((games / "Game").string()));
  assert(launched == "third_party/sharpemu-linux/SharpEmu");
  assert(setenv("WSL_INTEROP", "available", 1) == 0);
  assert(launcher.launch((games / "Game").string()));
  assert(launched == "third_party/sharpemu-windows/SharpEmu.exe");
  assert(arguments.front() == "C:\\Game Folder\\eboot.bin");
  std::cout << "PS5 launcher tests passed.\n";
}

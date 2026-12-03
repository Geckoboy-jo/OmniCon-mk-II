#include "../source/ConsoleLaunchers.hpp"
#include "../source/DolphinLauncher.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sys/file.h>

namespace fs = std::filesystem;
static std::string message;
void postShellMessage(const std::string &text) { message = text; }

static void executable(const fs::path &path, const std::string &script) {
  std::ofstream(path) << "#!/bin/bash\nset -eu\n" << script;
  fs::permissions(path, fs::perms::owner_all);
}

int main(int argc, char **argv) {
  assert(argc == 3);
  fs::current_path(argv[2]);
  fs::create_directories("scripts");
  fs::create_directories("bin");
  fs::copy_file(argv[1], "scripts/dolphin_windows.sh");
  const fs::path user = fs::absolute("saves/dolphin-windows/User");
  fs::create_directories(user / "Config");
  fs::create_directories(user / "GC");
  fs::create_directories(user / "Wii");
  std::ofstream(user / "Config/Dolphin.ini") << "native settings";
  std::ofstream(user / "GC/progress.gci") << "existing progress";
  const std::string rom = fs::absolute("a game;$(no).rvz").string();
  std::ofstream(rom) << "synthetic content";

  const std::string exe = fs::absolute("bin/Dolphin test.exe").string();
  const std::string log = fs::absolute("arguments").string();
  executable(exe, "printf '%s\\0' \"$@\" > \"$DOLPHIN_TEST_LOG\"\n"
                  "exit \"${DOLPHIN_TEST_STATUS:-0}\"\n");
  executable("bin/wslpath", "case \"$1\" in\n"
                            "  -u) printf '%s\\n' \"$DOLPHIN_TEST_EXE\" ;;\n"
                            "  -w) printf 'WIN:%s\\n' \"$2\" ;;\n"
                            "  *) exit 2 ;;\n"
                            "esac\n");
  const std::string path =
      fs::absolute("bin").string() + ":" + std::getenv("PATH");
  assert(setenv("PATH", path.c_str(), 1) == 0);
  assert(setenv("DOLPHIN_TEST_EXE", exe.c_str(), 1) == 0);
  assert(setenv("DOLPHIN_TEST_LOG", log.c_str(), 1) == 0);
  assert(setenv("OMNICON_DOLPHIN_WINDOWS_EXE",
                "C:\\Emulator With Spaces\\Dolphin.exe", 1) == 0);
  assert(unsetenv("OMNICON_DOLPHIN_LIBRETRO") == 0);

  auto checkArguments = [&](bool game = true) {
    std::ifstream input(log, std::ios::binary);
    std::vector<std::string> arguments;
    std::string argument;
    while (std::getline(input, argument, '\0'))
      arguments.push_back(argument);
    std::vector<std::string> expected{
        "--user",   "WIN:" + user.string(),     "--video_backend", "D3D",
        "--config", "Dolphin.DSP.Backend=Cubeb"};
    if (game)
      expected.insert(expected.end(),
                      {"--config", "Dolphin.Display.Fullscreen=True", "--batch",
                       "--exec", "WIN:" + rom});
    assert(arguments == expected);
    fs::remove(log);
  };
  assert(std::system("bash scripts/dolphin_windows.sh") == 0);
  checkArguments(false);
  assert(launchWindowsDolphin(rom));
  checkArguments();
  if (useWindowsDolphin()) {
    assert(WiiConsoleLauncher().launch(rom));
    checkArguments();
  }
  assert(!launchWindowsDolphin("missing.rvz"));
  assert(message.find("Cannot open game") != std::string::npos);
  assert(!fs::exists(log));

  assert(setenv("DOLPHIN_TEST_STATUS", "7", 1) == 0);
  assert(!launchWindowsDolphin(rom));
  assert(message.find("Launch failed") != std::string::npos);
  checkArguments();
  assert(unsetenv("DOLPHIN_TEST_STATUS") == 0);
  const int lock = open((user / ".omnicon.lock").c_str(), O_WRONLY);
  assert(lock >= 0);
  assert(flock(lock, LOCK_EX | LOCK_NB) == 0);
  assert(!launchWindowsDolphin(rom));
  assert(!fs::exists(log));
  close(lock);

  assert(setenv("OMNICON_DOLPHIN_WINDOWS_EXE", "/missing/Dolphin.exe", 1) == 0);
  assert(!launchWindowsDolphin(rom));
  assert(!fs::exists(log));
  assert(message.find("setup_dolphin_windows.ps1") != std::string::npos);
  assert(setenv("OMNICON_DOLPHIN_WINDOWS_EXE", exe.c_str(), 1) == 0);
  fs::remove(user / "Config/Dolphin.ini");
  assert(!launchWindowsDolphin(rom));
  assert(!fs::exists(log));
  std::ifstream save(user / "GC/progress.gci");
  std::string progress;
  std::getline(save, progress);
  assert(progress == "existing progress");
  assert(setenv("OMNICON_DOLPHIN_LIBRETRO", "1", 1) == 0);
  assert(!useWindowsDolphin());
  std::cout << "Native Dolphin launch, Wii routing, paths, errors and save "
               "preservation passed\n";
}

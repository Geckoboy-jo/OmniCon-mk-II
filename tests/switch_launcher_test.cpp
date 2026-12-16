#include "ConsoleLaunchers.hpp"
#include "NintendoSwitch.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/wait.h>
#include <vector>

namespace fs = std::filesystem;
static std::string message;
void postShellMessage(const std::string &text) { message = text; }

int main(int argc, char **argv) {
  assert(argc == 2);
  fs::current_path(argv[1]);
  fs::create_directories("bin");
  const fs::path launcher = fs::absolute("bin/lichii");
  std::ofstream(launcher) << "#!/bin/sh\nprintf '%s\\0' \"$@\" > \"$LOG\"\n";
  fs::permissions(launcher, fs::perms::owner_all);
  const std::string bin = fs::absolute("bin").string();
  const std::string log = fs::absolute("arguments").string();
  const std::string game = fs::absolute("game ; $test.nsp").string();
  assert(setenv("PATH", bin.c_str(), 1) == 0);
  assert(setenv("HOME", fs::current_path().c_str(), 1) == 0);
  assert(setenv("LOG", log.c_str(), 1) == 0);
  assert(unsetenv("OMNICON_SWITCH_LAUNCHER") == 0);
  assert(unsetenv("OMNICON_SWITCH2_LAUNCHER") == 0);
  assert(NintendoSwitch2ConsoleLauncher::available());
  for (int system = 0; system < 2; ++system) {
    assert(system == 0 ? NintendoSwitchConsoleLauncher().launch(game)
                       : NintendoSwitch2ConsoleLauncher().launch(game));
    assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
    std::ifstream input(log, std::ios::binary);
    std::vector<std::string> arguments;
    std::string arg;
    while (std::getline(input, arg, '\0'))
      arguments.push_back(arg);
    assert((arguments == std::vector<std::string>{"--fullscreen", game}));
  }
  assert(setenv("OMNICON_SWITCH_LAUNCHER", "/usr/bin/true", 1) == 0);
  fs::remove(log);
  assert(NintendoSwitchConsoleLauncher().launch(game));
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  assert(!fs::exists(log));
  assert(unsetenv("OMNICON_SWITCH_LAUNCHER") == 0);
  assert(setenv("OMNICON_SWITCH2_LAUNCHER", "/missing/lichii", 1) == 0);
  assert(!NintendoSwitchConsoleLauncher().launch(game));
  assert(message.find("Switch 2") != std::string::npos);
  assert(unsetenv("OMNICON_SWITCH2_LAUNCHER") == 0);
  fs::remove(launcher);
  assert(!NintendoSwitch2ConsoleLauncher::available());
  assert(!NintendoSwitch2ConsoleLauncher().launch(game));
  const fs::path windows =
      fs::absolute("third_party/lichii-windows/lichii.exe");
  fs::create_directories(windows.parent_path());
  std::ofstream(windows) << "#!/bin/sh\nprintf '%s\\0' \"$@\" > \"$LOG\"\n";
  fs::permissions(windows, fs::perms::owner_all);
  std::ofstream("bin/wslpath")
      << "#!/bin/sh\nprintf '%s\\n' 'C:\\Game Folder\\game.nsp'\n";
  fs::permissions("bin/wslpath", fs::perms::owner_all);
  assert(setenv("WSL_INTEROP", "available", 1) == 0);
  assert(NintendoSwitch2ConsoleLauncher::available());
  assert(NintendoSwitch2ConsoleLauncher().launch(game));
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  std::ifstream input(log, std::ios::binary);
  std::vector<std::string> arguments;
  std::string arg;
  while (std::getline(input, arg, '\0'))
    arguments.push_back(arg);
  assert((arguments == std::vector<std::string>{"--fullscreen",
                                                "C:\\Game Folder\\game.nsp"}));
  std::ofstream("bin/wslpath", std::ios::trunc) << "#!/bin/sh\nexit 1\n";
  assert(!NintendoSwitch2ConsoleLauncher().launch(game));
  assert(message.find("wslpath") != std::string::npos);
  assert(setenv("OMNICON_SWITCH_LAUNCHER", "/usr/bin/true", 1) == 0);
  assert(NintendoSwitchConsoleLauncher().launch(game));
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
}

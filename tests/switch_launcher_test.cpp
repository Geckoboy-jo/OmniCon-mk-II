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

static std::vector<std::string> readArguments(const fs::path &log) {
  std::ifstream input(log, std::ios::binary);
  std::vector<std::string> arguments;
  std::string arg;
  while (std::getline(input, arg, '\0'))
    arguments.push_back(arg);
  return arguments;
}

int main(int argc, char **argv) {
  assert(argc == 2);
  fs::current_path(argv[1]);
  fs::create_directories("bin");
  const fs::path launcher = fs::absolute("bin/lichii");
  std::ofstream(launcher) << "#!/bin/sh\nprintf '%s\\0' \"$@\" > \"$LOG\"\n";
  fs::permissions(launcher, fs::perms::owner_all);
  const fs::path ryubing = fs::absolute("bin/Ryubing");
  std::ofstream(ryubing)
      << "#!/bin/sh\nprintf '%s\\0' \"$@\" > \"$RYU_LOG\"\n";
  fs::permissions(ryubing, fs::perms::owner_all);
  const std::string bin = fs::absolute("bin").string();
  const std::string log = fs::absolute("arguments").string();
  const std::string ryuLog = fs::absolute("ryu_arguments").string();
  const std::string home = fs::absolute("home").string();
  const std::string game = fs::absolute("game ; $test.nsp").string();
  assert(setenv("PATH", bin.c_str(), 1) == 0);
  assert(setenv("LOG", log.c_str(), 1) == 0);
  assert(setenv("RYU_LOG", ryuLog.c_str(), 1) == 0);
  assert(setenv("HOME", home.c_str(), 1) == 0);
  assert(unsetenv("OMNICON_SWITCH_LAUNCHER") == 0);
  assert(unsetenv("OMNICON_SWITCH2_LAUNCHER") == 0);
  fs::create_directories("Misc BIOS/Firmware 1.0.0");
  std::ofstream("Misc BIOS/prod.keys") << "test key";
  std::ofstream("Misc BIOS/Firmware 1.0.0/test.nca") << "test firmware";
  assert(NintendoSwitch2ConsoleLauncher::available());
  assert(NintendoSwitchConsoleLauncher().launch(game));
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  assert((readArguments(ryuLog) ==
          std::vector<std::string>{"--fullscreen", game}));
  assert(!fs::exists(log));
  assert(fs::exists(fs::path(home) / ".config/Ryujinx/system/prod.keys"));
  assert(fs::exists(
      fs::path(home) /
      ".config/Ryujinx/bis/system/Contents/registered/test/test.nca"));
  assert(NintendoSwitch2ConsoleLauncher().launch(game));
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  assert((readArguments(log) == std::vector<std::string>{"--fullscreen", game}));
  assert(setenv("OMNICON_SWITCH2_LAUNCHER", launcher.c_str(), 1) == 0);
  fs::remove(log);
  assert(NintendoSwitch2ConsoleLauncher().launch(game));
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  assert((readArguments(log) == std::vector<std::string>{"--fullscreen", game}));
  assert(unsetenv("OMNICON_SWITCH2_LAUNCHER") == 0);
  assert(setenv("OMNICON_SWITCH_LAUNCHER", launcher.c_str(), 1) == 0);
  fs::remove(log);
  assert(NintendoSwitchConsoleLauncher().launch(game));
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  assert((readArguments(log) == std::vector<std::string>{"--fullscreen", game}));
  assert(setenv("OMNICON_SWITCH_LAUNCHER", "/usr/bin/true", 1) == 0);
  fs::remove(log);
  assert(NintendoSwitchConsoleLauncher().launch(game));
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  assert(!fs::exists(log));
  assert(unsetenv("OMNICON_SWITCH_LAUNCHER") == 0);
  assert(setenv("OMNICON_SWITCH2_LAUNCHER", "/missing/lichii", 1) == 0);
  assert(NintendoSwitchConsoleLauncher().launch(game));
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  assert(!NintendoSwitch2ConsoleLauncher().launch(game));
  assert(message.find("Switch 2") != std::string::npos);
  assert(unsetenv("OMNICON_SWITCH2_LAUNCHER") == 0);
  fs::remove(launcher);
  assert(!NintendoSwitch2ConsoleLauncher::available());
  assert(!NintendoSwitch2ConsoleLauncher().launch(game));
  assert(NintendoSwitchConsoleLauncher().launch(game));
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  fs::remove(ryubing);
  assert(!NintendoSwitchConsoleLauncher().launch(game));
}

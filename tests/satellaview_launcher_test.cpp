#include "../source/SatellaviewConsoleLauncher.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/wait.h>

namespace fs = std::filesystem;
static std::string message;

void postShellMessage(const std::string &text) { message = text; }

int main(int argc, char **argv) {
  assert(argc == 2);
  fs::current_path(argv[1]);
  setenv("HOME", fs::current_path().c_str(), 1);
  fs::create_directories(".config/retroarch");
  std::ofstream(".config/retroarch/retroarch.cfg")
      << "system_directory = \"Misc BIOS\"\n";
  fs::create_directories("third_party/libretro");
  fs::create_directories("Misc BIOS");
  std::ofstream("third_party/libretro/snes9x_libretro.so") << "test";
  assert(setenv("OMNICON_RETROARCH_LAUNCHER", "/usr/bin/true", 1) == 0);
  assert(unsetenv("OMNICON_SATELLAVIEW_CORE") == 0);
  SatellaviewConsoleLauncher launcher;
  assert(launcher.launch("sample.bs"));
  assert(message.find("BS-X.bin") != std::string::npos);
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  std::ofstream("Misc BIOS/BS-X.bin") << "test";
  message.clear();
  assert(launcher.launch("sample.bs"));
  assert(message.empty());
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
}

#include "../source/PS1ConsoleLauncher.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/wait.h>

namespace fs = std::filesystem;
static std::string message;
void postShellMessage(const std::string &text) { message = text; }

static std::string read(const fs::path &path) {
  std::ifstream in(path);
  return std::string(std::istreambuf_iterator<char>(in),
                     std::istreambuf_iterator<char>());
}

int main(int argc, char **argv) {
  assert(argc == 2);
  fs::current_path(argv[1]);
  fs::create_directories("third_party/libretro");
  fs::create_directories("Misc BIOS");
  std::ofstream("third_party/libretro/swanstation_libretro.so") << "core";
  std::ofstream("Misc BIOS/scph5501.bin") << "bios";
  std::ofstream("retroarch_controller.cfg") << "controller";
  std::ofstream("retroarch_gpu.cfg") << "gpu";
  std::ofstream("retroarch_ps1.cfg") << "ps1";
  std::ofstream("retroarch_ps1.opt") << "options";
  std::ofstream("fake-retroarch")
      << "#!/bin/sh\nprintf '%s\\n' \"$@\" > arguments\n"
         "printf '%s\\n' \"${LIBGL_ALWAYS_SOFTWARE-unset}\" > renderer-env\n";
  fs::permissions("fake-retroarch", fs::perms::owner_all);
  const std::string launcher = fs::absolute("fake-retroarch").string();
  assert(setenv("OMNICON_RETROARCH_LAUNCHER", launcher.c_str(), 1) == 0);
  assert(setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1) == 0);
  unsetenv("OMNICON_SWANSTATION_CORE");

  PS1ConsoleLauncher ps1;
  assert(ps1.launch("game with spaces.cue"));
  assert(fs::is_directory("saves/ps1-logs"));
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  const std::string args = read("arguments");
  const std::string configs =
      fs::absolute("retroarch_controller.cfg").string() + "|" +
      fs::absolute("retroarch_gpu.cfg").string() + "|" +
      fs::absolute("retroarch_ps1.cfg").string();
  assert(args.find("--appendconfig\n" + configs + "\n") != std::string::npos);
  assert(args.find(fs::absolute("third_party/libretro/swanstation_libretro.so")
                       .string()) != std::string::npos);
  assert(args.find(fs::absolute("game with spaces.cue").string()) !=
         std::string::npos);
  assert(read("renderer-env") == "unset\n");
  fs::remove("retroarch_ps1.opt");
  assert(!ps1.launch("game.cue"));
  assert(message.find("core options missing") != std::string::npos);
}

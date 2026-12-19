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
  setenv("HOME", fs::current_path().c_str(), 1);
  fs::create_directories(".config/retroarch");
  std::ofstream(".config/retroarch/retroarch.cfg")
      << "system_directory = \"Misc BIOS\"\n";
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
         "printf '%s\\n' \"${LIBGL_ALWAYS_SOFTWARE-unset}\" "
         "\"${MESA_GL_VERSION_OVERRIDE-unset}\" "
         "\"${MESA_GLSL_VERSION_OVERRIDE-unset}\" > renderer-env\n";
  fs::permissions("fake-retroarch", fs::perms::owner_all);
  const std::string launcher = fs::absolute("fake-retroarch").string();
  assert(setenv("OMNICON_RETROARCH_LAUNCHER", launcher.c_str(), 1) == 0);
  assert(setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1) == 0);
  assert(setenv("MESA_GL_VERSION_OVERRIDE", "4.5", 1) == 0);
  assert(setenv("MESA_GLSL_VERSION_OVERRIDE", "450", 1) == 0);
  unsetenv("OMNICON_SWANSTATION_CORE");

  PS1ConsoleLauncher ps1;
  assert(ps1.launch("game with spaces.cue"));
  assert(fs::is_directory("saves/ps1-logs"));
  assert(fs::is_directory("saves/ps1/memory-cards"));
  assert(fs::is_directory("saves/ps1/states"));
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  const std::string args = read("arguments");
  const std::string configs =
      fs::absolute("retroarch_controller.cfg").string() + "|" +
      fs::absolute("retroarch_gpu.cfg").string() + "|" +
      fs::absolute("retroarch_ps1.cfg").string();
  assert(args.find("--appendconfig\n" + configs + "\n") != std::string::npos);
  assert(args.find("-f\n-L\n") != std::string::npos);
  assert(args.find(fs::absolute("third_party/libretro/swanstation_libretro.so")
                       .string()) != std::string::npos);
  assert(args.find(fs::absolute("game with spaces.cue").string()) !=
         std::string::npos);
  assert(read("renderer-env") == "unset\nunset\nunset\n");
  assert(std::string(std::getenv("MESA_GL_VERSION_OVERRIDE")) == "4.5");
  assert(std::string(std::getenv("MESA_GLSL_VERSION_OVERRIDE")) == "450");
  fs::remove("saves/ps1/states");
  std::ofstream("saves/ps1/states") << "not a directory";
  assert(!ps1.launch("game.cue"));
  assert(message.find("saves/ps1/states") != std::string::npos);
  fs::remove("retroarch_ps1.opt");
  assert(!ps1.launch("game.cue"));
  assert(message.find("core options missing") != std::string::npos);
}

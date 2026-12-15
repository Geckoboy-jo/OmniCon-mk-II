#include "../source/PS3.hpp"

#include <SDL2/SDL.h>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

int main(int argc, char **argv) {
  assert(argc == 2);
  fs::current_path(argv[1]);
  const fs::path launcher = fs::absolute("fake-rpcs3");
  std::ofstream(launcher) << "#!/bin/sh\nprintf '%s\\n' \"$@\" > arguments\n"
                             "touch started\n"
                             "for i in $(seq 1 100); do\n"
                             "  [ -f release ] && exit 0\n"
                             "  sleep 0.05\n"
                             "done\nexit 1\n";
  fs::permissions(launcher, fs::perms::owner_all);
  assert(setenv("OMNICON_PS3_BIN", launcher.c_str(), 1) == 0);
  assert(setenv("SDL_VIDEODRIVER", "dummy", 1) == 0);
  PS3Emulation ps3;
  assert(ps3.loadRom("game.pkg"));
  std::atomic<bool> noSDLWindow{false};
  std::thread observer([&]() {
    for (int i = 0; i < 50 && !fs::exists("started"); ++i)
      std::this_thread::sleep_for(100ms);
    std::this_thread::sleep_for(200ms);
    noSDLWindow = SDL_WasInit(SDL_INIT_VIDEO) == 0;
    std::ofstream("release") << "release";
  });
  ps3.runInteractive();
  observer.join();
  assert(noSDLWindow);
  std::ifstream args("arguments");
  std::string line;
  std::getline(args, line);
  assert(line == "--no-gui");
  std::getline(args, line);
  assert(line == "--fullscreen");
}

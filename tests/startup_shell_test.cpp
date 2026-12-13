#include "GameShell.hpp"

#include <SDL2/SDL.h>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root = fs::absolute(argv[1]);
  fs::current_path(root);
  fs::create_directories("saves");
  fs::create_directories("bin");
  {
    std::ofstream script("bin/pkill");
    script << "#!/bin/sh\ntouch pkill-called\n";
  }
  {
    std::ofstream script("bin/curl");
    script
        << "#!/bin/sh\ntouch cover-started\n"
           "while [ ! -f release-cover ]; do sleep 0.1; done\n"
           "while [ \"$#\" -gt 0 ]; do\n"
           "  if [ \"$1\" = -o ]; then shift; printf x > \"$1\"; exit 0; fi\n"
           "  shift\n"
           "done\nexit 1\n";
  }
  fs::permissions("bin/pkill", fs::perms::owner_all);
  fs::permissions("bin/curl", fs::perms::owner_all);
  const std::string path = (root / "bin").string() + ":" + getenv("PATH");
  setenv("PATH", path.c_str(), 1);
  setenv("SDL_VIDEODRIVER", "dummy", 1);
  unsetenv("DISPLAY");
  assert(SDL_Init(SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) == 0);
  const int device =
      SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 2, 8, 1);
  assert(device >= 0);
  assert(SDL_IsGameController(device));
  char guid[33];
  SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(device), guid,
                            sizeof(guid));
  std::ofstream("saves/controller_sdlmap.txt")
      << guid
      << ",Test controller,a:b0,b:b1,leftx:a0,lefty:a1,platform:Linux,\n";

  GameLibrary library;
  GameEntry game;
  game.system = SystemType::Steam;
  game.romPath = "101";
  game.displayName = "Test game";
  library.games().push_back(game);
  GameShell shell;
  assert(shell.init());
  std::atomic<bool> done{false};
  std::atomic<bool> coverStarted{false};
  std::atomic<bool> responsive{false};
  std::thread input([&]() {
    for (int i = 0; i < 50 && !fs::exists("cover-started"); ++i)
      std::this_thread::sleep_for(100ms);
    coverStarted = fs::exists("cover-started");
    SDL_Event event{};
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_p;
    SDL_PushEvent(&event);
    for (int i = 0; i < 20 && !fs::exists("saves/game_progress.txt"); ++i)
      std::this_thread::sleep_for(100ms);
    responsive = fs::exists("saves/game_progress.txt");
    std::ofstream("release-cover") << "release";
    std::this_thread::sleep_for(500ms);
    event.type = SDL_QUIT;
    while (!done) {
      SDL_PushEvent(&event);
      std::this_thread::sleep_for(200ms);
    }
  });
  const auto start = std::chrono::steady_clock::now();
  shell.run(library, "saves/covers");
  const auto elapsed = std::chrono::steady_clock::now() - start;
  done = true;
  input.join();
  shell.cleanup();
  assert(!fs::exists("pkill-called"));
  assert(coverStarted);
  assert(responsive);
  assert(library.games()[0].coverPath == "saves/covers/steam/101.jpg");
  assert(elapsed < 4s);
  assert(SDL_JoystickDetachVirtual(device) == 0);
  SDL_Quit();
}

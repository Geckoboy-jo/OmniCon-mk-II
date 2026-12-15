#include "GameShell.hpp"

#include <SDL2/SDL.h>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

int main(int argc, char **argv) {
  if (argc == 4 && std::string(argv[1]) == "--omnicon-return-screen")
    return GameShell::runReturnScreen(std::atoi(argv[2]), std::atoi(argv[3]));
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
  int control[2], ready[2];
  assert(pipe(control) == 0);
  assert(pipe(ready) == 0);
  const std::string controlFd = std::to_string(control[0]);
  const std::string readyFd = std::to_string(ready[1]);
  const pid_t fallbackPid = fork();
  assert(fallbackPid >= 0);
  if (fallbackPid == 0) {
    close(control[1]);
    close(ready[0]);
    execl("/proc/self/exe", "test", "--omnicon-return-screen",
          controlFd.c_str(), readyFd.c_str(), static_cast<char *>(nullptr));
    _exit(127);
  }
  close(control[0]);
  close(ready[1]);
  char fallbackReady = 0;
  assert(read(ready[0], &fallbackReady, 1) == 1 && fallbackReady == '1');
  close(ready[0]);
  assert(waitpid(fallbackPid, nullptr, WNOHANG) == 0);
  close(control[1]);
  int fallbackStatus = 0;
  assert(waitpid(fallbackPid, &fallbackStatus, 0) == fallbackPid);
  assert(WIFEXITED(fallbackStatus) && WEXITSTATUS(fallbackStatus) == 0);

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

  const fs::path switchLauncher = root / "bin/fake-switch";
  {
    std::ofstream script(switchLauncher);
    script << "#!/bin/sh\nprintf '%s\\n' \"$@\" > switch-args\n"
              "touch switch-started\n"
              "for i in $(seq 1 100); do\n"
              "  if [ -f release-switch ]; then touch switch-exited; exit 0; fi\n"
              "  sleep 0.05\n"
              "done\nexit 1\n";
  }
  fs::permissions(switchLauncher, fs::perms::owner_all);
  setenv("OMNICON_SWITCH_LAUNCHER", switchLauncher.c_str(), 1);
  setenv("HOME", root.c_str(), 1);
  fs::create_directories("Misc BIOS");
  std::ofstream("game.nsp") << "game";
  GameLibrary switchLibrary;
  GameEntry switchGame;
  switchGame.system = SystemType::NintendoSwitch;
  switchGame.romPath = "game.nsp";
  switchGame.displayName = "Switch game";
  switchLibrary.games().push_back(switchGame);
  GameShell switchShell;
  assert(switchShell.init());
  Uint32 libraryWindowId = 0;
  for (Uint32 id = 1; id < 256; ++id)
    if (SDL_GetWindowFromID(id))
      libraryWindowId = id;
  assert(libraryWindowId != 0);
  fs::remove("saves/game_progress.txt");
  std::atomic<bool> switchStarted{false}, libraryDuringGame{false};
  std::atomic<bool> libraryAfterGame{false}, libraryResponsive{false};
  std::thread switchInput([&]() {
    std::this_thread::sleep_for(500ms);
    SDL_Event event{};
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_RETURN;
    SDL_PushEvent(&event);
    for (int i = 0; i < 50 && !fs::exists("switch-started"); ++i)
      std::this_thread::sleep_for(100ms);
    switchStarted = fs::exists("switch-started");
    std::this_thread::sleep_for(300ms);
    libraryDuringGame = SDL_GetWindowFromID(libraryWindowId) != nullptr;
    event.key.keysym.sym = SDLK_p;
    SDL_PushEvent(&event);
    for (int i = 0; i < 20 && !fs::exists("saves/game_progress.txt"); ++i)
      std::this_thread::sleep_for(100ms);
    libraryResponsive = fs::exists("saves/game_progress.txt");
    std::ofstream("release-switch") << "release";
    for (int i = 0; i < 50 && !fs::exists("switch-exited"); ++i)
      std::this_thread::sleep_for(100ms);
    std::this_thread::sleep_for(200ms);
    libraryAfterGame = SDL_GetWindowFromID(libraryWindowId) != nullptr;
    event.type = SDL_QUIT;
    SDL_PushEvent(&event);
  });
  switchShell.run(switchLibrary, "saves/covers");
  switchInput.join();
  switchShell.cleanup();
  assert(switchStarted);
  assert(libraryDuringGame);
  assert(libraryAfterGame);
  assert(libraryResponsive);
  std::ifstream switchArgs("switch-args");
  std::string firstArg;
  std::getline(switchArgs, firstArg);
  assert(firstArg == "--fullscreen");

  fs::remove("switch-started");
  fs::remove("switch-exited");
  fs::remove("release-switch");
  GameLibrary detectedLibrary;
  switchGame.system = SystemType::Unknown;
  detectedLibrary.games().push_back(switchGame);
  GameShell detectedShell;
  assert(detectedShell.init());
  libraryWindowId = 0;
  for (Uint32 id = 1; id < 256; ++id)
    if (SDL_GetWindowFromID(id))
      libraryWindowId = id;
  assert(libraryWindowId != 0);
  std::atomic<bool> detectedLibraryPresent{false};
  std::thread detectedInput([&]() {
    std::this_thread::sleep_for(500ms);
    SDL_Event event{};
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_RETURN;
    SDL_PushEvent(&event);
    for (int i = 0; i < 50 && !fs::exists("switch-started"); ++i)
      std::this_thread::sleep_for(100ms);
    detectedLibraryPresent = fs::exists("switch-started") &&
                             SDL_GetWindowFromID(libraryWindowId);
    std::ofstream("release-switch") << "release";
    event.type = SDL_QUIT;
    SDL_PushEvent(&event);
  });
  detectedShell.run(detectedLibrary, "saves/covers");
  detectedInput.join();
  detectedShell.cleanup();
  assert(detectedLibraryPresent);

  setenv("OMNICON_SWITCH_LAUNCHER", "/nonexistent/omnicon-switch", 1);
  GameShell failedSwitchShell;
  assert(failedSwitchShell.init());
  libraryWindowId = 0;
  for (Uint32 id = 1; id < 256; ++id)
    if (SDL_GetWindowFromID(id))
      libraryWindowId = id;
  assert(libraryWindowId != 0);
  fs::remove("saves/game_progress.txt");
  std::atomic<bool> failedLaunchResponsive{false};
  std::thread failedSwitchInput([&]() {
    std::this_thread::sleep_for(500ms);
    SDL_Event event{};
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_RETURN;
    SDL_PushEvent(&event);
    std::this_thread::sleep_for(500ms);
    event.key.keysym.sym = SDLK_p;
    SDL_PushEvent(&event);
    for (int i = 0; i < 20 && !fs::exists("saves/game_progress.txt"); ++i)
      std::this_thread::sleep_for(100ms);
    failedLaunchResponsive = fs::exists("saves/game_progress.txt") &&
                             SDL_GetWindowFromID(libraryWindowId);
    event.type = SDL_QUIT;
    SDL_PushEvent(&event);
  });
  failedSwitchShell.run(switchLibrary, "saves/covers");
  failedSwitchInput.join();
  failedSwitchShell.cleanup();
  assert(failedLaunchResponsive);

  GameLibrary nesLibrary;
  GameEntry missingNes;
  missingNes.system = SystemType::NES;
  missingNes.romPath = "missing.nes";
  missingNes.displayName = "Missing NES game";
  nesLibrary.games().push_back(missingNes);
  GameShell nesShell;
  assert(nesShell.init());
  fs::remove("saves/game_progress.txt");
  std::atomic<bool> nesLibraryRestored{false};
  std::thread nesInput([&]() {
    std::this_thread::sleep_for(500ms);
    SDL_Event event{};
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_RETURN;
    SDL_PushEvent(&event);
    std::this_thread::sleep_for(500ms);
    event.key.keysym.sym = SDLK_p;
    for (int i = 0; i < 50 && !nesLibraryRestored; ++i) {
      SDL_PushEvent(&event);
      std::this_thread::sleep_for(100ms);
      nesLibraryRestored = fs::exists("saves/game_progress.txt");
    }
    event.type = SDL_QUIT;
    SDL_PushEvent(&event);
  });
  nesShell.run(nesLibrary, "saves/covers");
  nesInput.join();
  nesShell.cleanup();
  assert(nesLibraryRestored);
  SDL_Quit();
}

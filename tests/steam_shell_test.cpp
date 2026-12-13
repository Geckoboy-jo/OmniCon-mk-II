#include "GameShell.hpp"

#include <SDL2/SDL.h>
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path home = fs::absolute(argv[1]);
  fs::current_path(home);
  setenv("SDL_VIDEODRIVER", "dummy", 1);
  unsetenv("DISPLAY");
  setenv("HOME", home.c_str(), 1);
  const fs::path steam = home / "Steam";
  fs::create_directories(steam / "steamapps");
  fs::create_directories(steam / "config");
  fs::create_directories(home / "bin");
  setenv("STEAM_ROOT", steam.c_str(), 1);
  const std::string path = (home / "bin").string() + ":" + getenv("PATH");
  setenv("PATH", path.c_str(), 1);
  {
    std::ofstream out(steam / "config" / "loginusers.vdf");
    out << "\"users\" { \"76561197960265729\" { \"PersonaName\" \"Test\" "
           "\"MostRecent\" \"1\" } }\n";
  }
  {
    std::ofstream out(home / "bin" / "curl");
    out << "#!/bin/sh\n"
           "case \"$*\" in\n"
           "*GetOwnedGames*) touch \"$HOME/owned-request\"; "
           "echo "
           "'{\"response\":{\"game_count\":1,\"games\":[{\"appid\":101,"
           "\"name\":\"Owned "
           "test\"}]}}' ;;\n"
           "*GetPlayerAchievements*) echo '{\"success\":true}'; echo 200 ;;\n"
           "*steamstatic.com*) touch \"$HOME/cover-started\"; "
           "while [ ! -f \"$HOME/release-cover\" ]; do sleep 0.1; done; "
           "exit 1 ;;\n"
           "*) exit 1 ;;\n"
           "esac\n";
  }
  fs::permissions(home / "bin" / "curl", fs::perms::owner_all);

  GameLibrary library;
  GameShell shell;
  assert(shell.init());
  bool hasController = false;
  for (int i = 0; i < SDL_NumJoysticks(); ++i)
    hasController = hasController || SDL_IsGameController(i);
  std::atomic<bool> ok{false};
  std::thread input([&]() {
    std::this_thread::sleep_for(5s);
    if (hasController) {
      SDL_Event cancel{};
      cancel.type = SDL_KEYDOWN;
      cancel.key.keysym.sym = SDLK_ESCAPE;
      assert(SDL_PushEvent(&cancel) == 1);
      std::this_thread::sleep_for(500ms);
    }
    assert(!fs::exists(home / "owned-request"));
    const auto *system = std::find(GameShell::kSystems,
                                   GameShell::kSystems + GameShell::kNumSystems,
                                   SystemType::Steam);
    assert(system != GameShell::kSystems + GameShell::kNumSystems);
    for (int i = 0; i <= system - GameShell::kSystems; ++i) {
      SDL_Event event{};
      event.type = SDL_CONTROLLERBUTTONDOWN;
      event.cbutton.button = SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
      assert(SDL_PushEvent(&event) == 1);
      std::this_thread::sleep_for(4ms);
    }
    auto key = [](SDL_Keycode value) {
      SDL_Event event{};
      event.type = SDL_KEYDOWN;
      event.key.keysym.sym = value;
      assert(SDL_PushEvent(&event) == 1);
      std::this_thread::sleep_for(200ms);
    };
    key(SDLK_RETURN); // Open the account tile.
    key(SDLK_RETURN); // Use the most recent account.
    for (int i = 0; i < 2; ++i) {
      SDL_Event event{};
      event.type = SDL_TEXTINPUT;
      std::strcpy(event.text.text, "0123456789abcdef");
      assert(SDL_PushEvent(&event) == 1);
    }
    key(SDLK_RETURN);
    for (int i = 0; i < 100 && !fs::exists(home / "cover-started"); ++i)
      std::this_thread::sleep_for(100ms);
    ok = fs::exists(home / "owned-request") &&
         fs::exists(home / "cover-started");
    std::this_thread::sleep_for(2s);
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    assert(SDL_PushEvent(&quit) == 1);
    std::this_thread::sleep_for(1s);
    std::ofstream(home / "release-cover") << "release";
  });
  shell.run(library, "saves/covers");
  input.join();
  shell.cleanup();
  assert(ok);
  assert(fs::exists(home / ".omnicon" / "steam-76561197960265729.conf"));
  const auto games = library.gamesForSystem(SystemType::Steam);
  assert(games.size() == 1 && games[0].displayName == "Owned test");
}

#include "ExtraSystems.hpp"
#include "GameProgress.hpp"
#include "GameShell.hpp"

#include <SDL2/SDL.h>
#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path home = fs::absolute(argv[1]);
  fs::current_path(home);
  fs::create_directories("Steam/steamapps");
  fs::create_directories("Steam/config");
  fs::create_directories(".omnicon");
  fs::create_directories("saves");
  fs::create_directories("bin");
  setenv("HOME", home.c_str(), 1);
  setenv("STEAM_ROOT", (home / "Steam").c_str(), 1);
  setenv("SDL_VIDEODRIVER", "dummy", 1);
  unsetenv("DISPLAY");
  const std::string path = (home / "bin").string() + ":" + getenv("PATH");
  setenv("PATH", path.c_str(), 1);
  std::ofstream("Steam/config/loginusers.vdf")
      << "\"users\" { \"76561197960265729\" { \"PersonaName\" \"Test\" "
         "\"MostRecent\" \"1\" } }\n";
  std::ofstream(".omnicon/steam.conf")
      << "steam_api_key=0123456789abcdef0123456789abcdef\n";
  {
    std::ofstream curl("bin/curl");
    curl << "#!/bin/sh\ncase \"$*\" in\n"
            "*GetOwnedGames*) printf 'request\\n' >> \"$HOME/owned-count\"; "
            "if [ -f \"$HOME/fail-owned\" ]; then touch "
            "\"$HOME/failed-request\"; "
            "while [ ! -f \"$HOME/release-failure\" ]; do sleep 0.1; done; "
            "exit 1; fi; "
            "touch \"$HOME/owned-request\"; "
            "while [ ! -f \"$HOME/release-owned\" ]; do sleep 0.1; done; "
            "echo '{\"response\":{\"game_count\":1,\"games\":["
            "{\"appid\":101,\"name\":\"Owned test\"}]}}' ;;\n"
            "*GetPlayerAchievements*) echo '{\"success\":true}'; echo 200 ;;\n"
            "*steamstatic.com*/101/*) touch \"$HOME/cover-started\"; "
            "while [ ! -f \"$HOME/release-cover\" ]; do sleep 0.1; done; "
            "exit 1 ;;\n"
            "*) exit 1 ;;\nesac\n";
  }
  std::ofstream("bin/pkill") << "#!/bin/sh\ntouch pkill-called\n";
  fs::permissions("bin/curl", fs::perms::owner_all);
  fs::permissions("bin/pkill", fs::perms::owner_all);
  assert(SDL_Init(SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) == 0);
  const int device =
      SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 2, 8, 1);
  assert(device >= 0 && SDL_IsGameController(device));
  char guid[33];
  SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(device), guid,
                            sizeof(guid));
  std::ofstream("saves/controller_sdlmap.txt")
      << guid
      << ",Test controller,a:b0,b:b1,leftx:a0,lefty:a1,platform:Linux,\n";

  GameLibrary library;
  GameEntry game;
  game.system = SystemType::NES;
  game.romPath = "Roms/test.nes";
  game.displayName = "Test game";
  library.games().push_back(game);
  GameEntry steamGame;
  steamGame.system = SystemType::Steam;
  steamGame.romPath = "555";
  steamGame.displayName = "Installed test";
  library.games().push_back(steamGame);
  GameShell shell;
  assert(shell.init());
  std::atomic<bool> requested{false}, responsive{false}, cardRemoved{false},
      publishedBeforeArtwork{false}, recoveryLoading{false},
      retainedAfterFailure{false};
  std::thread input([&]() {
    auto key = [](SDL_Keycode code) {
      SDL_Event event{};
      event.type = SDL_KEYDOWN;
      event.key.keysym.sym = code;
      assert(SDL_PushEvent(&event) == 1);
      std::this_thread::sleep_for(150ms);
    };
    auto progressIs = [&](const GameEntry &entry, GameProgress expected) {
      for (int i = 0; i < 30; ++i) {
        GameProgressStore store;
        std::string error;
        if (store.load("saves/game_progress.txt", error) &&
            store.get(entry) == expected)
          return true;
        std::this_thread::sleep_for(100ms);
      }
      return false;
    };
    for (int i = 0; i < 100 && !fs::exists("owned-request"); ++i)
      std::this_thread::sleep_for(100ms);
    requested = fs::exists("owned-request");
    key(SDLK_p);
    responsive = progressIs(game, GameProgress::InProgress);
    const auto *system = std::find(GameShell::kSystems,
                                   GameShell::kSystems + GameShell::kNumSystems,
                                   SystemType::Steam);
    assert(system != GameShell::kSystems + GameShell::kNumSystems);
    const auto click = [](int x, int y) {
      SDL_Event event{};
      event.type = SDL_MOUSEBUTTONDOWN;
      event.button.button = SDL_BUTTON_LEFT;
      event.button.x = x;
      event.button.y = y;
      assert(SDL_PushEvent(&event) == 1);
      std::this_thread::sleep_for(200ms);
    };
    const int steamRow = static_cast<int>(
        std::count_if(GameShell::kSystems, system, [](SystemType type) {
          return systemFamily(type) == SystemFamily::Microsoft;
        }));
    // Dummy video has no input focus, so controller events are intentionally
    // ignored.
    click(440, 25);
    click(440 + (steamRow / 12) * 230, 50 + 6 + (steamRow % 12) * 26 + 13);
    key(SDLK_p);
    cardRemoved = progressIs(steamGame, GameProgress::InProgress);
    std::ofstream("release-owned") << "release";
    for (int i = 0; i < 100 && !fs::exists("cover-started"); ++i)
      std::this_thread::sleep_for(100ms);
    if (fs::exists("cover-started")) {
      GameEntry ownedGame;
      ownedGame.system = SystemType::Steam;
      ownedGame.romPath = "101";
      key(SDLK_p);
      publishedBeforeArtwork = progressIs(ownedGame, GameProgress::InProgress);
    }
    std::ofstream("release-cover") << "release";
    std::this_thread::sleep_for(2s);
    std::ofstream("fail-owned") << "fixture";
    postShellMessage("Steam provider recovery probe",
                     ShellRecoveryAction::SteamLibrary);
    key(SDLK_F4);
    key(SDLK_RIGHT);
    key(SDLK_r);
    key(SDLK_RETURN);
    for (int i = 0; i < 50 && !fs::exists("failed-request"); ++i)
      std::this_thread::sleep_for(100ms);
    key(SDLK_c);
    char *details = SDL_GetClipboardText();
    assert(details);
    recoveryLoading =
        std::string(details).find("Loading Steam...") != std::string::npos;
    SDL_free(details);
    key(SDLK_RETURN);
    std::ifstream requests("owned-count");
    const std::string count{std::istreambuf_iterator<char>(requests),
                            std::istreambuf_iterator<char>()};
    assert(std::count(count.begin(), count.end(), '\n') == 2);
    std::ofstream("release-failure") << "release";
    std::this_thread::sleep_for(2s);
    key(SDLK_r);
    key(SDLK_c);
    details = SDL_GetClipboardText();
    assert(details);
    assert(std::string(details).find("Previous library entries kept") !=
               std::string::npos &&
           std::string(details).find("Refresh Steam library") !=
               std::string::npos);
    SDL_free(details);
    key(SDLK_ESCAPE);
    key(SDLK_p);
    GameEntry retained;
    retained.system = SystemType::Steam;
    retained.romPath = "101";
    retainedAfterFailure = progressIs(retained, GameProgress::Complete);
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    assert(SDL_PushEvent(&quit) == 1);
  });
  shell.run(library, "saves/covers", true);
  input.join();
  shell.cleanup();
  assert(requested && responsive && cardRemoved && publishedBeforeArtwork &&
         recoveryLoading && retainedAfterFailure);
  assert(!fs::exists("pkill-called"));
  const auto games = library.gamesForSystem(SystemType::Steam);
  assert(games.size() == 1 && games[0].displayName == "Owned test");
  assert(SDL_JoystickDetachVirtual(device) == 0);
  SDL_Quit();
}

#include "GameProgress.hpp"
#include "GameShell.hpp"

#include <SDL2/SDL.h>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path home = fs::absolute(argv[1]);
  fs::current_path(home);
  fs::create_directories("Steam/steamapps");
  fs::create_directories("saves");
  fs::create_directories("bin");
  setenv("HOME", home.c_str(), 1);
  setenv("STEAM_ROOT", (home / "Steam").c_str(), 1);
  setenv("SDL_VIDEODRIVER", "dummy", 1);
  unsetenv("DISPLAY");
  const std::string path = (home / "bin").string() + ":" + getenv("PATH");
  setenv("PATH", path.c_str(), 1);
  std::ofstream("bin/curl") << "#!/bin/sh\nexit 1\n";
  std::ofstream("bin/pkill") << "#!/bin/sh\ntouch pkill-called\n";
  fs::permissions("bin/curl", fs::perms::owner_all);
  fs::permissions("bin/pkill", fs::perms::owner_all);
  setenv("LEGENDARY_CONFIG_PATH", (home / "no-legendary-config").c_str(), 1);
  GameEntry steamStore;
  steamStore.system = SystemType::SteamStore;
  steamStore.romPath = "987654";
  steamStore.displayName = "SteamCatalogProbe";
  GameEntry epicStore;
  epicStore.system = SystemType::EpicStore;
  epicStore.romPath = "namespace:offer";
  epicStore.displayName = "EpicCatalogProbe";
  assert(
      store::writeCatalogCache("saves/steam_store_catalog.tsv", {steamStore}));
  assert(store::writeCatalogCache("saves/epic_store_catalog.tsv", {epicStore}));
  assert(SDL_Init(SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) == 0);
  const int device =
      SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 2, 16, 1);
  assert(device >= 0 && SDL_IsGameController(device));
  char guid[33];
  SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(device), guid,
                            sizeof(guid));
  std::ofstream("saves/controller_sdlmap.txt")
      << guid
      << ",Test controller,a:b0,b:b1,leftstick:b7,leftx:a0,lefty:a1,"
         "platform:Linux,\n";

  const std::string coverDir =
      "saves/covers/" + GameLibrary::systemDirName(SystemType::NES);
  fs::create_directories(coverDir);
  GameLibrary library;
  for (int i = 0; i < 250; ++i) {
    char name[32];
    std::snprintf(name, sizeof(name), "Paged %03d", i);
    GameEntry game;
    game.system = SystemType::NES;
    game.romPath = std::string("Roms/") + name + ".nes";
    game.displayName = name;
    library.games().push_back(game);
    std::ofstream(coverDir + "/" + name + ".png") << "cover";
  }
  const auto &games = library.games();

  GameShell shell;
  assert(shell.init());
  std::atomic<bool> nextPage{false}, previousPage{false}, searched{false},
      steamSearched{false}, epicSearched{false};
  std::thread input([&]() {
    auto push = [](SDL_Event event) {
      assert(SDL_PushEvent(&event) == 1);
      std::this_thread::sleep_for(150ms);
    };
    auto key = [&](SDL_Keycode code, Uint16 mod = KMOD_NONE) {
      SDL_Event event{};
      event.type = SDL_KEYDOWN;
      event.key.keysym.sym = code;
      event.key.keysym.mod = mod;
      push(event);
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
    key(SDLK_PAGEDOWN);
    key(SDLK_p);
    nextPage = progressIs(games[100], GameProgress::InProgress);
    // Up from the first row crosses back to the last rows of page 1.
    key(SDLK_UP);
    key(SDLK_p);
    previousPage = progressIs(games[93], GameProgress::InProgress);
    key(SDLK_f, KMOD_CTRL);
    SDL_Event text{};
    text.type = SDL_TEXTINPUT;
    std::snprintf(text.text.text, sizeof(text.text.text), "paged 245");
    push(text);
    SDL_Event l3{};
    l3.type = SDL_CONTROLLERBUTTONDOWN;
    l3.cbutton.button = SDL_CONTROLLER_BUTTON_LEFTSTICK;
    push(l3);
    searched = progressIs(games[245], GameProgress::InProgress);
    auto searchStore = [&](const GameEntry &entry) {
      key(SDLK_ESCAPE);
      SDL_Event query{};
      query.type = SDL_TEXTINPUT;
      std::snprintf(query.text.text, sizeof(query.text.text), "%s",
                    entry.displayName.c_str());
      push(query);
      for (int i = 0; i < 10; ++i) {
        push(l3);
        if (progressIs(entry, GameProgress::InProgress))
          return true;
      }
      return false;
    };
    steamSearched = searchStore(steamStore);
    epicSearched = searchStore(epicStore);
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    assert(SDL_PushEvent(&quit) == 1);
  });
  shell.run(library, "saves/covers", true);
  input.join();
  shell.cleanup();
  assert(nextPage && previousPage && searched && steamSearched && epicSearched);
  assert(!fs::exists("pkill-called"));
  // Only the two visited pages and the search hit had covers looked up.
  for (int i = 0; i < 250; ++i) {
    const bool visited = i < 200 || i == 245;
    assert(games[i].coverLookupDone == visited);
    assert(games[i].coverPath.empty() == !visited);
  }
  assert(SDL_JoystickDetachVirtual(device) == 0);
  SDL_Quit();
}

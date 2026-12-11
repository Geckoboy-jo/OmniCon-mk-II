#include "GameCollections.hpp"
#include "GameProgress.hpp"
#include "GameShell.hpp"

#include <SDL2/SDL.h>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <thread>

using namespace std::chrono_literals;

int main(int argc, char **argv) {
  assert(argc == 2);
  std::filesystem::current_path(argv[1]);
  setenv("SDL_VIDEODRIVER", "dummy", 1);
  unsetenv("DISPLAY");

  GameLibrary library;
  GameEntry first;
  first.system = SystemType::NES;
  first.romPath = "Roms/first.nes";
  first.displayName = "First";
  GameEntry second = first;
  second.romPath = "Roms/second.nes";
  second.displayName = "Second";
  library.games().push_back(first);
  library.games().push_back(second);

  GameShell shell;
  assert(shell.init());
  std::atomic<bool> actionsOk{true};
  std::thread input([&]() {
    // The WSL controller discovery phase can consume events for four seconds.
    std::this_thread::sleep_for(5s);
    auto key = [](SDL_Keycode code) {
      SDL_Event event{};
      event.type = SDL_KEYDOWN;
      event.key.keysym.sym = code;
      assert(SDL_PushEvent(&event) == 1);
      std::this_thread::sleep_for(80ms);
    };
    auto controller = [](Uint8 button) {
      SDL_Event event{};
      event.type = SDL_CONTROLLERBUTTONDOWN;
      event.cbutton.button = button;
      assert(SDL_PushEvent(&event) == 1);
      std::this_thread::sleep_for(80ms);
    };
    auto click = [](int x, int y) {
      SDL_Event event{};
      event.type = SDL_MOUSEBUTTONDOWN;
      event.button.button = SDL_BUTTON_LEFT;
      event.button.x = x;
      event.button.y = y;
      assert(SDL_PushEvent(&event) == 1);
      std::this_thread::sleep_for(80ms);
    };
    auto waitFor = [](const auto &condition) {
      for (int i = 0; i < 50; ++i) {
        if (condition())
          return true;
        std::this_thread::sleep_for(100ms);
      }
      return false;
    };
    key(SDLK_RIGHT);
    key(SDLK_F3);
    key(SDLK_n);
    SDL_Event text{};
    text.type = SDL_TEXTINPUT;
    std::strcpy(text.text.text, "Plan");
    assert(SDL_PushEvent(&text) == 1);
    key(SDLK_RETURN);
    key(SDLK_SPACE);
    const bool added = waitFor([&]() {
      GameCollections store;
      std::string error;
      return store.load("saves/game_collections.txt", error) &&
             store.contains("Plan", second);
    });
    if (added) {
      key(SDLK_RETURN);
      key(SDLK_0);
      key(SDLK_F3);
      key(SDLK_RETURN);
      key(SDLK_p);
      const bool filtered = waitFor([&]() {
        GameProgressStore store;
        std::string error;
        return store.load("saves/game_progress.txt", error) &&
               store.get(second) == GameProgress::InProgress &&
               store.get(first) == GameProgress::Unmarked;
      });
      if (filtered) {
        controller(SDL_CONTROLLER_BUTTON_RIGHTSTICK);
        controller(SDL_CONTROLLER_BUTTON_X);
        controller(SDL_CONTROLLER_BUTTON_A);
        key(SDLK_p);
        click(1200, 20);
        click(245, 535);
        SDL_Event extra{};
        extra.type = SDL_TEXTINPUT;
        std::strcpy(extra.text.text, "Extra");
        assert(SDL_PushEvent(&extra) == 1);
        key(SDLK_RETURN);
        const bool created = waitFor([&]() {
          GameCollections store;
          std::string error;
          return store.load("saves/game_collections.txt", error) &&
                 store.names().size() == 2;
        });
        if (created) {
          click(250, 253);
          click(1200, 20);
          click(950, 253);
          click(950, 253);
          key(SDLK_ESCAPE);
          key(SDLK_p);
        }
        actionsOk = created;
      } else {
        actionsOk = false;
      }
    } else {
      actionsOk = false;
    }
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    assert(SDL_PushEvent(&quit) == 1);
  });
  shell.run(library, "saves/covers");
  input.join();
  shell.cleanup();
  assert(actionsOk);

  GameCollections store;
  std::string error;
  assert(store.load("saves/game_collections.txt", error));
  assert(store.names().size() == 1);
  assert(!store.contains("Plan", second));
  GameProgressStore progress;
  assert(progress.load("saves/game_progress.txt", error));
  assert(progress.get(first) == GameProgress::InProgress);
  assert(progress.get(second) == GameProgress::InProgress);
  return 0;
}

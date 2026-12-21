#include "GameShell.hpp"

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
  const fs::path root = fs::absolute(argv[1]);
  fs::current_path(root);
  fs::create_directories("bin");
  fs::create_directories(".omnicon");
  fs::create_directories("Steam");
  fs::create_directories("saves");
  std::ofstream("saves/controller_sdlmap.txt")
      << "00000000000000000000000000000000,Itch test,a:b0,b:b1,"
         "platform:Linux,\n";
  setenv("HOME", root.c_str(), 1);
  setenv("STEAM_ROOT", (root / "Steam").c_str(), 1);
  setenv("LEGENDARY_CONFIG_PATH", (root / "no-legendary").c_str(), 1);
  setenv("SDL_VIDEODRIVER", "dummy", 1);
  unsetenv("DISPLAY");
  const std::string path = (root / "bin").string() + ":" + getenv("PATH");
  setenv("PATH", path.c_str(), 1);
  std::ofstream(".omnicon/itch_token") << "fixture_token";
  fs::permissions(".omnicon/itch_token",
                  fs::perms::owner_read | fs::perms::owner_write);
  std::ofstream("bin/curl") << R"SH(#!/bin/sh
while [ "$#" -gt 0 ]; do
  if [ "$1" = "-K" ]; then shift; config=$1; fi
  shift
done
case "$(cat "$config")" in
  *owned-keys*page=1*)
    if [ -f fail-refresh ]; then
      touch failed-refresh
      printf '%s\n503' '{}'
      exit 0
    fi
    if [ -f failed-refresh ]; then touch recovered-refresh; fi
    if [ -f seen ]; then touch refreshed; fi
    touch seen
    printf '%s\n200' '{"page":1,"owned_keys":[{"game":{"id":42,"title":"OwnedFixture","classification":"game","url":"https://studio.itch.io/owned-fixture"}}]}' ;;
  *owned-keys*page=2*) printf '%s\n200' '{"page":2,"owned_keys":[]}' ;;
  *) exit 1 ;;
esac
)SH";
  const std::string opener =
      "#!/bin/sh\nprintf '%s\\n' \"$*\" > \"$HOME/opened-url.txt\"\n";
  std::ofstream("bin/cmd.exe") << opener;
  std::ofstream("bin/xdg-open") << opener;
  std::ofstream("bin/powershell.exe") << opener;
  for (const char *command : {"curl", "cmd.exe", "xdg-open", "powershell.exe"})
    fs::permissions(fs::path("bin") / command, fs::perms::owner_all);

  GameLibrary library;
  GameShell shell;
  assert(shell.init());
  bool opened = false, providerRecovered = false;
  std::thread input([&] {
    std::this_thread::sleep_for(6s);
    auto push = [](SDL_Event event) {
      assert(SDL_PushEvent(&event) == 1);
      std::this_thread::sleep_for(200ms);
    };
    {
      SDL_Event click{};
      click.type = SDL_MOUSEBUTTONDOWN;
      click.button.button = SDL_BUTTON_LEFT;
      click.button.x = 440;
      click.button.y = 25;
      push(click);
      click.button.x = 464;
      click.button.y = 303;
      push(click);
      SDL_Event key{};
      key.type = SDL_KEYDOWN;
      key.key.keysym.sym = SDLK_F5;
      push(key);
      for (int i = 0; i < 50 && !fs::exists("refreshed"); ++i)
        std::this_thread::sleep_for(100ms);
      key.key.keysym.sym = SDLK_f;
      key.key.keysym.mod = KMOD_CTRL;
      push(key);
      SDL_Event query{};
      query.type = SDL_TEXTINPUT;
      std::snprintf(query.text.text, sizeof(query.text.text), "OwnedFixture");
      push(query);
      key.key.keysym.sym = SDLK_RETURN;
      key.key.keysym.mod = KMOD_NONE;
      for (int i = 0; i < 50; ++i) {
        push(key);
        std::ifstream file("opened-url.txt");
        std::string command;
        std::getline(file, command);
        if (command.find("https://studio.itch.io/owned-fixture") !=
            std::string::npos) {
          opened = true;
          break;
        }
        std::this_thread::sleep_for(100ms);
      }
    }
    std::this_thread::sleep_for(1s);
    std::ofstream("fail-refresh") << "fixture";
    SDL_Event action{};
    action.type = SDL_KEYDOWN;
    action.key.keysym.sym = SDLK_F4;
    push(action);
    postShellMessage("itch.io provider recovery probe",
                     ShellRecoveryAction::ItchAccount);
    action.key.keysym.sym = SDLK_RIGHT;
    push(action);
    action.key.keysym.sym = SDLK_r;
    push(action);
    action.key.keysym.sym = SDLK_RETURN;
    push(action);
    for (int i = 0; i < 50 && !fs::exists("failed-refresh"); ++i)
      std::this_thread::sleep_for(100ms);
    assert(fs::exists("failed-refresh"));
    std::this_thread::sleep_for(1s);
    action.key.keysym.sym = SDLK_r;
    push(action);
    action.key.keysym.sym = SDLK_c;
    push(action);
    char *details = SDL_GetClipboardText();
    assert(details);
    assert(std::string(details).find("HTTP 503") != std::string::npos &&
           std::string(details).find("Refresh itch.io library") !=
               std::string::npos);
    SDL_free(details);
    fs::remove("fail-refresh");
    action.key.keysym.sym = SDLK_RETURN;
    push(action);
    for (int i = 0; i < 50 && !fs::exists("recovered-refresh"); ++i)
      std::this_thread::sleep_for(100ms);
    providerRecovered = fs::exists("recovered-refresh");
    std::this_thread::sleep_for(1s);
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    assert(SDL_PushEvent(&quit) == 1);
  });
  shell.run(library, "covers", false);
  input.join();
  shell.cleanup();
  assert(opened);
  assert(providerRecovered);
  assert(fs::exists("refreshed"));
  assert(library.games().size() == 1);
  assert(store::isItchOwned(library.games()[0]));
}

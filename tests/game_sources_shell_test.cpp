#include "DownloadManager.hpp"
#include "GameShell.hpp"
#include "ShellMessage.hpp"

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
  fs::create_directories("Steam");
  fs::create_directories("saves");
  std::ofstream("saves/controller_sdlmap.txt")
      << "00000000000000000000000000000000,Source test,a:b0,b:b1,"
         "platform:Linux,\n";
  setenv("HOME", root.c_str(), 1);
  setenv("STEAM_ROOT", (root / "Steam").c_str(), 1);
  setenv("LEGENDARY_CONFIG_PATH", (root / "no-legendary").c_str(), 1);
  setenv("SDL_VIDEODRIVER", "dummy", 1);
  unsetenv("DISPLAY");
  const std::string path = (root / "bin").string() + ":" + getenv("PATH");
  setenv("PATH", path.c_str(), 1);
  std::ofstream("bin/curl") << "#!/bin/sh\ncase \"$*\" in\n"
                               "  *notification-probe*) exit 0 ;;\n"
                               "  *) exit 1 ;;\nesac\n";
  const std::string opener =
      "#!/bin/sh\nprintf '%s\\n' \"$*\" > \"$HOME/opened-url.txt\"\n";
  std::ofstream("bin/cmd.exe") << opener;
  std::ofstream("bin/xdg-open") << opener;
  std::ofstream("bin/powershell.exe") << opener;
  for (const char *command : {"curl", "cmd.exe", "xdg-open", "powershell.exe"})
    fs::permissions(fs::path("bin") / command, fs::perms::owner_all);
  GameLibrary library;
  for (int i = 1; i <= 2; ++i) {
    GameEntry game;
    game.system = SystemType::ItchStore;
    game.romPath = std::to_string(i);
    game.displayName = "SourceProbe";
    game.storeUrl = "https://studio.itch.io/source-" + std::to_string(i);
    library.games().push_back(game);
  }
  GameShell shell;
  assert(shell.init());
  auto &downloads = DownloadManager::instance();
  downloads.init("saves/download_queue.json", "Roms");
  downloads.startWorker();
  bool cancelled = false, chosen = false, notificationShown = false;
  std::thread input([&] {
    std::this_thread::sleep_for(6s);
    auto push = [](SDL_Event event) {
      assert(SDL_PushEvent(&event) == 1);
      std::this_thread::sleep_for(250ms);
    };
    auto key = [&](SDL_Keycode code, Uint16 mod = KMOD_NONE) {
      SDL_Event event{};
      event.type = SDL_KEYDOWN;
      event.key.keysym.sym = code;
      event.key.keysym.mod = mod;
      push(event);
    };
    key(SDLK_f, KMOD_CTRL);
    SDL_Event query{};
    query.type = SDL_TEXTINPUT;
    std::snprintf(query.text.text, sizeof(query.text.text), "source-2");
    push(query);
    key(SDLK_RETURN);
    key(SDLK_p);
    key(SDLK_ESCAPE);
    cancelled = !fs::exists("opened-url.txt");
    QueuedDownload probe;
    probe.name = "Notification probe";
    probe.url = "https://example.test/notification-probe.nes";
    probe.system = "NES";
    probe.sizeBytes = 1;
    downloads.enqueue(probe);
    for (int i = 0; i < 100; ++i) {
      std::string message;
      if (currentShellMessage(message) &&
          message.find("Download failed: Downloaded file is empty.") !=
              std::string::npos &&
          message.find("\nNotification probe - select to retry.") !=
              std::string::npos) {
        notificationShown = true;
        break;
      }
      std::this_thread::sleep_for(100ms);
    }
    key(SDLK_RETURN);
    SDL_Event button{};
    button.type = SDL_CONTROLLERBUTTONDOWN;
    button.cbutton.button = SDL_CONTROLLER_BUTTON_DPAD_DOWN;
    push(button);
    button.cbutton.button = SDL_CONTROLLER_BUTTON_LEFTSTICK;
    push(button);
    button.cbutton.button = SDL_CONTROLLER_BUTTON_A;
    push(button);
    for (int i = 0; i < 50; ++i) {
      std::ifstream file("opened-url.txt");
      std::string command;
      std::getline(file, command);
      if (command.find("https://studio.itch.io/source-2") !=
          std::string::npos) {
        chosen = true;
        break;
      }
      std::this_thread::sleep_for(100ms);
    }
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    assert(SDL_PushEvent(&quit) == 1);
  });
  shell.run(library, "covers", false);
  input.join();
  shell.cleanup();
  assert(cancelled);
  assert(chosen);
  assert(notificationShown);
  assert(library.games().size() == 2);
  GameProgressStore progress;
  std::string error;
  assert(progress.load("saves/game_progress.txt", error));
  for (const auto &game : library.games())
    assert(progress.get(game) == GameProgress::InProgress);
}

#include "DownloadManager.hpp"
#include "GameShell.hpp"

#include <cassert>
#include <chrono>
#include <cstdio>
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
  fs::create_directories("scripts");
  fs::create_directories(".config/retroarch");
  std::ofstream(".config/retroarch/retroarch.cfg")
      << "system_directory = \"Misc BIOS\"\n"
         "savefile_directory = \"~/ra-saves\"\n"
         "savestate_directory = \"~/ra-states\"\n";
  std::ofstream("scripts/libretro_cores.txt") << "fceumm\n";
  std::ofstream("scripts/install_deps.sh")
      << "echo fixture-automatic-install\n"
         "mkdir -p third_party/libretro\n"
         "printf '\\177ELFfixture' > third_party/libretro/fceumm_libretro.so\n"
         "i=0; while [ \"$i\" -lt 1500 ]; do\n"
         "printf 'fixture progress line %s "
         "........................................\\n' \"$i\"\n"
         "i=$((i + 1)); done\n"
         "printf fixture-final-line-without-newline";
  std::ofstream("saves/controller_sdlmap.txt")
      << "00000000000000000000000000000000,Setup test,a:b0,b:b1,"
         "platform:Linux,\n";
  setenv("HOME", root.c_str(), 1);
  setenv("STEAM_ROOT", (root / "Steam").c_str(), 1);
  setenv("LEGENDARY_CONFIG_PATH", (root / "no-legendary").c_str(), 1);
  setenv("SDL_VIDEODRIVER", "dummy", 1);
  unsetenv("DISPLAY");
  const std::string path = (root / "bin").string() + ":" + getenv("PATH");
  setenv("PATH", path.c_str(), 1);
  std::ofstream("bin/curl") << "#!/bin/sh\ncase \"$*\" in\n"
                               " *retry-probe*) printf '%s\\n' \"$*\" "
                               "> \"$HOME/retry-url.txt\" ;;\nesac\nexit 1\n";
  for (const char *name : {"cmd.exe", "xdg-open", "powershell.exe"})
    std::ofstream(fs::path("bin") / name)
        << "#!/bin/sh\nprintf '%s\\n' \"$*\" > \"$HOME/opened-url.txt\"\n";
  std::ofstream("bin/legendary") << "#!/bin/sh\nexit 1\n";
  for (const char *name :
       {"curl", "cmd.exe", "xdg-open", "powershell.exe", "legendary"})
    fs::permissions(fs::path("bin") / name, fs::perms::owner_all);

  GameLibrary library;
  GameEntry game;
  game.system = SystemType::ItchStore;
  game.romPath = "1";
  game.displayName = "LibraryProbe";
  game.storeUrl = "https://studio.itch.io/library-probe";
  library.games().push_back(game);
  GameEntry unavailable;
  unavailable.system = SystemType::PS4;
  unavailable.romPath = (root / "offline.elf").string();
  unavailable.displayName = "UnavailableConsole";
  std::ofstream(unavailable.romPath) << "fixture content";
  library.games().push_back(unavailable);
  setenv("OMNICON_PS4_LAUNCHER", (root / "missing-shadPS4").c_str(), 1);
  auto &downloads = DownloadManager::instance();
  downloads.init("saves/download_queue.json", "Roms");
  downloads.startWorker();
  GameShell shell;
  assert(shell.init());
  bool setupCopied = false, historyCopied = false, retained = false;
  bool retryTargeted = false, returnedToLibrary = false;
  bool commandCopied = false, docsOpened = false, epicPageOpened = false;
  bool modernSetupOpened = false, databaseCopied = false,
       providerRecovery = false;
  bool launcherRecovery = false, launcherDocsOpened = false;
  auto clipboard = [] {
    char *text = SDL_GetClipboardText();
    assert(text);
    const std::string copy = text;
    SDL_free(text);
    return copy;
  };
  std::thread input([&] {
    std::this_thread::sleep_for(6s);
    auto key = [](SDL_Keycode code, Uint16 mod = KMOD_NONE) {
      SDL_Event event{};
      event.type = SDL_KEYDOWN;
      event.key.keysym.sym = code;
      event.key.keysym.mod = mod;
      assert(SDL_PushEvent(&event) == 1);
      std::this_thread::sleep_for(250ms);
    };
    auto button = [](Uint8 code) {
      SDL_Event event{};
      event.type = SDL_CONTROLLERBUTTONDOWN;
      event.cbutton.button = code;
      assert(SDL_PushEvent(&event) == 1);
      std::this_thread::sleep_for(250ms);
    };
    for (int i = 0; i < 20; ++i) {
      key(SDLK_c);
      if (clipboard().find("Save directory") != std::string::npos) {
        setupCopied = true;
        break;
      }
    }
    for (int i = 0; i < 5; ++i)
      key(SDLK_DOWN);
    key(SDLK_k);
    commandCopied = clipboard() == "bash scripts/install_deps.sh --setup";
    key(SDLK_d);
    std::ifstream docs("opened-url.txt");
    std::string opened;
    std::getline(docs, opened);
    docsOpened = opened.find("https://docs.libretro.com/guides/install-gnu/") !=
                 std::string::npos;
    for (int i = 0; i < 4; ++i)
      key(SDLK_DOWN);
    key(SDLK_c);
    databaseCopied = clipboard().find("Remote library database access") !=
                         std::string::npos &&
                     clipboard().find("not configured") != std::string::npos;
    for (int i = 0; i < 2; ++i)
      key(SDLK_DOWN);
    key(SDLK_RETURN);
    std::ifstream epic("opened-url.txt");
    std::getline(epic, opened);
    key(SDLK_c);
    epicPageOpened =
        opened.find("https://legendary.gl/epiclogin") != std::string::npos &&
        clipboard().find("Paste Epic code") != std::string::npos;
    button(SDL_CONTROLLER_BUTTON_B);
    key(SDLK_F4);
    postShellMessage("Epic recovery probe: password=private-provider-secret",
                     ShellRecoveryAction::EpicAccount);
    button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    key(SDLK_r);
    key(SDLK_c);
    const auto providerDetails = clipboard();
    assert(providerDetails.find("Paste Epic code") != std::string::npos &&
           providerDetails.find("private-provider-secret") ==
               std::string::npos);
    assert(SDL_SetClipboardText("") == 0);
    button(SDL_CONTROLLER_BUTTON_A);
    key(SDLK_r);
    key(SDLK_c);
    providerRecovery =
        clipboard().find("No Epic login code on the clipboard") !=
            std::string::npos &&
        clipboard().find("Paste Epic code") != std::string::npos;
    button(SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    std::string message = "Activity probe: password=private-pwd\n";
    for (int i = 0; i < 100; ++i)
      message += "Long detail line " + std::to_string(i) + "\n";
    message += "ACTIVITY_END";
    QueuedDownload retry;
    retry.name = "Exact retry probe";
    retry.url = "https://example.test/retry-probe.nes";
    retry.system = "NES";
    retry.sizeBytes = 1;
    postShellMessage(message, retry);
    button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    key(SDLK_PAGEDOWN);
    button(SDL_CONTROLLER_BUTTON_X);
    const std::string copied = clipboard();
    historyCopied = copied.find("ACTIVITY_END") != std::string::npos &&
                    copied.find("private-pwd") == std::string::npos &&
                    copied.find(retry.url) != std::string::npos;
    button(SDL_CONTROLLER_BUTTON_A);
    for (int i = 0; i < 50; ++i) {
      std::ifstream file("retry-url.txt");
      std::string command;
      std::getline(file, command);
      if (command.find(retry.url) != std::string::npos) {
        retryTargeted = true;
        break;
      }
      std::this_thread::sleep_for(100ms);
    }
    std::this_thread::sleep_for(8100ms);
    key(SDLK_c);
    retained = clipboard().find("ACTIVITY_END") != std::string::npos;
    button(SDL_CONTROLLER_BUTTON_B);
    key(SDLK_f, KMOD_CTRL);
    SDL_Event query{};
    query.type = SDL_TEXTINPUT;
    std::snprintf(query.text.text, sizeof(query.text.text), "LibraryProbe");
    assert(SDL_PushEvent(&query) == 1);
    std::this_thread::sleep_for(250ms);
    key(SDLK_RETURN);
    for (int i = 0; i < 50; ++i) {
      std::ifstream file("opened-url.txt");
      std::string command;
      std::getline(file, command);
      if (command.find(game.storeUrl) != std::string::npos) {
        returnedToLibrary = true;
        break;
      }
      std::this_thread::sleep_for(100ms);
    }
    key(SDLK_f, KMOD_CTRL);
    for (size_t i = 0; i < game.displayName.size(); ++i)
      key(SDLK_BACKSPACE);
    std::snprintf(query.text.text, sizeof(query.text.text), "%s",
                  unavailable.displayName.c_str());
    assert(SDL_PushEvent(&query) == 1);
    std::this_thread::sleep_for(250ms);
    key(SDLK_RETURN);
    for (int i = 0; i < 30 && !modernSetupOpened; ++i) {
      key(SDLK_c);
      const auto sourceDetails = clipboard();
      modernSetupOpened =
          sourceDetails.find("PS4 launcher and installed firmware") !=
              std::string::npos &&
          sourceDetails.find("OMNICON_PS4_LAUNCHER") != std::string::npos;
    }
    button(SDL_CONTROLLER_BUTTON_B);
    key(SDLK_f, KMOD_CTRL);
    for (size_t i = 0; i < unavailable.displayName.size(); ++i)
      key(SDLK_BACKSPACE);
    std::snprintf(query.text.text, sizeof(query.text.text), "%s",
                  game.displayName.c_str());
    assert(SDL_PushEvent(&query) == 1);
    std::this_thread::sleep_for(8100ms);
    key(SDLK_F4);
    button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    key(SDLK_c);
    const auto launcherDetails = clipboard();
    assert(launcherDetails.find("Open PlayStation 4 setup") !=
               std::string::npos &&
           launcherDetails.find("OMNICON_PS4_LAUNCHER") != std::string::npos);
    SDL_Event recoveryEvents[4]{};
    const SDL_Keycode recoveryKeys[] = {SDLK_LEFT, SDLK_r, SDLK_RIGHT};
    for (int i = 0; i < 3; ++i) {
      recoveryEvents[i].type = SDL_KEYDOWN;
      recoveryEvents[i].key.keysym.sym = recoveryKeys[i];
    }
    recoveryEvents[3].type = SDL_CONTROLLERBUTTONDOWN;
    recoveryEvents[3].cbutton.button = SDL_CONTROLLER_BUTTON_A;
    recoveryEvents[3].cbutton.state = SDL_PRESSED;
    // Keep the unrelated refresh future held until recovery cancels it.
    assert(SDL_PeepEvents(recoveryEvents, 4, SDL_ADDEVENT, SDL_FIRSTEVENT,
                          SDL_LASTEVENT) == 4);
    for (int i = 0; i < 30 && !launcherRecovery; ++i) {
      key(SDLK_c);
      const auto sourceDetails = clipboard();
      launcherRecovery =
          sourceDetails.find("PS4 launcher and installed firmware") !=
              std::string::npos &&
          sourceDetails.find("OMNICON_PS4_LAUNCHER") != std::string::npos;
    }
    key(SDLK_d);
    std::ifstream launcherDocs("opened-url.txt");
    std::string launcherUrl;
    std::getline(launcherDocs, launcherUrl);
    launcherDocsOpened =
        launcherUrl.find("https://shadps4.net/") != std::string::npos;
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    assert(SDL_PushEvent(&quit) == 1);
  });
  shell.run(library, "covers", false, true, true);
  input.join();
  shell.cleanup();
  assert(setupCopied);
  assert(commandCopied);
  assert(docsOpened);
  assert(epicPageOpened);
  assert(historyCopied);
  assert(retained);
  assert(retryTargeted);
  assert(returnedToLibrary);
  assert(modernSetupOpened);
  assert(databaseCopied);
  assert(providerRecovery);
  assert(launcherRecovery && launcherDocsOpened);
  assert(fs::exists("third_party/libretro/fceumm_libretro.so"));
  const auto history = shellNotificationHistory();
  assert(std::any_of(history.begin(), history.end(), [](const auto &item) {
    return item.message.find("Installer finished; rechecking dependencies.") !=
           std::string::npos;
  }));
  assert(std::any_of(history.begin(), history.end(), [](const auto &item) {
    return item.message.find("fixture progress line 1499") != std::string::npos;
  }));
  assert(std::any_of(history.begin(), history.end(), [](const auto &item) {
    return item.message.find("fixture-final-line-without-newline") !=
           std::string::npos;
  }));
  assert(std::any_of(history.begin(), history.end(), [](const auto &item) {
    return item.message.find("Dependency output truncated in Activity") !=
           std::string::npos;
  }));
  bool seen = false;
  std::string error;
  assert(readSetupSeen(seen, error) && seen);
  assert(library.games().front().romPath == game.romPath);
}

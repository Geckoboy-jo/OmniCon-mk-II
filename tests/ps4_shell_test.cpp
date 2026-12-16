#include "GameShell.hpp"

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

static std::atomic<int> hidden{0};
static std::atomic<int> shown{0};

extern "C" void __real_SDL_HideWindow(SDL_Window *);
extern "C" void __real_SDL_ShowWindow(SDL_Window *);
extern "C" void __wrap_SDL_HideWindow(SDL_Window *window) {
  __real_SDL_HideWindow(window);
  if (SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) {
    ++hidden;
    if (const char *root = std::getenv("TEST_ROOT"))
      std::ofstream(fs::path(root) / "library-hidden") << "hidden";
  }
}
extern "C" void __wrap_SDL_ShowWindow(SDL_Window *window) {
  __real_SDL_ShowWindow(window);
  if (SDL_GetWindowFlags(window) & SDL_WINDOW_SHOWN)
    ++shown;
}

template <typename Predicate> bool waitFor(Predicate predicate) {
  for (int i = 0; i < 200; ++i) {
    if (predicate())
      return true;
    std::this_thread::sleep_for(50ms);
  }
  return false;
}

void runCase(const fs::path &root, const fs::path &helper,
             const std::string &mapping, bool package, bool ps5 = false) {
  fs::create_directories(root / "scripts");
  fs::create_directories(root / "saves");
  fs::current_path(root);
  fs::copy_file(helper, "scripts/ps4_pkg_launch.sh");
  std::ofstream("saves/controller_sdlmap.txt") << mapping;
  std::ofstream("emulator")
      << "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$TEST_ROOT/args\"\n"
         "touch \"$TEST_ROOT/game-started\"\n"
         "while [ ! -f \"$TEST_ROOT/exit-game\" ]; do sleep 0.05; done\n";
  std::ofstream("extractor")
      << "#!/bin/sh\n"
         "if [ \"$1\" = info ]; then exit 0; fi\n"
         "touch \"$TEST_ROOT/extract-started\"\n"
         "while [ ! -f \"$TEST_ROOT/continue-extract\" ]; do sleep 0.05; done\n"
         "while [ \"$#\" -gt 0 ]; do\n"
         "  if [ \"$1\" = --output ]; then printf boot > \"$2/eboot.bin\"; "
         "exit 0; fi\n"
         "  shift\n"
         "done\nexit 1\n";
  fs::permissions("emulator", fs::perms::owner_all);
  fs::permissions("extractor", fs::perms::owner_all);
  assert(setenv("TEST_ROOT", root.c_str(), 1) == 0);
  assert(setenv("HOME", root.c_str(), 1) == 0);
  assert(setenv("OMNICON_PS4_LAUNCHER", (root / "emulator").c_str(), 1) == 0);
  assert(setenv("OMNICON_PS5_LAUNCHER", (root / "emulator").c_str(), 1) == 0);
  assert(setenv("OMNICON_PS4_PKG_EXTRACTOR", (root / "extractor").c_str(), 1) ==
         0);
  unsetenv("OMNICON_PS4_PKG_PASSCODE_FILE");

  GameLibrary library;
  GameEntry game;
  game.system = ps5 ? SystemType::PS5 : SystemType::PS4;
  game.displayName = "Test game";
  game.romPath =
      package ? (root / "game.pkg").string() : (root / "eboot.bin").string();
  std::ofstream(game.romPath) << "game";
  library.games().push_back(game);

  GameShell shell;
  assert(shell.init());
  hidden = 0;
  shown = 0;
  std::atomic<bool> started{false}, hiddenDuringGame{false},
      visibleDuringExtraction{true}, restored{false};
  std::thread input([&] {
    std::this_thread::sleep_for(500ms);
    SDL_Event enter{};
    enter.type = SDL_KEYDOWN;
    enter.key.keysym.sym = SDLK_RETURN;
    SDL_PushEvent(&enter);
    if (package) {
      if (waitFor([&] { return fs::exists(root / "extract-started"); })) {
        std::this_thread::sleep_for(250ms);
        visibleDuringExtraction = hidden.load() == 0;
        std::ofstream(root / "continue-extract") << "continue";
      } else {
        visibleDuringExtraction = false;
        std::ofstream(root / "continue-extract") << "continue";
      }
    }
    started = waitFor([&] { return fs::exists(root / "game-started"); });
    hiddenDuringGame = waitFor([&] { return hidden.load() > 0; });
    std::ofstream(root / "exit-game") << "exit";
    restored = waitFor([&] { return shown.load() > 0; });
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    SDL_PushEvent(&quit);
  });
  shell.run(library, "saves/covers");
  input.join();
  shell.cleanup();
  assert(started && hiddenDuringGame && visibleDuringExtraction && restored);
  std::ifstream arguments("args");
  std::string option, value;
  std::getline(arguments, option);
  std::getline(arguments, value);
  if (ps5) {
    assert(option == game.romPath && value == "--window-mode=borderless");
  } else {
    assert(option == "--fullscreen" && value == "true");
  }
}

void runSwitchCase(const fs::path &root, const std::string &mapping,
                   bool switch2, bool fail) {
  fs::create_directories(root / "saves");
  fs::current_path(root);
  std::ofstream("saves/controller_sdlmap.txt") << mapping;
  std::ofstream("emulator")
      << "#!/bin/sh\n"
         "if [ -f \"$TEST_ROOT/library-hidden\" ]; then "
         "touch \"$TEST_ROOT/hidden-before-start\"; fi\n"
         "touch \"$TEST_ROOT/game-started\"\n"
         "while [ ! -f \"$TEST_ROOT/exit-game\" ]; do sleep 0.05; done\n";
  fs::permissions("emulator", fs::perms::owner_all);
  assert(setenv("TEST_ROOT", root.c_str(), 1) == 0);
  assert(setenv("HOME", root.c_str(), 1) == 0);
  assert(unsetenv("OMNICON_SWITCH_LAUNCHER") == 0);
  const std::string launcher =
      (root / (fail ? "missing-emulator" : "emulator")).string();
  assert(setenv("OMNICON_SWITCH2_LAUNCHER", launcher.c_str(), 1) == 0);

  GameLibrary library;
  GameEntry game;
  game.system =
      switch2 ? SystemType::NintendoSwitch2 : SystemType::NintendoSwitch;
  game.displayName = "Test game";
  game.romPath = (root / "game.nsp").string();
  std::ofstream(game.romPath) << "game";
  library.games().push_back(game);

  GameShell shell;
  assert(shell.init());
  hidden = 0;
  shown = 0;
  std::atomic<bool> started{false}, hiddenBeforeStart{false}, restored{false};
  std::thread input([&] {
    std::this_thread::sleep_for(500ms);
    SDL_Event enter{};
    enter.type = SDL_KEYDOWN;
    enter.key.keysym.sym = SDLK_RETURN;
    SDL_PushEvent(&enter);
    if (!fail) {
      started = waitFor([&] { return fs::exists(root / "game-started"); });
      hiddenBeforeStart = fs::exists(root / "hidden-before-start");
      std::ofstream(root / "exit-game") << "exit";
    }
    restored = waitFor([&] { return shown.load() > 0; });
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    SDL_PushEvent(&quit);
  });
  shell.run(library, "saves/covers");
  input.join();
  shell.cleanup();
  assert(hidden > 0 && restored);
  if (!fail)
    assert(started && hiddenBeforeStart);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root = fs::absolute(argv[1]);
  const fs::path helper = fs::absolute("scripts/ps4_pkg_launch.sh");
  setenv("SDL_VIDEODRIVER", "dummy", 1);
  unsetenv("DISPLAY");
  assert(SDL_Init(SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) == 0);
  const int device =
      SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 2, 16, 1);
  assert(device >= 0);
  char guid[33];
  SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(device), guid,
                            sizeof(guid));
  const std::string mapping =
      std::string(guid) + ",Test controller,a:b0,b:b1,leftstick:b7,leftx:a0,"
                          "lefty:a1,platform:Linux,\n";
  runCase(root / "direct", helper, mapping, false);
  runCase(root / "package", helper, mapping, true);
  runCase(root / "ps5", helper, mapping, false, true);
  runSwitchCase(root / "switch2", mapping, true, false);
  runSwitchCase(root / "switch", mapping, false, false);
  runSwitchCase(root / "switch2-failure", mapping, true, true);
  assert(SDL_JoystickDetachVirtual(device) == 0);
  SDL_Quit();
}

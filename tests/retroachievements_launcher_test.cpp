#include "RetroAchievementsLauncher.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/wait.h>

namespace fs = std::filesystem;
static std::string message;

void postShellMessage(const std::string &text) { message = text; }

int main(int argc, char **argv) {
  assert(argc == 2);
  fs::current_path(argv[1]);
  fs::create_directories("third_party/libretro");
  assert(setenv("OMNICON_RETROARCH_LAUNCHER", "/usr/bin/true", 1) == 0);
  struct Case {
    SystemType system;
    const char *core;
    const char *environment;
  };
  const Case cases[] = {
      {SystemType::NES, "fceumm", "OMNICON_NES_CORE"},
      {SystemType::SNES, "snes9x", "OMNICON_SNES_CORE"},
      {SystemType::GameBoy, "mgba", "OMNICON_MGBA_CORE"},
      {SystemType::GameBoyColor, "mgba", "OMNICON_MGBA_CORE"},
      {SystemType::GBA, "mgba", "OMNICON_MGBA_CORE"},
      {SystemType::NDS, "desmume", "OMNICON_NDS_CORE"},
      {SystemType::N64, "mupen64plus_next", "OMNICON_N64_RETROARCH_CORE"},
      {SystemType::Atari2600, "stella", "OMNICON_ATARI2600_CORE"},
      {SystemType::SegaGenesis, "genesis_plus_gx", "OMNICON_GENESIS_CORE"},
  };
  for (const auto &test : cases) {
    assert(unsetenv(test.environment) == 0);
    std::ofstream(fs::path("third_party/libretro") /
                  (std::string(test.core) + "_libretro.so"))
        << "test";
    assert(RetroAchievementsLauncher::supports(test.system));
    assert(RetroAchievementsLauncher(test.system).launch("game.rom"));
    assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  }
  assert(!RetroAchievementsLauncher::supports(SystemType::ThreeDS));
  assert(!RetroAchievementsLauncher::supports(SystemType::GameCube));
  assert(!RetroAchievementsLauncher::supports(SystemType::PS2));

  assert(setenv("OMNICON_NES_CORE", "missing.so", 1) == 0);
  message.clear();
  assert(!RetroAchievementsLauncher(SystemType::NES).launch("game.nes"));
  assert(message.find("core not found") != std::string::npos);
}

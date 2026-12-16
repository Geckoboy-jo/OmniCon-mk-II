#include "RetroAchievementsLauncher.hpp"
#include "FamicomDiskSystemConsoleLauncher.hpp"
#include "PCEngineCDConsoleLauncher.hpp"
#include "SG1000ConsoleLauncher.hpp"
#include "Sega32XConsoleLauncher.hpp"
#include "SegaCDConsoleLauncher.hpp"
#include "SegaPicoConsoleLauncher.hpp"
#include "SuperGrafxConsoleLauncher.hpp"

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
      {SystemType::SegaGenesis, "picodrive", "OMNICON_GENESIS_CORE"},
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
  fs::create_directories("Misc BIOS");
  std::ofstream("Misc BIOS/disksys.rom") << "test";
  std::ofstream("Misc BIOS/syscard3.pce") << "test";
  std::ofstream("Misc BIOS/bios_CD_U.bin") << "test";
  std::ofstream("third_party/libretro/mednafen_pce_libretro.so") << "test";
  FamicomDiskSystemConsoleLauncher fds;
  SegaMasterSystemConsoleLauncher sms;
  GameGearConsoleLauncher gameGear;
  SG1000ConsoleLauncher sg1000;
  SegaCDConsoleLauncher segaCD;
  Sega32XConsoleLauncher sega32X;
  SegaPicoConsoleLauncher segaPico;
  PCEngineConsoleLauncher pcEngine;
  PCEngineCDConsoleLauncher pcEngineCD;
  SuperGrafxConsoleLauncher superGrafx;
  struct SharedCase {
    const ConsoleLauncher &launcher;
    const char *environment;
    const char *path;
  };
  const SharedCase sharedCases[] = {
      {fds, "OMNICON_FDS_CORE", "game.fds"},
      {sms, "OMNICON_SMS_CORE", "game.sms"},
      {gameGear, "OMNICON_GAMEGEAR_CORE", "game.gg"},
      {sg1000, "OMNICON_SG1000_CORE", "game.sg"},
      {segaCD, "OMNICON_SEGACD_CORE", "game.cue"},
      {sega32X, "OMNICON_SEGA32X_CORE", "game.32x"},
      {segaPico, "OMNICON_SEGAPICO_CORE", "game.pco"},
      {pcEngine, "OMNICON_PCENGINE_CORE", "game.pce"},
      {pcEngineCD, "OMNICON_PCECD_CORE", "game.cue"},
      {superGrafx, "OMNICON_SUPERGRAFX_CORE", "game.sgx"},
  };
  for (const auto &test : sharedCases) {
    assert(unsetenv(test.environment) == 0);
    message.clear();
    assert(test.launcher.launch(test.path));
    assert(message.empty());
    assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
    assert(setenv(test.environment, "missing.so", 1) == 0);
    assert(!test.launcher.launch(test.path));
    assert(message.find("core not found") != std::string::npos);
    assert(unsetenv(test.environment) == 0);
  }
  assert(!RetroAchievementsLauncher::supports(SystemType::ThreeDS));
  assert(!RetroAchievementsLauncher::supports(SystemType::GameCube));
  assert(!RetroAchievementsLauncher::supports(SystemType::PS2));

  assert(setenv("OMNICON_NES_CORE", "missing.so", 1) == 0);
  message.clear();
  assert(!RetroAchievementsLauncher(SystemType::NES).launch("game.nes"));
  assert(message.find("core not found") != std::string::npos);
}

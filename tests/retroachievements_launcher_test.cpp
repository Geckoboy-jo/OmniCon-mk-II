#include "FamicomDiskSystemConsoleLauncher.hpp"
#include "NeoGeoAESConsoleLauncher.hpp"
#include "NeoGeoMVSConsoleLauncher.hpp"
#include "PCEngineCDConsoleLauncher.hpp"
#include "RetroAchievementsLauncher.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/wait.h>

namespace fs = std::filesystem;
static std::string message;

void postShellMessage(const std::string &text) { message = text; }

int main(int argc, char **argv) {
  assert(argc == 2);
  fs::current_path(argv[1]);
  fs::create_directories("third_party/libretro");
  const fs::path launcher = fs::absolute("capture-launch.sh");
  const fs::path arguments = fs::absolute("launcher-arguments.txt");
  {
    std::ofstream script(launcher);
    script << "#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$OMNICON_TEST_ARGS\"\n";
  }
  fs::permissions(launcher, fs::perms::owner_exec | fs::perms::owner_read |
                                fs::perms::owner_write);
  assert(setenv("OMNICON_RETROARCH_LAUNCHER", launcher.c_str(), 1) == 0);
  assert(setenv("OMNICON_TEST_ARGS", arguments.c_str(), 1) == 0);
  std::ofstream("retroarch_nes.cfg") << "video_vsync = \"false\"\n";
  std::ofstream("retroarch_controller.cfg") << "input_player1_b_btn = \"0\"\n";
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
    std::ifstream captured(arguments);
    const std::string args((std::istreambuf_iterator<char>(captured)),
                           std::istreambuf_iterator<char>());
    assert((args.find(fs::absolute("retroarch_nes.cfg").string()) !=
            std::string::npos) == (test.system == SystemType::NES));
  }
  assert(!RetroAchievementsLauncher::supports(SystemType::ThreeDS));
  assert(!RetroAchievementsLauncher::supports(SystemType::GameCube));
  assert(!RetroAchievementsLauncher::supports(SystemType::PS2));

  fs::create_directories("Misc BIOS/fbneo");
  std::ofstream("Misc BIOS/disksys.rom") << "test";
  std::ofstream("Misc BIOS/syscard3.pce") << "test";
  std::ofstream("Misc BIOS/fbneo/neogeo.zip") << "test";
  const char *additionalCores[] = {"mesen", "mednafen_supergrafx", "fbneo"};
  for (const auto *core : additionalCores)
    std::ofstream(fs::path("third_party/libretro") /
                  (std::string(core) + "_libretro.so"))
        << "test";
  struct AdditionalCase {
    const ConsoleLauncher *launcher;
    const char *environment;
    const char *core;
  };
  FamicomDiskSystemConsoleLauncher fds;
  PCEngineCDConsoleLauncher pcecd;
  NeoGeoAESConsoleLauncher aes;
  NeoGeoMVSConsoleLauncher mvs;
  const AdditionalCase additional[] = {
      {&fds, "OMNICON_FDS_CORE", "mesen_libretro.so"},
      {&pcecd, "OMNICON_PCECD_CORE", "mednafen_supergrafx_libretro.so"},
      {&aes, "OMNICON_NEOGEOAES_CORE", "fbneo_libretro.so"},
      {&mvs, "OMNICON_NEOGEOMVS_CORE", "fbneo_libretro.so"},
  };
  for (const auto &test : additional) {
    assert(unsetenv(test.environment) == 0);
    message.clear();
    assert(test.launcher->launch("game.rom"));
    assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
    std::ifstream captured(arguments);
    const std::string args((std::istreambuf_iterator<char>(captured)),
                           std::istreambuf_iterator<char>());
    assert(args.find(test.core) != std::string::npos);
    assert(args.find("\n-f\n") != std::string::npos);
    assert(args.find(fs::absolute("retroarch_controller.cfg").string()) !=
           std::string::npos);
    assert(message.empty());
  }
  std::ofstream("custom-core.so") << "test";
  assert(setenv("OMNICON_FDS_CORE", "custom-core.so", 1) == 0);
  assert(fds.launch("game.fds"));
  assert(waitpid(lastLaunchedGamePid(), nullptr, 0) > 0);
  std::ifstream customArgs(arguments);
  const std::string capturedCustom((std::istreambuf_iterator<char>(customArgs)),
                                   std::istreambuf_iterator<char>());
  assert(capturedCustom.find("custom-core.so") != std::string::npos);
  assert(unsetenv("OMNICON_FDS_CORE") == 0);

  assert(setenv("OMNICON_NES_CORE", "missing.so", 1) == 0);
  message.clear();
  assert(!RetroAchievementsLauncher(SystemType::NES).launch("game.nes"));
  assert(message.find("core not found") != std::string::npos);

  assert(unsetenv("OMNICON_NES_CORE") == 0);
  fs::remove("retroarch_nes.cfg");
  message.clear();
  assert(!RetroAchievementsLauncher(SystemType::NES).launch("game.nes"));
  assert(message.find("required RetroArch configuration missing") !=
         std::string::npos);
}

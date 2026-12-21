#pragma once

#include "RetroArchConsoleLauncher.hpp"
#include "SystemType.hpp"

class RetroAchievementsLauncher final : public RetroArchConsoleLauncher {
public:
  explicit RetroAchievementsLauncher(SystemType system) : system_(system) {}

  static bool supports(SystemType system) {
    switch (system) {
    case SystemType::NES:
    case SystemType::SNES:
    case SystemType::GameBoy:
    case SystemType::GameBoyColor:
    case SystemType::GBA:
    case SystemType::NDS:
    case SystemType::N64:
    case SystemType::Atari2600:
    case SystemType::SegaGenesis:
      return true;
    default:
      return false;
    }
  }

  bool launch(const std::string &path) const override {
    switch (system_) {
    case SystemType::NES:
      return launchRetroArch("NES", "OMNICON_NES_CORE", "fceumm_libretro.so",
                             path, "retroarch_nes.cfg", true);
    case SystemType::SNES:
      return launchRetroArch("SNES", "OMNICON_SNES_CORE", "snes9x_libretro.so",
                             path);
    case SystemType::GameBoy:
    case SystemType::GameBoyColor:
    case SystemType::GBA:
      return launchRetroArch("Game Boy", "OMNICON_MGBA_CORE",
                             "mgba_libretro.so", path);
    case SystemType::NDS:
      return launchRetroArch("Nintendo DS", "OMNICON_NDS_CORE",
                             "desmume_libretro.so", path);
    case SystemType::N64:
      return launchRetroArch("Nintendo 64", "OMNICON_N64_RETROARCH_CORE",
                             "mupen64plus_next_libretro.so", path);
    case SystemType::Atari2600:
      return launchRetroArch("Atari 2600", "OMNICON_ATARI2600_CORE",
                             "stella_libretro.so", path);
    case SystemType::SegaGenesis:
      return launchRetroArch("Sega Genesis", "OMNICON_GENESIS_CORE",
                             "genesis_plus_gx_libretro.so", path);
    default:
      return false;
    }
  }

private:
  SystemType system_;
};

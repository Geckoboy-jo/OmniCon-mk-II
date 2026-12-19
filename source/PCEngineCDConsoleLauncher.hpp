#pragma once
#include "RetroArchConsoleLauncher.hpp"

class PCEngineCDConsoleLauncher final : public RetroArchConsoleLauncher {
public:
  bool launch(const std::string &contentPath) const override {
    return launchRetroArchWithSystemFiles("TurboGrafx-CD", "OMNICON_PCECD_CORE",
                                          "mednafen_supergrafx_libretro.so",
                                          contentPath,
                                          requiredSystemFiles("OMNICON_PCECD_CORE"));
  }
};

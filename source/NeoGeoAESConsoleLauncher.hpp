#pragma once
#include "RetroArchConsoleLauncher.hpp"

class NeoGeoAESConsoleLauncher final : public RetroArchConsoleLauncher {
public:
  bool launch(const std::string &contentPath) const override {
    return launchRetroArchWithSystemFiles(
        "Neo Geo AES", "OMNICON_NEOGEOAES_CORE", "fbneo_libretro.so",
        contentPath, requiredSystemFiles("OMNICON_NEOGEOAES_CORE"));
  }
};

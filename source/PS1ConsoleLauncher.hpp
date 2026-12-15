#pragma once
#include "RetroArchConsoleLauncher.hpp"
#include "ShellMessage.hpp"
#include <filesystem>
#include <iostream>

class PS1ConsoleLauncher final : public RetroArchConsoleLauncher {
public:
  bool launch(const std::string &contentPath) const override {
    if (!std::filesystem::is_regular_file("retroarch_ps1.opt")) {
      std::cerr << "[PlayStation] Required core options missing: "
                   "retroarch_ps1.opt\n";
      postShellMessage("PlayStation: required core options missing.");
      return false;
    }
    std::error_code error;
    std::filesystem::create_directories("saves/ps1-logs", error);
    if (error) {
      std::cerr << "[PlayStation] Could not create renderer log directory: "
                << error.message() << "\n";
      postShellMessage("PlayStation: could not create renderer log directory.");
      return false;
    }
    return launchRetroArchWithSystemFiles(
        "PlayStation", "OMNICON_SWANSTATION_CORE", "swanstation_libretro.so",
        contentPath,
        "scph5500.bin|scph5501.bin|scph5502.bin|scph1001.bin|scph7502.bin",
        "retroarch_ps1.cfg");
  }
};

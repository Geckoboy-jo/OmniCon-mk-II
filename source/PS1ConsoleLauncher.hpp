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
    for (const char *directory : {"saves/ps1-logs", "saves/ps1/memory-cards",
                                  "saves/ps1/states"}) {
      std::error_code error;
      std::filesystem::create_directories(directory, error);
      if (error) {
        std::cerr << "[PlayStation] Could not create directory " << directory
                  << ": " << error.message() << "\n";
        postShellMessage("PlayStation: could not create " +
                         std::string(directory) + ".");
        return false;
      }
    }
    return launchRetroArchWithSystemFiles(
        "PlayStation", "OMNICON_SWANSTATION_CORE", "swanstation_libretro.so",
        contentPath,
        "scph5500.bin|scph5501.bin|scph5502.bin|scph1001.bin|scph7502.bin",
        "retroarch_ps1.cfg");
  }
};

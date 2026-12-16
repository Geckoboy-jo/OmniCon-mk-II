#pragma once

#include "RetroAchievementsLauncher.hpp"
#include "SaveManager.hpp"

#include <cerrno>
#include <iostream>
#include <string>
#include <sys/wait.h>

inline SystemType cliRetroArchSystemForExtension(const std::string &extension) {
  if (extension == ".gb")
    return SystemType::GameBoy;
  if (extension == ".gbc" || extension == ".sgb")
    return SystemType::GameBoyColor;
  if (extension == ".gba")
    return SystemType::GBA;
  if (extension == ".md" || extension == ".gen" || extension == ".smd" ||
      extension == ".68k" || extension == ".sgd")
    return SystemType::SegaGenesis;
  return SystemType::Unknown;
}

inline SystemType cliRetroArchSystemForCommand(const std::string &input,
                                              std::size_t &prefixLength) {
  struct Command {
    const char *prefix;
    SystemType system;
  };
  static const Command commands[] = {
      {"play-gb ", SystemType::GameBoy},
      {"play-gbc ", SystemType::GameBoyColor},
      {"play-gba ", SystemType::GBA},
      {"play-genesis ", SystemType::SegaGenesis},
  };
  for (const auto &command : commands) {
    const std::string prefix = command.prefix;
    if (input.rfind(prefix, 0) == 0) {
      prefixLength = prefix.size();
      return command.system;
    }
  }
  prefixLength = 0;
  return SystemType::Unknown;
}

inline void launchCliRetroArch(SystemType system, const std::string &path) {
  try {
    if (SaveManager::instance().contains(path)) {
      std::cerr << "Legacy SaveManager data exists for " << path
                << " in saves/saves.db. It is not automatically loaded by "
                   "RetroArch or overwritten by this launch; RetroArch uses "
                   "separate saves. Old Game Boy and Genesis save states are "
                   "core-specific.\n";
    }
    if (!RetroAchievementsLauncher(system).launch(path))
      return;
    const pid_t pid = lastLaunchedGamePid();
    int result;
    do {
      result = waitpid(pid, nullptr, 0);
    } while (result < 0 && errno == EINTR);
    if (result < 0)
      std::cerr << "Could not wait for RetroArch to exit.\n";
  } catch (const std::exception &error) {
    const char *label = system == SystemType::GameBoy        ? "Game Boy"
                        : system == SystemType::GameBoyColor ? "Game Boy Color"
                        : system == SystemType::GBA          ? "GBA"
                                                             : "Genesis";
    std::cerr << label << " error: " << error.what() << "\n";
  }
}

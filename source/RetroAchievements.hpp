#pragma once

#include "GameEntry.hpp"
#include <atomic>
#include <string>
#include <vector>

struct RetroAchievementProgress {
  SystemType system;
  std::string romPath;
  int percent;
};

struct RetroAchievementResult {
  std::vector<RetroAchievementProgress> games;
  std::string error;
};

bool isRetroAchievementSystem(SystemType system);
RetroAchievementResult
fetchRetroAchievementProgress(const std::vector<GameEntry> &games,
                              const std::atomic<bool> *cancel);

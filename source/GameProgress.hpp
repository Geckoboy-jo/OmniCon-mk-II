#pragma once

#include "GameEntry.hpp"
#include <map>
#include <string>

enum class GameProgress { Unmarked, InProgress, Complete };

class GameProgressStore {
public:
  bool load(const std::string &path, std::string &error);
  GameProgress get(const GameEntry &game) const;
  bool set(const GameEntry &game, GameProgress progress, std::string &error);

private:
  std::string path_;
  std::map<std::string, GameProgress> entries_;
  bool ready_ = false;
};

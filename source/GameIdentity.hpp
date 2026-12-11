#pragma once

#include "GameEntry.hpp"
#include <filesystem>
#include <string>
#include <vector>

inline std::vector<std::string> gameIdentityKeys(const GameEntry &game) {
  const std::string prefix =
      std::to_string(static_cast<int>(game.system)) + ":";
  std::vector<std::string> keys;
  if (!game.downloadUrl.empty())
    keys.push_back(prefix + "url:" + game.downloadUrl);
  if (!game.romPath.empty())
    keys.push_back(
        prefix + "path:" +
        std::filesystem::path(game.romPath).lexically_normal().string());
  return keys;
}

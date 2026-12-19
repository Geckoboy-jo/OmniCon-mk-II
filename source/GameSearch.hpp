#pragma once

#include "GameEntry.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>

class GameSearchMatcher {
public:
  explicit GameSearchMatcher(std::string query)
      : query_(lower(std::move(query))) {}

  bool matches(const GameEntry &game, const std::string &sourceName) const {
    return query_.empty() || contains(game.displayName) ||
           contains(game.catalogName) || contains(sourceName) ||
           contains(game.romPath) || contains(game.downloadUrl) ||
           contains(game.storeUrl);
  }

private:
  std::string query_;

  static std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) {
                     return static_cast<char>(std::tolower(ch));
                   });
    return value;
  }

  bool contains(const std::string &value) const {
    return lower(value).find(query_) != std::string::npos;
  }
};

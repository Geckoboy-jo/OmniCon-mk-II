#pragma once

#include "GameIdentity.hpp"

#include <cctype>
#include <map>
#include <set>
#include <string>
#include <vector>

inline std::string gameTitleGroupKey(const std::string &title) {
  std::string key;
  bool space = false;
  for (unsigned char ch : title) {
    if (std::isspace(ch)) {
      space = !key.empty();
    } else {
      if (space)
        key += ' ';
      key += static_cast<char>(std::tolower(ch));
      space = false;
    }
  }
  return key;
}

struct GameSourceGroup {
  GameEntry *tile;
  std::vector<GameEntry *> sources;
};

template <typename IsGame>
std::vector<GameSourceGroup>
groupGameSources(const std::vector<GameEntry *> &entries, IsGame isGame) {
  std::vector<GameSourceGroup> groups;
  std::map<std::string, size_t> titles;
  std::vector<std::set<std::string>> identities;
  for (auto *game : entries) {
    const std::string key = gameTitleGroupKey(game->displayName);
    if (!isGame(*game) || key.empty()) {
      groups.push_back({game, {game}});
      identities.emplace_back();
      continue;
    }
    const auto inserted = titles.emplace(key, groups.size());
    if (inserted.second) {
      groups.push_back({game, {}});
      identities.emplace_back();
    }
    const size_t index = inserted.first->second;
    const auto keys = gameIdentityKeys(*game);
    bool duplicate = false;
    for (const auto &identity : keys)
      duplicate = duplicate || identities[index].count(identity) != 0;
    identities[index].insert(keys.begin(), keys.end());
    if (!duplicate)
      groups[index].sources.push_back(game);
  }
  return groups;
}

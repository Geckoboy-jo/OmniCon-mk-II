#pragma once

#include "GameEntry.hpp"
#include <set>
#include <string>
#include <vector>

class GameCollections {
public:
  bool load(const std::string &path, std::string &error);
  std::vector<std::string> names() const;
  bool contains(const std::string &name, const GameEntry &game) const;
  bool create(const std::string &name, std::string &error);
  bool remove(const std::string &name, std::string &error);
  bool toggle(const std::string &name, const GameEntry &game,
              std::string &error);
  bool reconcile(const GameEntry &before, const GameEntry &after,
                 std::string &error);
  bool refreshAliases(const std::vector<GameEntry> &games, std::string &error);

private:
  struct Collection {
    std::string name;
    std::vector<std::set<std::string>> games;
  };
  bool save(const std::vector<Collection> &collections, std::string &error);
  std::string path_;
  bool ready_ = false;
  std::vector<Collection> collections_;
};

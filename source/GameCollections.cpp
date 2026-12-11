#include "GameCollections.hpp"
#include "GameIdentity.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <unistd.h>

namespace fs = std::filesystem;

namespace {
bool matches(const std::set<std::string> &ids,
             const std::vector<std::string> &keys) {
  return std::any_of(keys.begin(), keys.end(), [&](const std::string &key) {
    return ids.count(key) != 0;
  });
}
} // namespace

bool GameCollections::load(const std::string &path, std::string &error) {
  path_ = path;
  collections_.clear();
  ready_ = false;
  error.clear();
  std::error_code ec;
  const bool exists = fs::exists(path, ec);
  if (ec) {
    error = "Cannot inspect collections file: " + ec.message();
    return false;
  }
  if (!exists) {
    ready_ = true;
    return true;
  }
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    error = "Cannot open collections file: " + path;
    return false;
  }
  std::string magic;
  std::size_t count = 0;
  std::vector<Collection> loaded;
  if (!(in >> magic >> count) || magic != "OMNICON_COLLECTIONS_1" ||
      count > 10000) {
    error = "Invalid collections file: " + path;
    return false;
  }
  for (std::size_t i = 0; i < count; ++i) {
    Collection collection;
    std::size_t gameCount = 0;
    if (!(in >> std::quoted(collection.name) >> gameCount) ||
        collection.name.empty() || gameCount > 1000000 ||
        std::any_of(loaded.begin(), loaded.end(), [&](const Collection &c) {
          return c.name == collection.name;
        })) {
      error = "Invalid collections file: " + path;
      return false;
    }
    for (std::size_t j = 0; j < gameCount; ++j) {
      std::size_t idCount = 0;
      if (!(in >> idCount) || idCount == 0 || idCount > 1000) {
        error = "Invalid collections file: " + path;
        return false;
      }
      std::set<std::string> ids;
      for (std::size_t k = 0; k < idCount; ++k) {
        std::string id;
        if (!(in >> std::quoted(id)) || id.empty()) {
          error = "Invalid collections file: " + path;
          return false;
        }
        ids.insert(id);
      }
      collection.games.push_back(std::move(ids));
    }
    loaded.push_back(std::move(collection));
  }
  in >> std::ws;
  if (in.bad() || in.peek() != std::char_traits<char>::eof()) {
    error = "Invalid collections file: " + path;
    return false;
  }
  collections_ = std::move(loaded);
  ready_ = true;
  return true;
}

std::vector<std::string> GameCollections::names() const {
  std::vector<std::string> result;
  for (const auto &collection : collections_)
    result.push_back(collection.name);
  return result;
}

bool GameCollections::contains(const std::string &name,
                               const GameEntry &game) const {
  const auto keys = gameIdentityKeys(game);
  for (const auto &collection : collections_)
    if (collection.name == name)
      return std::any_of(collection.games.begin(), collection.games.end(),
                         [&](const auto &ids) { return matches(ids, keys); });
  return false;
}

bool GameCollections::save(const std::vector<Collection> &collections,
                           std::string &error) {
  if (!ready_) {
    error = "Collections file is not available";
    return false;
  }
  if (collections.size() > 10000 ||
      std::any_of(collections.begin(), collections.end(),
                  [](const Collection &collection) {
                    return collection.games.size() > 1000000 ||
                           std::any_of(collection.games.begin(),
                                       collection.games.end(),
                                       [](const auto &ids) {
                                         return ids.size() > 1000;
                                       });
                  })) {
    error = "Collections file size limit exceeded";
    return false;
  }
  std::error_code ec;
  const fs::path target(path_);
  if (target.has_parent_path())
    fs::create_directories(target.parent_path(), ec);
  if (ec) {
    error = "Cannot create collections directory: " + ec.message();
    return false;
  }
  const std::string temp = path_ + ".tmp." + std::to_string(getpid());
  std::ofstream out(temp, std::ios::binary | std::ios::trunc);
  if (!out) {
    error = "Cannot write collections file: " + temp;
    return false;
  }
  out << "OMNICON_COLLECTIONS_1 " << collections.size() << '\n';
  for (const auto &collection : collections) {
    out << std::quoted(collection.name) << ' ' << collection.games.size()
        << '\n';
    for (const auto &game : collection.games) {
      out << game.size();
      for (const auto &id : game)
        out << ' ' << std::quoted(id);
      out << '\n';
    }
  }
  out.close();
  if (!out) {
    error = "Cannot write collections file: " + temp;
    fs::remove(temp, ec);
    return false;
  }
  fs::rename(temp, path_, ec);
  if (ec) {
    error = "Cannot replace collections file: " + ec.message();
    std::error_code removeError;
    fs::remove(temp, removeError);
    return false;
  }
  collections_ = collections;
  error.clear();
  return true;
}

bool GameCollections::create(const std::string &name, std::string &error) {
  if (name.empty() || name.size() > 128 ||
      name.find_first_not_of(" \t\r\n") == std::string::npos) {
    error = "Enter a collection name (up to 128 bytes)";
    return false;
  }
  auto updated = collections_;
  if (std::any_of(updated.begin(), updated.end(),
                  [&](const Collection &c) { return c.name == name; })) {
    error = "Collection already exists";
    return false;
  }
  updated.push_back({name, {}});
  return save(updated, error);
}

bool GameCollections::remove(const std::string &name, std::string &error) {
  auto updated = collections_;
  const auto it =
      std::find_if(updated.begin(), updated.end(),
                   [&](const Collection &c) { return c.name == name; });
  if (it == updated.end()) {
    error = "Collection not found";
    return false;
  }
  updated.erase(it);
  return save(updated, error);
}

bool GameCollections::toggle(const std::string &name, const GameEntry &game,
                             std::string &error) {
  auto updated = collections_;
  const auto it =
      std::find_if(updated.begin(), updated.end(),
                   [&](const Collection &c) { return c.name == name; });
  if (it == updated.end()) {
    error = "Collection not found";
    return false;
  }
  const auto keys = gameIdentityKeys(game);
  if (keys.empty()) {
    error = "Game has no persistent identifier";
    return false;
  }
  auto &games = it->games;
  const auto gameIt =
      std::find_if(games.begin(), games.end(),
                   [&](const auto &ids) { return matches(ids, keys); });
  if (gameIt != games.end())
    games.erase(gameIt);
  else
    games.emplace_back(keys.begin(), keys.end());
  return save(updated, error);
}

bool GameCollections::reconcile(const GameEntry &before, const GameEntry &after,
                                std::string &error) {
  auto updated = collections_;
  const auto oldKeys = gameIdentityKeys(before);
  const auto newKeys = gameIdentityKeys(after);
  bool changed = false;
  for (auto &collection : updated)
    for (auto &ids : collection.games)
      if (matches(ids, oldKeys))
        for (const auto &id : newKeys)
          changed = ids.insert(id).second || changed;
  if (!changed) {
    error.clear();
    return true;
  }
  return save(updated, error);
}

bool GameCollections::refreshAliases(const std::vector<GameEntry> &games,
                                     std::string &error) {
  auto updated = collections_;
  bool changed = false;
  for (const auto &game : games) {
    const auto keys = gameIdentityKeys(game);
    if (keys.size() < 2)
      continue;
    for (auto &collection : updated)
      for (auto &ids : collection.games)
        if (matches(ids, keys))
          for (const auto &id : keys)
            changed = ids.insert(id).second || changed;
  }
  if (!changed) {
    error.clear();
    return true;
  }
  return save(updated, error);
}

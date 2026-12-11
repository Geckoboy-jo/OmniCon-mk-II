#include "GameProgress.hpp"
#include "GameIdentity.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <unistd.h>

namespace fs = std::filesystem;

bool GameProgressStore::load(const std::string &path, std::string &error) {
  ready_ = false;
  entries_.clear();
  path_ = path;
  error.clear();
  std::error_code ec;
  const bool exists = fs::exists(path_, ec);
  if (ec) {
    error = "Cannot inspect progress file: " + ec.message();
    return false;
  }
  if (!exists) {
    ready_ = true;
    return true;
  }
  std::ifstream in(path_, std::ios::binary);
  if (!in) {
    error = "Cannot open progress file: " + path_;
    return false;
  }
  std::string id;
  int value;
  while (in >> std::ws && in.peek() != std::char_traits<char>::eof()) {
    if (!(in >> value >> std::quoted(id)) || id.empty() ||
        (value != 1 && value != 2)) {
      error = "Invalid progress file: " + path_;
      entries_.clear();
      return false;
    }
    entries_[id] = static_cast<GameProgress>(value);
  }
  if (in.bad()) {
    error = "Cannot read progress file: " + path_;
    entries_.clear();
    return false;
  }
  ready_ = true;
  return true;
}

GameProgress GameProgressStore::get(const GameEntry &game) const {
  for (const auto &id : gameIdentityKeys(game)) {
    const auto it = entries_.find(id);
    if (!id.empty() && it != entries_.end())
      return it->second;
  }
  return GameProgress::Unmarked;
}

bool GameProgressStore::set(const GameEntry &game, GameProgress progress,
                            std::string &error) {
  error.clear();
  if (!ready_) {
    error = "Progress file is not available";
    return false;
  }
  const auto keys = gameIdentityKeys(game);
  if (keys.empty()) {
    error = "Game has no persistent identifier";
    return false;
  }
  auto updated = entries_;
  for (const auto &id : keys) {
    if (progress == GameProgress::Unmarked)
      updated.erase(id);
    else
      updated[id] = progress;
  }
  std::error_code ec;
  const fs::path target(path_);
  if (target.has_parent_path())
    fs::create_directories(target.parent_path(), ec);
  if (ec) {
    error = "Cannot create progress directory: " + ec.message();
    return false;
  }
  const std::string temp = path_ + ".tmp." + std::to_string(getpid());
  std::ofstream out(temp, std::ios::binary | std::ios::trunc);
  if (!out) {
    error = "Cannot write progress file: " + temp;
    return false;
  }
  for (const auto &entry : updated)
    out << static_cast<int>(entry.second) << ' ' << std::quoted(entry.first)
        << '\n';
  out.close();
  if (!out) {
    error = "Cannot write progress file: " + temp;
    fs::remove(temp, ec);
    return false;
  }
  fs::rename(temp, path_, ec);
  if (ec) {
    error = "Cannot replace progress file: " + ec.message();
    std::error_code removeError;
    fs::remove(temp, removeError);
    return false;
  }
  entries_ = std::move(updated);
  return true;
}

#include "SaveManager.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <unistd.h>

namespace fs = std::filesystem;

SaveManager &SaveManager::instance() {
  static SaveManager mgr;
  return mgr;
}

bool SaveManager::init(const std::string &dbPath) {
  if (initialized_ && dbPath_ == dbPath)
    return true;
  if (dirty_ && !saveToDisk())
    return false;
  initialized_ = false;
  dbPath_ = dbPath;
  if (dbPath_.empty()) {
    std::cerr << "[SaveManager] Save DB path is empty.\n";
    return false;
  }
  std::error_code ec;
  const fs::path p = dbPath_;
  if (p.has_parent_path())
    fs::create_directories(p.parent_path(), ec);
  if (ec) {
    std::cerr << "[SaveManager] Cannot create save directory: " << ec.message()
              << "\n";
    return false;
  }
  if (!loadFromDisk())
    return false;
  initialized_ = true;
  dirty_ = false;
  return true;
}

SaveManager::~SaveManager() { flush(); }

bool SaveManager::get(const std::string &key,
                      std::vector<unsigned char> &out) const {
  if (!initialized_)
    return false;
  auto it = tree_.find(key);
  if (it == tree_.end())
    return false;
  out = it->second;
  return true;
}

bool SaveManager::put(const std::string &key,
                      const std::vector<unsigned char> &data) {
  if (!initialized_ || key.empty() || data.empty() ||
      key.size() > std::numeric_limits<uint32_t>::max()) {
    std::cerr << "[SaveManager] Cannot store an empty save or use an "
                 "unavailable save DB.\n";
    return false;
  }
  tree_[key] = data;
  dirty_ = true;
  return saveToDisk();
}

void SaveManager::flush() {
  if (dirty_)
    saveToDisk();
}

bool SaveManager::erase(const std::string &key) {
  if (!initialized_ || tree_.erase(key) == 0)
    return false;
  dirty_ = true;
  return saveToDisk();
}

// Simple on-disk format: [MAGIC(4)] [version(1)] [count(u64)] then repeated
// entries: [keylen(u32)] [key bytes] [vallen(u64)] [val bytes]
bool SaveManager::loadFromDisk() {
  tree_.clear();
  std::error_code ec;
  const bool exists = fs::exists(dbPath_, ec);
  if (ec) {
    std::cerr << "[SaveManager] Cannot inspect save DB: " << ec.message()
              << "\n";
    return false;
  }
  if (!exists)
    return true;
  const auto fileSize = fs::file_size(dbPath_, ec);
  if (ec) {
    std::cerr << "[SaveManager] Cannot inspect save DB size: " << ec.message()
              << "\n";
    return false;
  }
  std::ifstream in(dbPath_, std::ios::binary);
  auto invalid = [&]() {
    std::cerr << "[SaveManager] Cannot read save DB (invalid or truncated): "
              << dbPath_ << ". Existing file will not be overwritten.\n";
    return false;
  };
  if (!in || fileSize < 13)
    return invalid();
  char magic[4];
  in.read(magic, 4);
  if (!in || magic[0] != 'S' || magic[1] != 'A' || magic[2] != 'V' ||
      magic[3] != 'M')
    return invalid();
  uint8_t ver = 0;
  in.read(reinterpret_cast<char *>(&ver), 1);
  uint64_t count = 0;
  in.read(reinterpret_cast<char *>(&count), sizeof(count));
  if (!in || ver != 1 || count > (fileSize - 13) / 12)
    return invalid();
  uintmax_t remaining = fileSize - 13;
  std::map<std::string, std::vector<unsigned char>> loaded;
  for (uint64_t i = 0; i < count; ++i) {
    if (remaining < sizeof(uint32_t))
      return invalid();
    uint32_t klen = 0;
    in.read(reinterpret_cast<char *>(&klen), sizeof(klen));
    remaining -= sizeof(klen);
    if (!in || klen == 0 || klen > remaining ||
        remaining - klen < sizeof(uint64_t))
      return invalid();
    std::string key(klen, '\0');
    in.read(key.data(), klen);
    remaining -= klen;
    uint64_t vlen = 0;
    in.read(reinterpret_cast<char *>(&vlen), sizeof(vlen));
    remaining -= sizeof(vlen);
    if (!in || vlen > remaining ||
        vlen > static_cast<uint64_t>(
                   std::numeric_limits<std::streamsize>::max()) ||
        vlen > std::numeric_limits<size_t>::max())
      return invalid();
    std::vector<unsigned char> val(static_cast<size_t>(vlen));
    if (vlen > 0)
      in.read(reinterpret_cast<char *>(val.data()),
              static_cast<std::streamsize>(vlen));
    if (!in || !loaded.emplace(std::move(key), std::move(val)).second)
      return invalid();
    remaining -= vlen;
  }
  if (remaining != 0)
    return invalid();
  tree_ = std::move(loaded);
  return true;
}

bool SaveManager::saveToDisk() {
  if (!initialized_ || !dirty_)
    return initialized_;
  const std::string temp = dbPath_ + ".tmp." + std::to_string(getpid());
  std::ofstream out(temp, std::ios::binary | std::ios::trunc);
  if (!out) {
    std::cerr << "[SaveManager] Unable to write save DB: " << temp << "\n";
    return false;
  }
  out.write("SAVM", 4);
  uint8_t ver = 1;
  out.write(reinterpret_cast<const char *>(&ver), 1);
  uint64_t count = tree_.size();
  out.write(reinterpret_cast<const char *>(&count), sizeof(count));
  for (const auto &[k, v] : tree_) {
    uint32_t klen = static_cast<uint32_t>(k.size());
    out.write(reinterpret_cast<const char *>(&klen), sizeof(klen));
    out.write(k.data(), klen);
    uint64_t vlen = static_cast<uint64_t>(v.size());
    out.write(reinterpret_cast<const char *>(&vlen), sizeof(vlen));
    if (vlen)
      out.write(reinterpret_cast<const char *>(v.data()), vlen);
  }
  out.close();
  std::error_code ec;
  if (!out) {
    std::cerr << "[SaveManager] Failed to write save DB: " << temp << "\n";
    fs::remove(temp, ec);
    return false;
  }
  fs::rename(temp, dbPath_, ec);
  if (ec) {
    std::cerr << "[SaveManager] Failed to replace save DB: " << ec.message()
              << "\n";
    std::error_code cleanupError;
    fs::remove(temp, cleanupError);
    return false;
  }
  dirty_ = false;
  return true;
}

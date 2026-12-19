#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <vector>

namespace switch2 {
namespace fs = std::filesystem;

inline constexpr const char *kManagedPrefix = "_omnicon_switch2_";
inline constexpr const char *kManagedMarker = ".omnicon-switch2";

inline std::string lower(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char ch) { return std::tolower(ch); });
  return value;
}

inline bool isLaunchable(const fs::path &path) {
  const std::string name = lower(path.filename().string());
  const std::string ext = lower(path.extension().string());
  return name == "main" || name == ".main" || ext == ".main" || ext == ".nsp" ||
         ext == ".xci" || ext == ".nsz" || ext == ".xcz";
}

inline bool resolveGame(const fs::path &directory, fs::path &target,
                        std::string &error) {
  target.clear();
  error.clear();
  std::error_code ec;
  std::vector<fs::path> candidates;
  for (fs::recursive_directory_iterator it(directory, ec), end;
       !ec && it != end; it.increment(ec)) {
    if (!isLaunchable(it->path()))
      continue;
    const auto status = it->symlink_status(ec);
    if (ec)
      break;
    if (!fs::is_regular_file(status))
      continue;
    candidates.push_back(it->path());
  }
  if (ec) {
    error = "Cannot inspect Switch 2 game folder: " + ec.message();
    target.clear();
    return false;
  }
  if (candidates.empty()) {
    error = "No Switch 2 game executable or package found in archive.";
    return false;
  }
  if (candidates.size() == 1) {
    target = candidates.front();
    return true;
  }

  fs::path base;
  fs::path bundle;
  for (const auto &candidate : candidates) {
    const fs::path exefs = candidate.parent_path();
    const fs::path baseDir = exefs.parent_path();
    const std::string name = lower(candidate.filename().string());
    if (lower(exefs.filename().string()) != "exefs" ||
        lower(baseDir.filename().string()) != "base" ||
        (name != "main" && name != ".main" &&
         lower(candidate.extension().string()) != ".main"))
      continue;
    if (!base.empty()) {
      base.clear();
      break;
    }
    base = candidate;
    bundle = baseDir.parent_path();
  }
  if (!base.empty()) {
    bool othersAreAddons = true;
    for (const auto &candidate : candidates) {
      if (candidate == base)
        continue;
      const fs::path relative = candidate.lexically_relative(bundle);
      if (relative.empty() || (lower(relative.begin()->string()) != "updates" &&
                               lower(relative.begin()->string()) != "dlc")) {
        othersAreAddons = false;
        break;
      }
    }
    if (othersAreAddons) {
      target = base;
      return true;
    }
  }
  error = "Multiple Switch 2 launchable files found; provide an archive "
          "containing one game.";
  return false;
}

inline fs::path managedRoot(const fs::path &romsDir, const fs::path &content) {
  std::error_code ec;
  const fs::path base = fs::canonical(romsDir / "switch2", ec);
  if (ec)
    return {};
  const fs::path file = fs::canonical(content, ec);
  if (ec)
    return {};
  const fs::path relative = file.lexically_relative(base);
  if (relative.empty() || *relative.begin() == "..")
    return {};
  const fs::path root = base / *relative.begin();
  if (root.filename().string().rfind(kManagedPrefix, 0) != 0 ||
      fs::is_symlink(fs::symlink_status(root, ec)) || ec ||
      !fs::is_regular_file(fs::symlink_status(root / kManagedMarker, ec)) || ec)
    return {};
  return root;
}
} // namespace switch2

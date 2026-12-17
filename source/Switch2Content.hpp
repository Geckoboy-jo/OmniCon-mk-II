#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>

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
  return name == "main" || name == ".main" || ext == ".main" ||
         ext == ".nsp" || ext == ".xci" || ext == ".nsz" || ext == ".xcz";
}

inline bool resolveGame(const fs::path &directory, fs::path &target,
                        std::string &error) {
  target.clear();
  error.clear();
  std::error_code ec;
  for (fs::recursive_directory_iterator it(directory, ec), end; !ec && it != end;
       it.increment(ec)) {
    const auto status = it->symlink_status(ec);
    if (ec)
      break;
    if (!fs::is_regular_file(status) || !isLaunchable(it->path()))
      continue;
    if (!target.empty()) {
      target.clear();
      error = "Multiple Switch 2 launchable files found; provide an archive "
              "containing one game.";
      return false;
    }
    target = it->path();
  }
  if (ec) {
    error = "Cannot inspect Switch 2 game folder: " + ec.message();
    target.clear();
    return false;
  }
  if (target.empty()) {
    error = "No Switch 2 game executable or package found in archive.";
    return false;
  }
  return true;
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

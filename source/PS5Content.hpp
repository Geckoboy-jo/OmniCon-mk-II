#pragma once

#include "PS4Content.hpp"

namespace ps5 {
namespace fs = std::filesystem;

inline constexpr const char *kManagedPrefix = "_omnicon_ps5_";
inline constexpr const char *kManagedMarker = ".omnicon-ps5";

inline bool isContainer(const fs::path &path) {
  const std::string ext = ps4::lower(path.extension().string());
  return ext == ".pkg" || ext == ".zar" || ext == ".exfat";
}

inline bool resolveGame(const fs::path &path, fs::path &target,
                        std::string &error) {
  target.clear();
  error.clear();
  std::error_code ec;
  if (fs::is_regular_file(path, ec)) {
    if (ps4::lower(path.filename().string()) == "eboot.bin" ||
        isContainer(path)) {
      target = path;
      return true;
    }
    error = "Unsupported PS5 content; use a game folder, eboot.bin, "
            "FPKG, EXFAT image, or ZAR archive.";
    return false;
  }
  if (ec || !fs::is_directory(path, ec)) {
    error = "Cannot access PS5 game: " + path.string();
    if (ec)
      error += " (" + ec.message() + ")";
    return false;
  }
  if (ps4::isAddonDirectory(path)) {
    error = "PS5 updates, add-ons and mods are not standalone games.";
    return false;
  }
  fs::path boot, container;
  bool multipleContainers = false;
  fs::recursive_directory_iterator it(path, ec), end;
  for (; !ec && it != end; it.increment(ec)) {
    if (it->is_directory(ec) && ps4::isAddonDirectory(it->path())) {
      it.disable_recursion_pending();
      continue;
    }
    if (ec)
      break;
    const auto status = it->symlink_status(ec);
    if (ec)
      break;
    if (!fs::is_regular_file(status))
      continue;
    if (ps4::lower(it->path().filename().string()) == "eboot.bin") {
      if (!boot.empty()) {
        error = "Multiple PS5 games found; select a specific game folder.";
        return false;
      }
      boot = it->path();
    } else if (isContainer(it->path())) {
      if (!container.empty())
        multipleContainers = true;
      else
        container = it->path();
    }
  }
  if (ec) {
    error = "Cannot inspect PS5 game folder: " + ec.message();
    return false;
  }
  if (!boot.empty())
    target = boot;
  else if (!multipleContainers && !container.empty())
    target = container;
  else {
    error = multipleContainers ? "Multiple PS5 packages found; select one."
                               : "No PS5 game or package found in the folder.";
    return false;
  }
  return true;
}

inline fs::path managedRoot(const fs::path &romsDir, const fs::path &content) {
  std::error_code ec;
  const fs::path base = fs::canonical(romsDir / "ps5", ec);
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
} // namespace ps5

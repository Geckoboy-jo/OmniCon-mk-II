#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>

namespace ps4 {
namespace fs = std::filesystem;

inline constexpr const char *kManagedPrefix = "_omnicon_ps4_";
inline constexpr const char *kManagedMarker = ".omnicon-ps4";

inline std::string lower(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char ch) { return std::tolower(ch); });
  return value;
}

inline bool isAddonDirectory(const fs::path &path) {
  const std::string name = lower(path.filename().string());
  for (const std::string suffix : {"-patch", "-dlc", "-mods"})
    if (name.size() >= suffix.size() &&
        name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
      return true;
  return false;
}

inline bool findContainer(const fs::path &path, fs::path &target,
                          std::string &error) {
  target.clear();
  std::error_code ec;
  fs::recursive_directory_iterator it(path, ec), end;
  for (; !ec && it != end; it.increment(ec)) {
    if (it->is_directory(ec) && isAddonDirectory(it->path())) {
      it.disable_recursion_pending();
      continue;
    }
    if (ec)
      break;
    const auto status = it->symlink_status(ec);
    if (ec)
      break;
    const std::string ext = lower(it->path().extension().string());
    if (!fs::is_regular_file(status) || (ext != ".pkg" && ext != ".zar"))
      continue;
    if (!target.empty()) {
      target.clear();
      error = "Multiple PS4 packages found; select a specific package.";
      return false;
    }
    target = it->path();
  }
  if (ec) {
    target.clear();
    error = "Cannot inspect PS4 game folder: " + ec.message();
    return false;
  }
  if (target.empty()) {
    error = "No PS4 game or package found in the folder.";
    return false;
  }
  error.clear();
  return true;
}

inline bool resolveGame(const fs::path &path, fs::path &target,
                        std::string &error) {
  target.clear();
  error.clear();
  std::error_code ec;
  if (fs::is_regular_file(path, ec)) {
    const std::string ext = lower(path.extension().string());
    if (ext == ".pkg") {
      error = "PS4 PKG packages must be installed or extracted with a "
              "compatible tool before launching; they are not bootable ROMs.";
      return false;
    }
    if (ext == ".iso") {
      error = "PS4 disc images cannot be launched directly; use a decrypted "
              "game dump containing eboot.bin.";
      return false;
    }
    if (lower(path.filename().string()) == "eboot.bin" || ext == ".elf" ||
        ext == ".zar") {
      target = path;
      return true;
    }
    error = "Unsupported PS4 content; use a game folder, eboot.bin, ELF, "
            "or a shadPS4 ZAR archive.";
    return false;
  }
  if (ec || !fs::is_directory(path, ec)) {
    error = "Cannot access PS4 game: " + path.string();
    if (ec)
      error += " (" + ec.message() + ")";
    return false;
  }
  if (isAddonDirectory(path)) {
    error = "PS4 updates, add-ons and mods are not standalone games.";
    return false;
  }
  fs::recursive_directory_iterator it(path, ec), end;
  for (; !ec && it != end; it.increment(ec)) {
    if (it->is_directory(ec) && isAddonDirectory(it->path())) {
      it.disable_recursion_pending();
      continue;
    }
    if (ec)
      break;
    const auto status = it->symlink_status(ec);
    if (ec)
      break;
    if (!fs::is_regular_file(status) ||
        lower(it->path().filename().string()) != "eboot.bin")
      continue;
    if (!target.empty()) {
      target.clear();
      error = "Multiple PS4 games found; select a specific game folder.";
      return false;
    }
    target = it->path();
  }
  if (ec) {
    target.clear();
    error = "Cannot inspect PS4 game folder: " + ec.message();
    return false;
  }
  if (target.empty()) {
    if (!findContainer(path, target, error))
      return false;
    const fs::path container = target;
    return resolveGame(container, target, error);
  }
  return true;
}

inline fs::path managedRoot(const fs::path &romsDir, const fs::path &content) {
  std::error_code ec;
  const fs::path base = fs::canonical(romsDir / "ps4", ec);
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
} // namespace ps4

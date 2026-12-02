#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <string>
#include <vector>

namespace disc {
namespace fs = std::filesystem;

inline constexpr const char *kDirectoryPrefix = "_omnicon_disc_";
inline constexpr const char *kMarker = ".omnicon-disc";

inline bool cueFiles(const fs::path &cue, std::vector<fs::path> &files,
                     std::string &error) {
  std::error_code ec;
  const auto size = fs::file_size(cue, ec);
  if (ec || size == 0 || size > 1024 * 1024) {
    error = "CUE descriptor is missing, empty, or too large.";
    return false;
  }
  std::ifstream input(cue, std::ios::binary);
  if (!input) {
    error = "Could not read CUE descriptor.";
    return false;
  }
  static const std::regex fileLine(
      R"cue(^\s*FILE\s+(?:"([^"]+)"|(\S+))\s+\S+\s*$)cue",
      std::regex::icase);
  static const std::regex filePrefix(R"(^\s*FILE(?:\s|$))",
                                     std::regex::icase);
  std::string line;
  while (std::getline(input, line)) {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    std::smatch match;
    if (!std::regex_search(line, filePrefix))
      continue;
    if (!std::regex_match(line, match, fileLine)) {
      error = "CUE contains an invalid FILE directive.";
      return false;
    }
    std::string name = match[1].matched ? match[1].str() : match[2].str();
    if (name.empty() || name.find(':') != std::string::npos ||
        name.find('\\') != std::string::npos ||
        std::any_of(name.begin(), name.end(), [](unsigned char ch) {
          return ch < 32 || ch == 127;
        })) {
      error = "CUE contains an unsafe track path.";
      return false;
    }
    fs::path path(name);
    if (path.is_absolute() || path.has_root_name()) {
      error = "CUE contains an absolute track path.";
      return false;
    }
    for (const auto &part : path) {
      if (part == ".." || part == ".") {
        error = "CUE contains an unsafe track path.";
        return false;
      }
    }
    path = path.lexically_normal();
    if (std::find(files.begin(), files.end(), path) == files.end())
      files.push_back(path);
    if (files.size() > 99) {
      error = "CUE references too many track files.";
      return false;
    }
  }
  if (input.bad() || files.empty()) {
    error = "CUE has no readable track references.";
    return false;
  }
  return true;
}

inline bool completeCue(const fs::path &cue, std::string &error) {
  std::vector<fs::path> files;
  if (!cueFiles(cue, files, error))
    return false;
  for (const auto &relative : files) {
    const fs::path path = cue.parent_path() / relative;
    std::error_code ec;
    if (!fs::is_regular_file(path, ec) || ec || fs::file_size(path, ec) == 0 ||
        ec) {
      error = "CUE track missing or empty: " + relative.string();
      return false;
    }
  }
  return true;
}

inline fs::path markedCue(const fs::path &dir) {
  std::error_code ec;
  if (dir.filename().string().rfind(kDirectoryPrefix, 0) != 0 ||
      fs::is_symlink(fs::symlink_status(dir, ec)) || ec ||
      !fs::is_regular_file(fs::symlink_status(dir / kMarker, ec)) || ec)
    return {};
  std::ifstream marker(dir / kMarker);
  std::string name;
  if (!std::getline(marker, name) || name.empty() || name.size() > 4096 ||
      name.find('\\') != std::string::npos || name.find(':') != std::string::npos)
    return {};
  const fs::path relative(name);
  if (relative.is_absolute() || relative.has_root_name())
    return {};
  for (const auto &part : relative)
    if (part == ".." || part == ".")
      return {};
  std::string extension = relative.extension().string();
  std::transform(extension.begin(), extension.end(), extension.begin(),
                 [](unsigned char ch) { return std::tolower(ch); });
  if (extension != ".cue")
    return {};
  return dir / relative;
}

inline fs::path managedRoot(const fs::path &romsDir, const fs::path &content) {
  std::error_code ec;
  const fs::path root = fs::canonical(romsDir, ec);
  if (ec)
    return {};
  const fs::path file = fs::canonical(content, ec);
  if (ec)
    return {};
  for (fs::path dir = file.parent_path(); !dir.empty() && dir != root;
       dir = dir.parent_path()) {
    const fs::path relative = dir.lexically_relative(root);
    if (relative.empty() || *relative.begin() == "..")
      return {};
    const fs::path marked = markedCue(dir);
    if (!marked.empty() && fs::canonical(marked, ec) == file && !ec)
      return dir;
    ec.clear();
  }
  return {};
}

inline fs::path managedCue(const fs::path &dir) {
  const fs::path cue = markedCue(dir);
  if (cue.empty())
    return {};
  std::string error;
  if (!completeCue(cue, error)) {
    std::cerr << "[Library] Incomplete disc " << cue << ": " << error << "\n";
    return {};
  }
  return cue;
}
} // namespace disc

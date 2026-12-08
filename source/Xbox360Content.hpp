#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace xbox360 {
namespace fs = std::filesystem;

struct Package {
  fs::path path;
  uint32_t type = 0;
  uint32_t titleId = 0;
};

struct XeniaSettings {
  std::string wslDistro;
  std::string contentRoot;
  std::string launcher;
};

inline bool xeniaSettings(XeniaSettings &settings, std::string &error) {
  settings = {};
  const char *home = std::getenv("HOME");
  if (home && *home) {
    const fs::path path = fs::path(home) / ".omnicon" / "xenia.conf";
    std::error_code ec;
    const bool exists = fs::exists(path, ec);
    if (ec) {
      error = "Could not inspect Xenia settings: " + ec.message();
      return false;
    }
    if (exists) {
      std::ifstream in(path);
      if (!in) {
        error = "Could not read Xenia settings: " + path.string();
        return false;
      }
      std::string line;
      while (std::getline(in, line)) {
        const auto start = line.find_first_not_of(" \t\r");
        if (start == std::string::npos || line[start] == '#')
          continue;
        const auto equals = line.find('=', start);
        if (equals == std::string::npos) {
          error = "Invalid Xenia settings line in " + path.string();
          return false;
        }
        auto trim = [](const std::string &value) {
          const auto first = value.find_first_not_of(" \t\r");
          return first == std::string::npos
                     ? std::string()
                     : value.substr(first, value.find_last_not_of(" \t\r") -
                                               first + 1);
        };
        const std::string key = trim(line.substr(start, equals - start));
        const std::string value = trim(line.substr(equals + 1));
        if (key == "wsl_distro")
          settings.wslDistro = value;
        else if (key == "content_root")
          settings.contentRoot = value;
        else if (key == "launcher")
          settings.launcher = value;
        else {
          error = "Unknown Xenia setting '" + key + "' in " + path.string();
          return false;
        }
      }
      if (in.bad()) {
        error = "Could not read Xenia settings: " + path.string();
        return false;
      }
    }
  }
  const char *distro = std::getenv("OMNICON_XENIA_WSL_DISTRO");
  const char *launcher = std::getenv("OMNICON_XBOX360_LAUNCHER");
  if (launcher && *launcher)
    settings.launcher = launcher;
  if (distro && *distro) {
    settings.wslDistro = distro;
    settings.launcher.clear();
  } else if (!settings.launcher.empty())
    settings.wslDistro.clear();
  const char *root = std::getenv("OMNICON_XENIA_CONTENT_ROOT");
  if (root && *root)
    settings.contentRoot = root;
  return true;
}

inline bool isNonXboxIso(const fs::path &path) {
  std::string ext = path.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  if (ext != ".iso" && ext != ".dcd")
    return false;
  std::ifstream in(path, std::ios::binary);
  if (!in)
    return false;
  auto matchesAt = [&](std::streamoff offset, const std::string &magic) {
    in.clear();
    in.seekg(offset);
    std::string bytes(magic.size(), '\0');
    return static_cast<bool>(in.read(&bytes[0], bytes.size())) && bytes == magic;
  };
  if (!matchesAt(0x8001, "CD001"))
    return false;
  // Xenia checks sector 32 at these possible game partition offsets.
  for (const std::streamoff offset : {0LL, 0xFB20LL, 0x20600LL, 0x2080000LL,
                                       0xFD90000LL})
    if (matchesAt(offset + 0x10000, "MICROSOFT*XBOX*MEDIA"))
      return false;
  return true;
}

inline bool readPackage(const fs::path &path, Package &package) {
  std::ifstream in(path, std::ios::binary);
  unsigned char header[0x364] = {};
  in.read(reinterpret_cast<char *>(header), sizeof(header));
  if (static_cast<size_t>(in.gcount()) != sizeof(header))
    return false;
  const std::string magic(reinterpret_cast<char *>(header), 4);
  if (magic != "LIVE" && magic != "PIRS" && magic != "CON ")
    return false;
  auto word = [&](size_t offset) {
    return (static_cast<uint32_t>(header[offset]) << 24) |
           (static_cast<uint32_t>(header[offset + 1]) << 16) |
           (static_cast<uint32_t>(header[offset + 2]) << 8) |
           static_cast<uint32_t>(header[offset + 3]);
  };
  package = {path, word(0x344), word(0x360)};
  return true;
}

inline bool findAddons(const fs::path &root, std::vector<Package> &packages,
                       std::string &error) {
  packages.clear();
  std::error_code ec;
  if (fs::is_regular_file(root, ec) && !ec && !fs::is_symlink(root, ec)) {
    Package package;
    if (readPackage(root, package) &&
        (package.type == 2 || package.type == 0xB0000) && package.titleId) {
      packages.push_back(std::move(package));
      return true;
    }
    error = "File is not a valid Xbox 360 add-on package: " + root.string();
    return false;
  }
  ec.clear();
  if (!fs::is_directory(root, ec) || ec) {
    error = "Add-on directory is missing: " + root.string();
    return false;
  }
  for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end;
       it.increment(ec)) {
    if (it->is_symlink(ec)) {
      error = "Add-on archive contains a symbolic link: " + it->path().string();
      return false;
    }
    if (!it->is_regular_file(ec))
      continue;
    Package package;
    if (readPackage(it->path(), package) &&
        (package.type == 2 || package.type == 0xB0000)) {
      if (!package.titleId) {
        error = "Add-on package has no title ID: " + it->path().string();
        return false;
      }
      packages.push_back(std::move(package));
    }
  }
  if (ec) {
    error = "Could not inspect add-on directory: " + ec.message();
    return false;
  }
  if (packages.empty()) {
    error = "No Xbox 360 add-on or title-update packages found.";
    return false;
  }
  return true;
}

inline std::string hexWord(uint32_t value) {
  std::ostringstream out;
  out << std::uppercase << std::hex << std::setw(8) << std::setfill('0')
      << value;
  return out.str();
}

inline bool findAddonsForGame(const fs::path &root, const fs::path &gamePath,
                              std::vector<Package> &packages,
                              std::string &error) {
  if (!findAddons(root, packages, error))
    return false;
  Package game;
  const fs::path titleDirectory = gamePath.parent_path().parent_path();
  if (!readPackage(gamePath, game) || !game.titleId ||
      gamePath.parent_path().filename() != "00007000" ||
      titleDirectory.filename() != hexWord(game.titleId))
    return true;

  for (auto &package : packages) {
    if (package.titleId != game.titleId)
      continue;
    const fs::path directory = titleDirectory / hexWord(package.type);
    std::error_code ec;
    const bool exists = fs::exists(directory, ec);
    if (ec) {
      error = "Could not inspect bundled Xbox 360 add-ons: " + ec.message();
      return false;
    }
    if (!exists)
      continue;
    std::vector<Package> candidates;
    for (fs::directory_iterator it(directory, ec), end; !ec && it != end;
         it.increment(ec)) {
      if (package.type == 2 &&
          it->path().filename() != package.path.filename())
        continue;
      if (it->is_symlink(ec) || !it->is_regular_file(ec))
        continue;
      Package candidate;
      if (readPackage(it->path(), candidate) &&
          candidate.type == package.type && candidate.titleId == game.titleId)
        candidates.push_back(std::move(candidate));
    }
    if (ec) {
      error = "Could not inspect bundled Xbox 360 add-ons: " + ec.message();
      return false;
    }
    if (candidates.size() > 1) {
      error = "Multiple bundled title updates found; keep only the update "
              "matching this game in " + directory.string() + ".";
      return false;
    }
    if (!candidates.empty())
      package = std::move(candidates.front());
  }
  return true;
}

inline fs::path contentRoot(std::string &error) {
  XeniaSettings settings;
  if (!xeniaSettings(settings, error))
    return {};
  if (!settings.contentRoot.empty())
    return fs::absolute(settings.contentRoot);
  if (!settings.wslDistro.empty()) {
    error = "Set OMNICON_XENIA_CONTENT_ROOT to a shared WSL content directory.";
    return {};
  }
  if (!settings.launcher.empty()) {
    error = "Set OMNICON_XENIA_CONTENT_ROOT for the custom Xbox 360 launcher.";
    return {};
  }
  const char *path = std::getenv("PATH");
  fs::path executable;
  for (const char *name : {"xenia_canary", "xenia"}) {
    std::istringstream paths(path ? path : "");
    std::string directory;
    while (std::getline(paths, directory, ':')) {
      if (directory.empty())
        continue;
      std::error_code ec;
      const fs::path candidate = fs::path(directory) / name;
      if (fs::is_regular_file(candidate, ec) && !ec) {
        executable = fs::canonical(candidate, ec);
        if (!ec)
          break;
      }
    }
    if (!executable.empty())
      break;
  }
  if (executable.empty()) {
    error = "Xenia was not found; install it before staging add-ons.";
    return {};
  }
  fs::path storage;
  if (fs::exists(executable.parent_path() / "portable.txt")) {
    storage = executable.parent_path();
  } else {
    const char *data = std::getenv("XDG_DATA_HOME");
    const char *home = std::getenv("HOME");
    if (data && *data)
      storage = fs::path(data) / "Xenia";
    else if (home && *home)
      storage = fs::path(home) / ".local" / "share" / "Xenia";
    else {
      error = "HOME is not set; set OMNICON_XENIA_CONTENT_ROOT.";
      return {};
    }
  }
  const std::regex setting(R"(^\s*(storage_root|content_root)\s*=)");
  const std::regex emptySetting(
      R"(^\s*(storage_root|content_root)\s*=\s*(""|'')\s*(#.*)?$)");
  for (const char *filename :
       {"xenia-canary.config.toml", "xenia.config.toml"}) {
    const fs::path config = storage / filename;
    std::error_code ec;
    if (!fs::exists(config, ec)) {
      if (ec) {
        error = "Could not inspect Xenia configuration: " + ec.message();
        return {};
      }
      continue;
    }
    std::ifstream in(config);
    if (!in) {
      error = "Could not read Xenia configuration: " + config.string();
      return {};
    }
    std::string line;
    while (std::getline(in, line)) {
      if (std::regex_search(line, setting) &&
          !std::regex_match(line, emptySetting)) {
        error = "Xenia has a custom storage path; set "
                "OMNICON_XENIA_CONTENT_ROOT to its content directory.";
        return {};
      }
    }
    if (in.bad()) {
      error = "Could not read Xenia configuration: " + config.string();
      return {};
    }
  }
  return fs::absolute(storage / "content");
}

inline bool verifyInstalledAddons(const fs::path &root,
                                  const fs::path &contentRoot,
                                  const fs::path &gamePath,
                                  std::string &error) {
  std::vector<Package> packages;
  if (!findAddonsForGame(root, gamePath, packages, error))
    return false;
  Package game;
  const bool haveGameId = readPackage(gamePath, game) && game.titleId != 0;
  for (const auto &package : packages) {
    if (haveGameId && package.titleId != game.titleId) {
      error = "Add-on title ID " + hexWord(package.titleId) +
              " does not match game title ID " + hexWord(game.titleId) + ".";
      return false;
    }
    if (package.path.filename().string().size() > 42) {
      error = "Add-on package filename exceeds Xenia's 42-byte limit: " +
              package.path.filename().string();
      return false;
    }
    const fs::path titleDirectory =
        contentRoot / "0000000000000000" / hexWord(package.titleId);
    const fs::path directory =
        titleDirectory / hexWord(package.type) / package.path.filename();
    const fs::path headerPath = titleDirectory / "Headers" /
                                hexWord(package.type) /
                                (package.path.filename().string() + ".header");
    std::error_code ec;
    const auto status = fs::symlink_status(directory, ec);
    if (ec && ec != std::errc::no_such_file_or_directory) {
      error = "Could not inspect Xenia content: " + ec.message();
      return false;
    }
    unsigned char header[0x14c] = {};
    std::ifstream in(headerPath, std::ios::binary);
    in.read(reinterpret_cast<char *>(header), sizeof(header));
    const auto word = [&](size_t offset) {
      return (static_cast<uint32_t>(header[offset]) << 24) |
             (static_cast<uint32_t>(header[offset + 1]) << 16) |
             (static_cast<uint32_t>(header[offset + 2]) << 8) |
             static_cast<uint32_t>(header[offset + 3]);
    };
    const std::string filename = package.path.filename().string();
    const std::string recordedName(
        reinterpret_cast<char *>(header + 0x108),
        std::find(header + 0x108, header + 0x132, 0) - (header + 0x108));
    if (status.type() != fs::file_type::directory ||
        static_cast<size_t>(in.gcount()) != sizeof(header) || word(0) != 1 ||
        word(4) != package.type || word(0x140) != package.titleId ||
        recordedName != filename) {
      error = "Install this package using Xenia's Install Content: " +
              package.path.string();
      return false;
    }
  }
  return true;
}

bool installAddons(const fs::path &root, const fs::path &contentRoot,
                   const fs::path &gamePath, std::string &error);
} // namespace xbox360

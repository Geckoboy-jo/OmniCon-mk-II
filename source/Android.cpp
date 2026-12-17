#include "Android.hpp"
#include "GameLibrary.hpp"
#include "ShellMessage.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <set>
#include <sys/wait.h>
#include <unistd.h>

namespace {
bool validPackage(const std::string &package) {
  static const std::regex pattern(R"([A-Za-z0-9_]+(\.[A-Za-z0-9_]+)+)");
  return std::regex_match(package, pattern);
}

bool isApkPath(const std::string &path) {
  std::string ext = std::filesystem::path(path).extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return ext == ".apk";
}

std::filesystem::path cachePath() {
  const char *home = std::getenv("HOME");
  const char *configured = std::getenv("OMNICON_ANDROID_AVD");
  const std::string avd = configured && *configured ? configured : "OmniCon";
  static const std::regex avdPattern(R"([A-Za-z0-9_.-]+)");
  if (!home || !*home || !std::regex_match(avd, avdPattern)) {
    std::cerr << "[Android] Cannot use app cache: invalid HOME or AVD name.\n";
    return {};
  }
  return std::filesystem::path(home) / ".cache/omnicon" /
         ("android-apps-" + avd + ".txt");
}

bool readCache(std::set<std::string> &packages) {
  const auto path = cachePath();
  if (path.empty())
    return false;
  std::ifstream input(path);
  if (!input)
    return false;
  std::string package;
  while (std::getline(input, package)) {
    if (!validPackage(package)) {
      std::cerr << "[Android] Invalid app cache entry in " << path << ".\n";
      return false;
    }
    packages.insert(package);
  }
  if (input.bad()) {
    std::cerr << "[Android] Could not read app cache " << path << ".\n";
    return false;
  }
  return true;
}

void writeCache(const std::set<std::string> &packages) {
  const auto path = cachePath();
  if (path.empty())
    return;
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (ec) {
    std::cerr << "[Android] Cannot create app cache directory: " << ec.message()
              << "\n";
    return;
  }
  std::string temp = path.string() + ".XXXXXX";
  std::vector<char> buffer(temp.begin(), temp.end());
  buffer.push_back('\0');
  int fd = mkstemp(buffer.data());
  if (fd < 0) {
    std::cerr << "[Android] Could not create app cache file.\n";
    return;
  }
  FILE *output = fdopen(fd, "w");
  bool ok = output != nullptr;
  if (output) {
    for (const auto &package : packages)
      if (std::fprintf(output, "%s\n", package.c_str()) < 0)
        ok = false;
    if (std::fclose(output) != 0)
      ok = false;
  } else {
    close(fd);
  }
  if (ok && std::rename(buffer.data(), path.c_str()) == 0)
    return;
  std::cerr << "[Android] Could not save app cache " << path << ".\n";
  if (unlink(buffer.data()) != 0)
    std::cerr << "[Android] Could not remove incomplete app cache.\n";
}
} // namespace

bool GameLibrary::scanAndroid() {
  FILE *pipe = popen("bash scripts/android_emulator.sh list", "r");
  if (!pipe) {
    std::cerr << "[Android] Could not start app discovery.\n";
    return false;
  }
  std::set<std::string> packages;
  char buffer[1024];
  while (fgets(buffer, sizeof(buffer), pipe)) {
    std::string package(buffer);
    while (!package.empty() &&
           (package.back() == '\n' || package.back() == '\r'))
      package.pop_back();
    if (!validPackage(package)) {
      std::cerr << "[Android] Invalid package in app list: " << package << "\n";
      pclose(pipe);
      return false;
    }
    packages.insert(package);
  }
  const int status = pclose(pipe);
  if (status == -1 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
    std::cerr << "[Android] App discovery failed; existing entries retained.\n";
    if (std::any_of(games_.begin(), games_.end(), [](const GameEntry &game) {
          return game.system == SystemType::Android && game.dbId == 0 &&
                 game.downloadUrl.empty() &&
                 AndroidConsoleLauncher::isAppId(game.romPath);
        }))
      return false;
    packages.clear();
    if (!readCache(packages))
      return false;
    std::cerr
        << "[Android] Showing cached app list until the AVD is available.\n";
  } else {
    writeCache(packages);
  }
  games_.erase(std::remove_if(games_.begin(), games_.end(),
                              [](const GameEntry &game) {
                                return game.system == SystemType::Android &&
                                       game.dbId == 0 &&
                                       game.downloadUrl.empty() &&
                                       AndroidConsoleLauncher::isAppId(
                                           game.romPath);
                              }),
               games_.end());
  for (const auto &package : packages) {
    if (std::any_of(games_.begin(), games_.end(), [&](const GameEntry &game) {
          return game.system == SystemType::Android && game.romPath == package;
        }))
      continue;
    GameEntry game;
    game.system = SystemType::Android;
    game.romPath = package;
    game.displayName = package;
    games_.push_back(std::move(game));
  }
  std::stable_sort(
      games_.begin(), games_.end(), [](const GameEntry &a, const GameEntry &b) {
        if (a.system != b.system)
          return static_cast<int>(a.system) < static_cast<int>(b.system);
        return a.displayName < b.displayName;
      });
  const bool live =
      status != -1 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
  std::cout << "[Android] " << (live ? "Found " : "Loaded ") << packages.size()
            << (live ? " installed" : " cached") << " app(s).\n";
  return live;
}

bool AndroidConsoleLauncher::isAppId(const std::string &contentPath) {
  return !isApkPath(contentPath) && validPackage(contentPath);
}

bool AndroidConsoleLauncher::launch(const std::string &contentPath) const {
  std::vector<std::string> args{"scripts/android_emulator.sh"};
  if (contentPath == kAndroidStoreId) {
    args.push_back("store");
  } else if (isAppId(contentPath)) {
    args.insert(args.end(), {"launch", contentPath});
  } else {
    std::error_code ec;
    if (!isApkPath(contentPath) ||
        !std::filesystem::is_regular_file(contentPath, ec)) {
      std::cerr << "[Android] Expected an APK file or package name: "
                << contentPath << "\n";
      postShellMessage("Android: APK not found or invalid package name.");
      return false;
    }
    const auto apk = std::filesystem::absolute(contentPath, ec);
    if (ec) {
      std::cerr << "[Android] Could not resolve APK path: " << ec.message()
                << "\n";
      postShellMessage("Android: could not resolve APK path.");
      return false;
    }
    args.insert(args.end(), {"apk", apk.string()});
  }
  if (!launchExternalApplication("bash", args)) {
    postShellMessage("Android: could not start launcher; see log.");
    return false;
  }
  return true;
}

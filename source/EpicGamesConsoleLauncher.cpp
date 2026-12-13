#include "EpicGames.hpp"
#include "ShellMessage.hpp"
#include "StoreCatalog.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>

namespace {

bool runningInWSL() {
  std::ifstream version("/proc/version");
  std::string line;
  if (!std::getline(version, line))
    return false;
  return line.find("Microsoft") != std::string::npos ||
         line.find("microsoft") != std::string::npos;
}

bool hasCommand(const std::string &command) {
  const std::string probe = "command -v " + command + " >/dev/null 2>&1";
  return std::system(probe.c_str()) == 0;
}

} // namespace

bool EpicGamesConsoleLauncher::launch(const std::string &contentPath) const {
  // contentPath is the Epic app name (from the Legendary/Heroic scan),
  // "<namespace>:<catalogItemId>:<appName>" (owned library), or
  // kEpicLauncherId to just open the launcher (the "+" tile).
  const bool openLauncher =
      (contentPath.empty() || contentPath == kEpicLauncherId);
  const size_t lastColon = contentPath.rfind(':');
  const std::string appName = lastColon == std::string::npos
                                  ? contentPath
                                  : contentPath.substr(lastColon + 1);
  std::string launcherId; // the launcher URI takes ':' percent-encoded
  for (char c : contentPath)
    launcherId += c == ':' ? std::string("%3A") : std::string(1, c);

  // Allow an override (e.g. a specific Heroic/Lutris invocation).
  if (const char *env = std::getenv("OMNICON_EPIC_LAUNCHER"); env && *env) {
    if (launchExternalApplication(env, {}))
      return true;
    std::cerr << "[Epic Games] OMNICON_EPIC_LAUNCHER failed: " << env << "\n";
  }

  bool started = false;
  if (runningInWSL()) {
    // The launcher lives on Windows; open it (or the game) via its protocol.
    // cmd.exe treats a bare '&' as a command separator, so escape it.
    const std::string uri = openLauncher ? "com.epicgames.launcher://"
                                         : "com.epicgames.launcher://apps/" +
                                               launcherId +
                                               "?action=launch^&silent=true";
    started = launchExternalApplication("cmd.exe", {"/c", "start", "", uri});
  }
  if (!started) {
    // Native Linux: no official build, so use a compatibility front-end.
    // Heroic Games Launcher is the most common; it understands the
    // heroic://launch/<appName> protocol for individual games.
    if (hasCommand("heroic")) {
      started = openLauncher
                    ? launchExternalApplication("heroic", {})
                    : launchExternalApplication(
                          "heroic", {"heroic://launch/" + appName});
    } else if (hasCommand("flatpak") &&
               std::system("flatpak info com.heroicgameslauncher.hgl "
                           ">/dev/null 2>&1") == 0) {
      started = openLauncher
                    ? launchExternalApplication(
                          "flatpak", {"run", "com.heroicgameslauncher.hgl"})
                    : launchExternalApplication(
                          "flatpak", {"run", "com.heroicgameslauncher.hgl",
                                      "heroic://launch/" + appName});
    } else if (!openLauncher && !store::legendaryCommand().empty()) {
      // Legendary only launches games it has installed.
      started = launchExternalApplication(store::legendaryCommand(),
                                          {"launch", appName});
    } else if (hasCommand("lutris")) {
      started = launchExternalApplication("lutris",
                                          {"lutris:rungame/epic-games-store"});
    }
  }

  if (!started) {
    std::cerr << "[Epic Games] Could not find a way to open the Epic Games "
                 "Launcher. Install Heroic (scripts/install_deps.sh) or set "
                 "OMNICON_EPIC_LAUNCHER.\n";
    postShellMessage("Epic Games: launcher not found");
  }
  return started;
}

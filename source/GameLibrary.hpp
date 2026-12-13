#pragma once

#include "GameEntry.hpp"
#include "SystemType.hpp"
#include <atomic>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

// Forward-declare so GameLibrary::loadFromDB can use it without a full include
// chain
struct OracleDBConfig;

class GameLibrary {
public:
  // Scan romsDir (flat root + per-system subdirs) for supported ROMs.
  void scan(const std::string &romsDir);

  // Load entries from the Oracle GAMES table (status != 'failed').
  // Appended after scan(); safe to call even if DB is unavailable.
  void loadFromDB(const OracleDBConfig &cfg);

  // Steam's history identifies the most recent account, not an active login.
  std::pair<std::string, std::string> recentSteamAccount() const;
  bool configureSteamAccount();
  bool hasSteamApiKey(const std::string &credFile) const;
  // The selected account's validated Steam Web API key, or "".
  std::string steamApiKey(const std::string &credFile) const;

  // Scan the local Steam installation for installed games and account
  // shortcuts.
  void scanSteam();

  // Scan Prism Launcher instances for Minecraft (each instance is a tile).
  void scanMinecraft();

  // Scan Legendary/Heroic for installed Epic Games titles.
  void scanEpicGames();

  // Refresh launchable user-installed apps from the configured Android AVD.
  bool scanAndroid();

  // Scan Steam-owned games via the Steam Web API.
  // Per-account API keys override the optional local default in credFile.
  bool scanSteamOwned(const std::string &credFile, const std::string &apiKey,
                      std::string &error);

  // Fill achievementPercent on Steam entries via the Steam Web API
  // (GetPlayerAchievements), using the same account as scanSteamOwned().
  // Results are cached in cacheFile so only stale entries hit the network.
  void fetchSteamAchievements(const std::string &cacheFile,
                              const std::atomic<bool> *cancel = nullptr);

  // Load the signed-in account's Xbox Cloud Gaming (xCloud) library as Xbox One
  // and Xbox Series X|S entries via scripts/xcloud_library.py. Does nothing
  // until the user has signed in with the 'xbox-login' command. Entries carry
  // the Microsoft Store product id in romPath; covers are cached in coversDir.
  void scanXboxCloud(const std::string &cacheFile, const std::string &coversDir,
                     bool forceRefresh = false);

  // Populate coverPath on each entry from cached files in coversBaseDir.
  void resolveCoverPaths(const std::string &coversBaseDir);
  // Looks up one game's cached cover on disk; used to load a page at a time.
  static void resolveCoverPath(GameEntry &game,
                               const std::string &coversBaseDir);

  const std::vector<GameEntry> &games() const { return games_; }
  std::vector<GameEntry> &games() { return games_; }

  std::vector<GameEntry> gamesForSystem(SystemType sys) const;

  // Network-fetch cover from ScreenScraper.fr (or Steam CDN for Steam entries)
  std::string fetchCoverArt(const GameEntry &game,
                            const std::string &coversBaseDir);

  // Download missing Steam cover images from the Steam CDN for all Steam
  // entries. Saves to coversDir/steam/{appid}.jpg and updates coverPath
  // in-place.
  void fetchSteamCovers(const std::string &coversDir,
                        const std::atomic<bool> *cancel = nullptr);

  static SystemType systemFromExtension(const std::string &ext);
  static SystemType
  systemFromName(const std::string &name); // reverse of systemName()
  static SystemType
  systemFromUrl(const std::string &url); // infer from URL path keywords
  static std::string cleanFileName(const std::string &filename);
  // Catalog names may already be extensionless; never truncate title periods.
  static std::string catalogTitle(const std::string &name);
  static std::string catalogTitleFromSource(const std::string &source);

  // The file Xenia should open inside an Xbox 360 game folder: default.xex, an
  // image (.iso/.xex/.zar/.god/.dcd), or a Games on Demand package (an
  // extension-less file with a sibling "<name>.data" folder). "" if none.
  static std::string findXbox360Target(const std::filesystem::path &root);

  // True for an STFS package (Games on Demand, Arcade, installed game) that
  // Xenia can boot; false for DLC, title updates and other content packages.
  static bool isBootableXbox360Package(const std::filesystem::path &file);
  // Catalog add-ons and updates cannot be launched as standalone games.
  static bool isXbox360AddonName(const std::string &name);
  static bool isXbox360Addon(const GameEntry &game);
  std::vector<const GameEntry *> xbox360AddonsFor(const GameEntry &game) const;
  static std::string systemName(SystemType sys);
  static std::string systemDirName(SystemType sys);
  static int screenscraper_systemId(SystemType sys);

private:
  std::vector<GameEntry> games_;
  std::string steamId_;
  std::string steamApiKey_;
  void scanDirectory(const std::filesystem::path &dir, SystemType forceSystem);
};

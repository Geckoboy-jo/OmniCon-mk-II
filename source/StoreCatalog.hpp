#pragma once

#include "GameEntry.hpp"

#include <atomic>
#include <string>
#include <vector>

// Epic owned library (through Legendary) and the full Steam/Epic store
// catalogs shown in the Steam Store and Epic Store tabs.
namespace store {

// ── Epic owned library (Legendary) ───────────────────────────────────────────
std::string legendaryCommand(); // empty when Legendary is not installed
bool epicSignedIn();
// Pulls the authorizationCode out of the legendary.gl/epiclogin JSON (or a
// bare code); empty when the text holds no code.
std::string extractEpicAuthCode(const std::string &text);
bool epicSignIn(const std::string &authCode, std::string &error);
// romPath is "<namespace>:<catalogItemId>:<appName>".
std::vector<GameEntry> loadEpicOwned(std::string &error);
// URL / process helpers shared by the shell.
bool runningInWSL();
bool commandOnPath(const std::string &name);
std::string epicAppName(const std::string &romPath);
std::string epicNamespace(const std::string &romPath);

// itch.io OAuth uses one registered application ID and a private token per
// user.
struct ItchAuthorization {
  std::string clientId;
  std::string verifier;
  std::string url;
};
bool beginItchAuthorization(ItchAuthorization &authorization,
                            std::string &error);
bool completeItchAuthorization(const ItchAuthorization &authorization,
                               const std::string &code, std::string &error);
bool itchSignedIn();
std::vector<GameEntry> loadItchOwned(std::string &error,
<<<<<<< Updated upstream
                                     const std::atomic<bool> *cancel);
=======
                                   const std::atomic<bool> *cancel,
                                   bool *signInRequired = nullptr);
>>>>>>> Stashed changes
bool isItchOwned(const GameEntry &game);
bool isItchGameUrl(const std::string &url);

// ── Store catalogs ───────────────────────────────────────────────────────────
// Cache lines are "romPath<TAB>title<TAB>coverUrl"; ageHours is how old the
// cache file is (a large value when it is missing).
std::vector<GameEntry> readCatalogCache(const std::string &file,
                                        SystemType system, double &ageHours);
bool writeCatalogCache(const std::string &file,
                       const std::vector<GameEntry> &games);
// Every Steam game (IStoreService/GetAppList); romPath is the AppID.
// progress counts the games fetched so far.
std::vector<GameEntry> fetchSteamCatalog(const std::string &apiKey,
                                         std::string &error,
                                         const std::atomic<bool> *cancel,
                                         std::atomic<size_t> *progress);
// egdata_api_key from the Epic config file (~/.omnicon/epic.conf).
std::string readEpicCatalogKey(const std::string &credFile);
// Every Epic base game (egdata.app); romPath is "<namespace>:<offerId>".
std::vector<GameEntry> fetchEpicCatalog(const std::string &apiKey,
                                        std::string &error,
                                        const std::atomic<bool> *cancel,
                                        std::atomic<size_t> *progress);
// Store page for an Epic Store entry. Looks up the offer's page slug on
// egdata.app (one small request); falls back to a store search by title.
std::string epicStoreUrl(const GameEntry &game, const std::string &apiKey);

// ── Cover art fetched from the web when a page is shown ─────────────────────
std::string remoteCoverPath(const GameEntry &game,
                            const std::string &coversDir);
std::vector<std::string> remoteCoverUrls(const GameEntry &game);
struct CoverJob {
  SystemType system = SystemType::Unknown;
  std::string romPath;
  std::vector<std::string> urls; // tried in order
  std::string dest;
};
// Downloads in parallel; returns the jobs whose cover file now exists.
std::vector<CoverJob> downloadCovers(std::vector<CoverJob> jobs,
                                     const std::atomic<bool> *cancel);

} // namespace store

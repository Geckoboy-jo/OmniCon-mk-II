#pragma once

#include "OracleDBConfig.hpp"
#include "OracleGameRow.hpp"
<<<<<<< Updated upstream
=======
#include <atomic>
#include <string>
>>>>>>> Stashed changes
#include <set>
#include <string>
#include <utility>
#include <vector>

// Load DB config from environment variables, ~/.oci/omnicon_env, or a prompt.
OracleDBConfig promptOracleConfig();

// Execute a single SQL statement. Returns true on success.
bool oracleExecute(const OracleDBConfig &cfg, const std::string &sql);

// Create the GAMES table if it doesn't exist.
bool createGamesTable(const OracleDBConfig &cfg);

using GameImportKeys = std::set<std::pair<std::string, std::string>>;
// Existing (system name, exact download URL) pairs, including failed rows.
bool queryGameImportKeys(const OracleDBConfig &cfg, GameImportKeys &keys);

// Insert a game metadata entry.
bool insertGameEntry(const OracleDBConfig &cfg, const std::string &name,
                     const std::string &download_url,
                     const std::string &cover_url, const std::string &system,
                     long long size_bytes);

// Update a game row's status and local_path after download.
bool updateGameLocalPath(const OracleDBConfig &cfg, int id,
                         const std::string &localPath);

// Query all games from the GAMES table (status != 'failed').
bool queryGames(const OracleDBConfig &cfg, std::vector<OracleGameRow> &rows);

enum class DatabaseAccessState {
  Unconfigured, Ready, Denied, Unavailable, Unverified, Cancelled
};
struct DatabaseAccessResult {
  DatabaseAccessState state;
  std::string detail;
};
// Checks existing GAMES capabilities without executing writes or changing grants.
DatabaseAccessResult checkDatabaseAccess(const OracleDBConfig &cfg,
                                        const std::atomic<bool> &cancel);

// Mark a game row as permanently failed (e.g. 404 dead link).
bool markGameFailed(const OracleDBConfig &cfg, int id);

// Update the DOWNLOAD_URL for a game row (e.g. after a fallback URL is
// resolved).
bool updateGameDownloadUrl(const OracleDBConfig &cfg, int id,
                           const std::string &newUrl);

#pragma once

#include "SystemType.hpp"
#include <string>

struct GameEntry {
  std::string romPath;     // local ROM path (empty if not yet downloaded)
  std::string downloadUrl; // source URL from DB (empty for purely local ROMs)
  std::string displayName;
  std::string catalogName;      // decoded database title, including tags
  std::string coverPath;        // empty if not yet resolved
  std::string coverUrl;         // remote cover art (Epic), fetched per page
  bool coverLookupDone = false; // the cover cache has been checked on disk
  SystemType system = SystemType::Unknown;
  int dbId = 0; // Oracle DB row id (0 if not in DB)
  bool xbox360Addon = false;
  int achievementPercent =
      -1;               // 0-100 achievements earned; -1 = unknown or none
  std::string storeUrl; // official game page; not a ROM download URL
};

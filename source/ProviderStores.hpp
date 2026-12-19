#pragma once

#include "SystemType.hpp"

#include <array>

struct ProviderStoreInfo {
  SystemType system;
  const char *name;
  const char *abbreviation;
  const char *url;
  unsigned char color[3];
  const char *setupUrl;
};

inline const std::array<ProviderStoreInfo, 5> &providerStoreInfos() {
  static const std::array<ProviderStoreInfo, 5> stores = {{
      {SystemType::GOGStore,
       "GOG Store",
       "GOG",
       "https://www.gog.com/en/games",
       {80, 55, 125},
       "https://www.gog.com/galaxy"},
      {SystemType::EAStore,
       "EA app Store",
       "EA",
       "https://www.ea.com/games",
       {220, 55, 45},
       "https://www.ea.com/ea-app"},
      {SystemType::UbisoftStore,
       "Ubisoft Store",
       "UBI",
       "https://store.ubisoft.com/",
       {0, 115, 200},
       "https://www.ubisoft.com/en-us/ubisoft-connect"},
      {SystemType::ItchStore,
       "itch.io",
       "ITCH",
       "https://itch.io/games",
       {250, 90, 90},
       "https://itch.io/app"},
      {SystemType::BattleNetStore,
       "Battle.net Shop",
       "B.NET",
       "https://shop.battle.net/",
       {0, 90, 170},
       "https://download.battle.net/en-us/desktop"},

  }};
  return stores;
}

inline const ProviderStoreInfo *providerStoreInfo(SystemType system) {
  for (const auto &store : providerStoreInfos())
    if (store.system == system)
      return &store;
  return nullptr;
}

inline bool isProviderStore(SystemType system) {
  return providerStoreInfo(system) != nullptr;
}

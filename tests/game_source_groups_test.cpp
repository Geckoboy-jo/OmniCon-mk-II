#include "GameSourceGroups.hpp"

#include <cassert>

int main() {
  GameEntry local, store, duplicate, edition, region, shortcut;
  local.system = SystemType::NES;
  local.displayName = "  Example   Game ";
  local.romPath = "Roms/example.nes";
  store.system = SystemType::SteamStore;
  store.displayName = "EXAMPLE GAME";
  store.romPath = "123";
  duplicate = store;
  edition = local;
  edition.displayName = "Example Game Deluxe";
  region = local;
  region.displayName = "Example Game (Japan)";
  shortcut.system = SystemType::GOGStore;
  shortcut.displayName = "EXAMPLE GAME";
  auto groups =
      groupGameSources(std::vector<GameEntry *>{&local, &store, &duplicate,
                                                &edition, &region, &shortcut},
                       [](const GameEntry &game) {
                         return game.system != SystemType::GOGStore;
                       });
  assert(groups.size() == 4);
  assert(groups[0].tile == &local);
  assert(groups[0].sources.size() == 2);
  assert(groups[0].sources[1] == &store);
  assert(groups[1].tile == &edition && groups[2].tile == &region);
  assert(groups[3].tile == &shortcut);
  assert(local.romPath == "Roms/example.nes" && store.romPath == "123");

  groups = groupGameSources(std::vector<GameEntry *>{&store},
                            [](const GameEntry &) { return true; });
  assert(groups.size() == 1 && groups[0].sources.size() == 1);
  assert(gameTitleGroupKey("Example-Game") !=
         gameTitleGroupKey("Example Game"));
}

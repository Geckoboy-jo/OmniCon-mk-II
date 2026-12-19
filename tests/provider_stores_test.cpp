#include "GameSearch.hpp"
#include "ProviderStores.hpp"

#include <cassert>
#include <set>
#include <string>

int main() {
  const auto &stores = providerStoreInfos();
  assert(stores.size() == 5);

  std::set<SystemType> systems;
  for (const ProviderStoreInfo &store : stores) {
    assert(store.name && *store.name);
    assert(store.abbreviation && *store.abbreviation);
    assert(store.url && std::string(store.url).rfind("https://", 0) == 0);
    assert(isProviderStore(store.system));
    assert(providerStoreInfo(store.system) == &store);
    assert(systems.insert(store.system).second);
  }
  assert(!isProviderStore(SystemType::PC));
  assert(providerStoreInfo(SystemType::PC) == nullptr);

  GameEntry game;
  game.displayName = "Assassin's Creed";
  game.system = SystemType::GOGStore;
  game.romPath = "https://www.gog.com/en/games";
  assert(GameSearchMatcher("gog store").matches(game, "GOG Store"));
  assert(GameSearchMatcher("gog.com").matches(game, "GOG Store"));
  assert(GameSearchMatcher("assassin").matches(game, "GOG Store"));
  assert(!GameSearchMatcher("missing").matches(game, "GOG Store"));
}

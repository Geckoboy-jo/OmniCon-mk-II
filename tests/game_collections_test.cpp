#include "GameCollections.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root(argv[1]);
  const std::string file = (root / "nested" / "collections.txt").string();
  std::string error;
  GameCollections store;
  assert(store.load(file, error));
  assert(!store.create("  ", error));
  assert(store.create("Next \"games\"", error));
  assert(store.create("Co-op", error));
  assert(!store.create("Co-op", error));

  GameEntry game;
  game.system = SystemType::NES;
  game.downloadUrl = "https://example.test/a";
  GameEntry other = game;
  other.system = SystemType::SNES;
  assert(store.toggle("Next \"games\"", game, error));
  assert(store.toggle("Co-op", game, error));
  assert(!store.contains("Co-op", other));
  assert(!store.toggle("missing", game, error));
  assert(!store.toggle("Co-op", GameEntry{}, error));

  GameCollections reloaded;
  assert(reloaded.load(file, error));
  assert(reloaded.names().size() == 2);
  assert(reloaded.contains("Next \"games\"", game));
  assert(reloaded.contains("Co-op", game));

  GameEntry downloaded = game;
  downloaded.romPath = "Roms/nes/example.nes";
  downloaded.downloadUrl = "https://example.test/resolved";
  assert(reloaded.reconcile(game, downloaded, error));
  GameEntry local = downloaded;
  local.downloadUrl.clear();
  assert(reloaded.load(file, error));
  assert(reloaded.contains("Co-op", downloaded));
  assert(reloaded.contains("Co-op", local));
  assert(reloaded.contains("Co-op", game));

  assert(reloaded.toggle("Co-op", local, error));
  assert(!reloaded.contains("Co-op", downloaded));
  assert(reloaded.contains("Next \"games\"", downloaded));
  assert(reloaded.remove("Co-op", error));
  assert(!reloaded.remove("Co-op", error));
  assert(reloaded.load(file, error));
  assert(reloaded.names().size() == 1);
  assert(!reloaded.contains("Co-op", game));

  GameEntry second;
  second.system = SystemType::GBA;
  second.downloadUrl = "https://example.test/second";
  assert(reloaded.toggle("Next \"games\"", second, error));
  second.romPath = "Roms/gba/second.gba";
  assert(reloaded.refreshAliases({second}, error));
  second.downloadUrl.clear();
  assert(reloaded.load(file, error));
  assert(reloaded.contains("Next \"games\"", second));

  const fs::path corrupt = root / "corrupt.txt";
  {
    std::ofstream out(corrupt);
    out << "OMNICON_COLLECTIONS_1 1\n\"Incomplete\" 1\n2 \"only-one\"\n";
  }
  assert(!reloaded.load(corrupt.string(), error));
  assert(!error.empty());
  assert(!reloaded.create("Must not overwrite", error));
  std::ifstream in(corrupt);
  std::string line;
  std::getline(in, line);
  assert(line == "OMNICON_COLLECTIONS_1 1");

  const fs::path blocker = root / "blocker";
  std::ofstream(blocker).put('x');
  assert(reloaded.load((blocker / "collections.txt").string(), error));
  assert(!reloaded.create("Cannot save", error));
  assert(!error.empty());
  assert(reloaded.names().empty());
  return 0;
}

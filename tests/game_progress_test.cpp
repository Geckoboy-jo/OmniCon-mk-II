#include "GameProgress.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root(argv[1]);
  const std::string file = (root / "nested" / "progress.txt").string();
  std::string error;
  GameProgressStore store;
  assert(store.load(file, error));

  GameEntry game;
  game.system = SystemType::NES;
  game.downloadUrl = "https://example.test/a \"game\"";
  GameEntry other = game;
  other.system = SystemType::SNES;
  assert(store.get(game) == GameProgress::Unmarked);
  assert(store.set(game, GameProgress::InProgress, error));
  assert(store.get(other) == GameProgress::Unmarked);

  GameProgressStore reloaded;
  assert(reloaded.load(file, error));
  assert(reloaded.get(game) == GameProgress::InProgress);
  game.romPath = "Roms/nes/a game.nes";
  assert(reloaded.set(game, GameProgress::Complete, error));
  GameEntry local = game;
  local.downloadUrl.clear();
  assert(reloaded.get(local) == GameProgress::Complete);
  assert(reloaded.load(file, error));
  assert(reloaded.get(game) == GameProgress::Complete);
  assert(reloaded.get(local) == GameProgress::Complete);
  assert(reloaded.set(game, GameProgress::Unmarked, error));
  assert(reloaded.load(file, error));
  assert(reloaded.get(game) == GameProgress::Unmarked);
  assert(reloaded.get(local) == GameProgress::Unmarked);

  assert(reloaded.set(local, GameProgress::InProgress, error));
  assert(reloaded.get(game) == GameProgress::InProgress);
  GameEntry unidentified;
  assert(!reloaded.set(unidentified, GameProgress::Complete, error));
  assert(!error.empty());

  const fs::path corrupt = root / "corrupt.txt";
  {
    std::ofstream out(corrupt);
    out << "9 \"bad\"\n";
  }
  assert(!reloaded.load(corrupt.string(), error));
  assert(!error.empty());
  assert(!reloaded.set(game, GameProgress::Complete, error));
  std::ifstream in(corrupt);
  std::string contents;
  std::getline(in, contents);
  assert(contents == "9 \"bad\"");

  const fs::path blocker = root / "blocker";
  std::ofstream(blocker).put('x');
  assert(reloaded.load((blocker / "progress.txt").string(), error));
  assert(!reloaded.set(game, GameProgress::Complete, error));
  assert(!error.empty());
  assert(reloaded.get(game) == GameProgress::Unmarked);
  return 0;
}

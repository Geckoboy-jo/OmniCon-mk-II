#include "../source/SaveManager.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root(argv[1]);
  const fs::path database = root / "saves.db";
  auto &manager = SaveManager::instance();
  const std::vector<unsigned char> original{1, 2, 3};
  std::vector<unsigned char> loaded;
  assert(manager.init(database.string()));
  assert(manager.put("game", original));
  assert(!manager.put("game", {}));
  assert(manager.get("game", loaded) && loaded == original);
  std::ifstream beforeFile(database, std::ios::binary);
  const std::string before((std::istreambuf_iterator<char>(beforeFile)),
                           std::istreambuf_iterator<char>());

  const fs::path blocked =
      database.string() + ".tmp." + std::to_string(getpid());
  fs::create_directory(blocked);
  assert(!manager.put("game", {4, 5}));
  assert(manager.get("game", loaded) &&
         loaded == std::vector<unsigned char>({4, 5}));
  std::ifstream failedFile(database, std::ios::binary);
  const std::string afterFailure((std::istreambuf_iterator<char>(failedFile)),
                                 std::istreambuf_iterator<char>());
  assert(afterFailure == before);
  fs::remove(blocked);
  manager.flush();
  assert(manager.init((root / "other.db").string()));
  assert(manager.init(database.string()));
  assert(manager.get("game", loaded) &&
         loaded == std::vector<unsigned char>({4, 5}));

  const fs::path corrupt = root / "corrupt.db";
  const std::string contents("SAVM\1\1\0\0\0\0\0\0\0\4\0", 15);
  std::ofstream(corrupt, std::ios::binary).write(contents.data(),
                                                  contents.size());
  assert(!manager.init(corrupt.string()));
  assert(!manager.get("game", loaded));
  assert(!manager.put("game", original));
  std::ifstream input(corrupt, std::ios::binary);
  const std::string after((std::istreambuf_iterator<char>(input)),
                          std::istreambuf_iterator<char>());
  assert(after == contents);
}

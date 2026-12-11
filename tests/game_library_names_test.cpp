#include "GameLibrary.hpp"
#include "OracleDB.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static std::vector<OracleGameRow> rows;

bool queryGames(const OracleDBConfig &, std::vector<OracleGameRow> &out) {
  out = rows;
  return true;
}

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root(argv[1]);
  fs::create_directories(root / "nes");
  std::ofstream(root / "nes" / "Super Mario Bros. 2 (USA).nes").put('x');
  std::ofstream(root / "nes" / "Super Mario Bros. 3 (USA).nes").put('x');

  auto row = [](int id, const std::string &name, const std::string &url,
                const std::string &system) {
    OracleGameRow result;
    result.id = id;
    result.name = name;
    result.downloadUrl = url;
    result.systemName = system;
    return result;
  };
  rows = {
      row(1, "Super Mario Bros. 2 (USA)",
          "https://example.test/roms_nes/"
          "Super%20Mario%20Bros.%202%20%28USA%29.zip",
          "NES"),
      row(2, "Super Mario Bros. 3 (USA) (Rev 1.1)",
          "https://example.test/roms_nes/"
          "Super%20Mario%20Bros.%203%20%28USA%29.zip",
          "NES"),
      row(3, "Super Mario Bros",
          "https://example.test/roms_nes/"
          "Super%20Mario%20Bros.%203%20%28USA%29.zip",
          "NES"),
      row(4, "Dr. Example.nes.zip", "", "NES"),
      row(5, "Mega Man 2.5 (Rev 1.1)", "", "NES"),
      row(6, "Super Mario Bros. + Duck Hunt", "", "NES"),
      row(7, "Custom title", "https://example.test/Another%20Game.zip", "NES"),
      row(8, "Example.nsp", "", "Nintendo Switch"),
      row(9, "Dr", "https://example.test/Dr.%20Example%20II.nes.zip", "NES"),
      row(10, "A Custom Name", "https://example.test/Dr.%20Example.zip", "NES"),
      row(12, "Super Mario Bros. 3 (USA) (Rev 1",
          "https://example.test/"
          "Super%20Mario%20Bros.%203%20%28USA%29%20%28Rev%201.1%29.zip",
          "NES"),
  };
  GameLibrary db;
  db.loadFromDB(OracleDBConfig{});
  auto title = [&](int id) -> std::string {
    for (const auto &game : db.games())
      if (game.dbId == id)
        return game.displayName;
    assert(false);
    return {};
  };
  assert(title(1) == "Super Mario Bros. 2 (USA)");
  assert(title(2) == "Super Mario Bros. 3 (USA) (Rev 1.1)");
  assert(title(3) == "Super Mario Bros. 3 (USA)");
  assert(title(4) == "Dr. Example");
  assert(title(5) == "Mega Man 2.5 (Rev 1.1)");
  assert(title(6) == "Super Mario Bros. + Duck Hunt");
  assert(title(7) == "Custom title");
  assert(title(8) == "Example");
  assert(title(9) == "Dr. Example II");
  assert(title(10) == "A Custom Name");
  assert(title(12) == "Super Mario Bros. 3 (USA) (Rev 1.1)");

  assert(GameLibrary::catalogTitleFromSource(
             "https://example.test/"
             "Super%20Mario%20Bros.%203%20%28USA%29.zip?x=1") ==
         "Super Mario Bros. 3 (USA)");
  assert(GameLibrary::catalogTitleFromSource(
             "https://example.test/"
             "Super%20Mario%20Bros.%20%2B%20Duck%20Hunt.nes.zip") ==
         "Super Mario Bros. + Duck Hunt");
  assert(GameLibrary::catalogTitleFromSource(
             "https://example.test/Example_2.XCI.7z") == "Example 2");
  assert(GameLibrary::catalogTitleFromSource(
             "https://example.test/Example.2") == "Example.2");
  assert(GameLibrary::catalogTitleFromSource("Roms/Example #2.nes") ==
         "Example #2");
  assert(GameLibrary::cleanFileName("Example (2) (USA).nes") == "Example (2)");
  assert(GameLibrary::cleanFileName("Example (3) (USA).nes") == "Example (3)");
  assert(GameLibrary::cleanFileName("Example [II] (Rev 1).nes") ==
         "Example [II]");
  assert(GameLibrary::cleanFileName("Example (Part 2) [!].nes") ==
         "Example (Part 2)");

  GameLibrary local;
  local.scan(root.string());
  const auto games = local.gamesForSystem(SystemType::NES);
  assert(games.size() == 2);
  assert(games[0].displayName == "Super Mario Bros. 2");
  assert(games[1].displayName == "Super Mario Bros. 3");

  rows = {row(11, "Super Mario Bros. 3 (USA)",
              "https://example.test/Super%20Mario%20Bros.%203%20%28USA%29.zip",
              "NES")};
  rows[0].localPath = (root / "nes" / "Super Mario Bros. 3 (USA).nes").string();
  local.loadFromDB(OracleDBConfig{});
  bool merged = false;
  for (const auto &game : local.games()) {
    if (game.dbId == 11) {
      merged = true;
      assert(game.displayName == "Super Mario Bros. 3");
      assert(game.catalogName == "Super Mario Bros. 3 (USA)");
    }
  }
  assert(merged);
  return 0;
}

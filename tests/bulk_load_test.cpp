#define main omnicon_repl_main
#include "../source/main.cpp"
#undef main

#include <cassert>

struct InsertedGame {
  std::string url;
  std::string system;
};

static std::vector<InsertedGame> insertedGames;
static bool databaseAvailable = true;
static bool databaseQueryAvailable = true;
static GameImportKeys seededKeys;
static int importQueries = 0;

bool createGamesTable(const OracleDBConfig &) { return databaseAvailable; }

bool queryGameImportKeys(const OracleDBConfig &, GameImportKeys &keys) {
  ++importQueries;
  if (!databaseQueryAvailable)
    return false;
  keys = seededKeys;
  for (const auto &game : insertedGames)
    keys.emplace(game.system, game.url);
  return true;
}

bool insertGameEntry(const OracleDBConfig &, const std::string &,
                     const std::string &url, const std::string &,
                     const std::string &system, long long) {
  insertedGames.push_back({url, system});
  return true;
}

int main(int argc, char **argv) {
  assert(argc == 2);
  const std::filesystem::path root = std::filesystem::absolute(argv[1]);
  std::filesystem::current_path(root);
  std::filesystem::create_directories("bin");
  std::ofstream("bin/curl")
      << "#!/bin/sh\n"
         "case \"$*\" in\n"
         "  *failure*) exit 22 ;;\n"
         "  *metadata/ps4metadata*) printf '%s' "
         "'{\"files\":[{\"name\":\"Nested/Game Name.PKG\"}]}' ;;\n"
         "  *ps4collection*) printf '%s' "
         "'<a href=\"Game%20Name.PKG?download=1\">Game</a>"
         "<a href=\"art.pkg.jpg\">Image</a>' ;;\n"
         "  *androidcollection*) printf '%s' "
         "'<a href=\"Game%20Name.APK?download=1\">Game</a>"
         "<a href=\"icon.png\">Image</a>' ;;\n"
         "  *) printf '<a href=\"game.iso\">Game</a>' ;;\n"
         "esac\n";
  std::filesystem::permissions("bin/curl", std::filesystem::perms::owner_all);
  const char *path = std::getenv("PATH");
  const std::string oldPath = path ? path : "";
  const std::string testPath = (root / "bin").string() + ":" + oldPath;
  assert(setenv("PATH", testPath.c_str(), 1) == 0);

  std::ofstream("bulk.md") << "https://example.test/first/ PS3\n"
                              "\n"
                              "https://example.test/second/ PlayStation 2\r\n"
                              "https://example.test/missing/\n"
                              "https://example.test/invalid/ Not a system\n"
                              "invalid-url PS3\n"
                              "https://example.test/failure/ PS3\n"
                              "https://example.test/last/ GBA\n"
                              "https://example.test/ps4collection/ PS4\n"
                              "https://example.test/first/ PlayStation 3\n";
  OracleDBConfig cfg;
  std::ostringstream errors;
  auto *originalErrors = std::cerr.rdbuf(errors.rdbuf());
  loadBulk(cfg, "bulk.md");
  std::cerr.rdbuf(originalErrors);
  assert(insertedGames.size() == 4);
  assert(importQueries == 1);
  assert(insertedGames[0].url == "https://example.test/first/game.iso");
  assert(insertedGames[0].system == "PlayStation 3");
  assert(insertedGames[1].system == "PlayStation 2");
  assert(insertedGames[2].system == "GBA");
  assert(insertedGames[3].url ==
         "https://example.test/ps4collection/Game%20Name.PKG?download=1");
  assert(insertedGames[3].system == "PlayStation 4");
  assert(errors.str().find("bulk.md:4:") != std::string::npos);
  assert(errors.str().find("bulk.md:5:") != std::string::npos);
  assert(errors.str().find("bulk.md:6:") != std::string::npos);
  assert(errors.str().find("Failed to fetch page") != std::string::npos);
  std::ostringstream output;
  auto *originalOutput = std::cout.rdbuf(output.rdbuf());
  originalErrors = std::cerr.rdbuf(errors.rdbuf());
  loadBulk(cfg, "bulk.md");
  std::cout.rdbuf(originalOutput);
  std::cerr.rdbuf(originalErrors);
  assert(insertedGames.size() == 4 && importQueries == 2);
  assert(output.str().find("already present") != std::string::npos);
  assert(output.str().find("duplicate page skipped") != std::string::npos);

  insertedGames.clear();
  std::istringstream selectedSystem("\n");
  auto *originalInput = std::cin.rdbuf(selectedSystem.rdbuf());
  loadUrl(cfg, "https://example.test/nes/");
  std::cin.rdbuf(originalInput);
  assert(insertedGames.size() == 1);
  assert(insertedGames[0].system ==
         GameLibrary::systemName(GameLibrary::systemFromExtension(".iso")));

  insertedGames.clear();
  std::istringstream ps4Selection("PS4\n");
  originalInput = std::cin.rdbuf(ps4Selection.rdbuf());
  loadUrl(cfg, "https://example.test/ps4collection/");
  std::cin.rdbuf(originalInput);
  assert(insertedGames.size() == 1);
  assert(insertedGames[0].system == "PlayStation 4");

  insertedGames.clear();
  std::istringstream ps5Selection("PS5\n");
  originalInput = std::cin.rdbuf(ps5Selection.rdbuf());
  loadUrl(cfg, "https://example.test/ps4collection/");
  std::cin.rdbuf(originalInput);
  assert(insertedGames.size() == 1);
  assert(insertedGames[0].system == "PlayStation 5");

  insertedGames.clear();
  loadUrl(cfg, "https://example.test/game.exfat", "PlayStation 5");
  assert(insertedGames.size() == 1);
  assert(insertedGames[0].system == "PlayStation 5");
  assert(GameLibrary::catalogTitleFromSource(insertedGames[0].url) == "game");

  insertedGames.clear();
  loadUrl(cfg, "https://example.test/failure/Game%2epkg?download=1",
          "PlayStation 4");
  assert(insertedGames.size() == 1);
  assert(insertedGames[0].url ==
         "https://example.test/failure/Game%2epkg?download=1");
  assert(insertedGames[0].system == "PlayStation 4");

  const auto metadataLinks =
      extractPageFileLinks("https://archive.org/download/ps4metadata", "");
  assert(metadataLinks.size() == 1);
  assert(metadataLinks[0] ==
         "https://archive.org/download/ps4metadata/Nested/Game%20Name.PKG");

  insertedGames.clear();
  loadUrl(cfg, "https://example.test/Game.apk?download=1");
  assert(insertedGames.size() == 1);
  assert(insertedGames[0].url == "https://example.test/Game.apk?download=1");
  assert(insertedGames[0].system == "Android");
  insertedGames.clear();
  loadUrl(cfg, "https://example.test/androidcollection/", "Android");
  assert(insertedGames.size() == 1);
  assert(insertedGames[0].url ==
         "https://example.test/androidcollection/Game%20Name.APK?download=1");
  assert(insertedGames[0].system == "Android");

  insertedGames.clear();
  seededKeys.emplace("PS3", "https://example.test/existing.pkg");
  loadUrl(cfg, "https://example.test/existing.pkg", "PlayStation 3");
  assert(insertedGames.empty());
  loadUrl(cfg, "https://example.test/existing.pkg", "PlayStation 4");
  assert(insertedGames.size() == 1);
  seededKeys.clear();

  insertedGames.clear();
  databaseQueryAvailable = false;
  errors.str("");
  errors.clear();
  originalErrors = std::cerr.rdbuf(errors.rdbuf());
  loadUrl(cfg, "https://example.test/Game.apk", "Android");
  std::cerr.rdbuf(originalErrors);
  assert(insertedGames.empty());
  assert(errors.str().find("import cancelled") != std::string::npos);
  databaseQueryAvailable = true;

  insertedGames.clear();
  databaseAvailable = false;
  errors.str("");
  errors.clear();
  originalErrors = std::cerr.rdbuf(errors.rdbuf());
  loadBulk(cfg, "bulk.md");
  loadBulk(cfg, "missing.md");
  std::cerr.rdbuf(originalErrors);
  assert(insertedGames.empty());
  assert(errors.str().find("Could not prepare games database") !=
         std::string::npos);
  assert(errors.str().find("Could not open bulk file") != std::string::npos);
  assert(setenv("PATH", oldPath.c_str(), 1) == 0);
}

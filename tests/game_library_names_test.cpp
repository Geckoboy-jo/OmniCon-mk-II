#include "DownloadManager.hpp"
#include "GameLibrary.hpp"
#include "OracleDB.hpp"

#include <cassert>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static std::vector<OracleGameRow> rows;

bool queryGames(const OracleDBConfig &, std::vector<OracleGameRow> &out) {
  out = rows;
  return true;
}

static void testSteamAccounts(const fs::path &root) {
  const fs::path home = root / "steam-test";
  const fs::path steam = home / "Steam";
  const fs::path login = steam / "config" / "loginusers.vdf";
  fs::create_directories(steam / "steamapps");
  fs::create_directories(login.parent_path());
  fs::create_directories(home / ".omnicon");
  fs::create_directories(home / "bin");
  setenv("HOME", home.c_str(), 1);
  setenv("STEAM_ROOT", steam.c_str(), 1);
  const std::string path = (home / "bin").string() + ":" + getenv("PATH");
  setenv("PATH", path.c_str(), 1);
  const std::string idA = "76561197960265729";
  const std::string idB = "76561197960265730";
  std::ofstream(home / ".omnicon" / "steam.conf")
      << "steam_api_key=11111111111111111111111111111111\nsteam_id=" << idB
      << "\n";
  auto setRecent = [&](bool first) {
    std::ofstream out(login);
    out << "\"users\"\n{\n\"" << idA
        << "\" { \"PersonaName\" \"First\" \"MostRecent\" \""
        << (first ? "1" : "0") << "\" }\n\"" << idB
        << "\" { \"PersonaName\" \"Second\" \"MostRecent\" \""
        << (first ? "0" : "1") << "\" }\n}\n";
  };
  for (const auto &id : {idA, idB})
    std::ofstream(home / ".omnicon" / ("steam-" + id + ".conf"))
        << "steam_api_key=0123456789abcdef0123456789abcdef\n";
  auto setHistory = [&](const std::string &fieldsA,
                        const std::string &fieldsB) {
    std::ofstream out(login);
    out << "\"users\" { \"" << idA << "\" { \"PersonaName\" \"First\" "
        << fieldsA << " }";
    if (!fieldsB.empty())
      out << " \"" << idB << "\" { \"PersonaName\" \"Second\" " << fieldsB
          << " }";
    out << " }\n";
  };
  GameLibrary history;
  setHistory("\"timestamp\" \"100\"", "");
  assert(history.recentSteamAccount().first == idA);
  setHistory("\"timestamp\" \"100\"", "\"timestamp\" \"200\"");
  assert(history.recentSteamAccount().first == idB);
  setHistory("\"MostRecent\" \"1\" \"timestamp\" \"100\"",
             "\"timestamp\" \"200\"");
  assert(history.recentSteamAccount().first == idA);
  setHistory("\"timestamp\" \"100\"", "\"timestamp\" \"100\"");
  assert(history.recentSteamAccount().first.empty());
  setHistory("\"timestamp\" \"100\"", "\"AutoLogin\" \"1\"");
  assert(history.recentSteamAccount().first.empty());
  for (int id : {1, 2}) {
    const fs::path config = steam / "userdata" / std::to_string(id) / "config";
    fs::create_directories(config);
    std::ofstream out(config / "shortcuts.vdf", std::ios::binary);
    const std::string name = id == 1 ? "First shortcut" : "Second shortcut";
    out.put('\0');
    out.write("shortcuts", 10);
    out.put('\0');
    out.write("0", 2);
    out.put('\x01');
    out.write("AppName", 8);
    out.write(name.c_str(), name.size() + 1);
    out.put('\x08');
    out.put('\x08');
  }
  const fs::path curl = home / "bin" / "curl";
  {
    std::ofstream out(curl);
    out << "#!/bin/sh\nprintf '%s\\n' \"$*\" >> \"$HOME/steam-requests\"\n"
           "if [ -f \"$HOME/steam-demo-response\" ]; then\n"
           "  case \"$*\" in\n"
           "    "
           "*include_free_sub=1*include_all_free_games=1*skip_unvetted_apps=0*)"
           " "
           "echo '{\"response\":{\"game_count\":2,\"games\":["
           "{\"appid\":304,\"name\":\"Installed Demo\"},"
           "{\"appid\":305,\"name\":\"Uninstalled Demo\"}]}}' ;;\n"
           "    *) echo '{\"response\":{\"game_count\":0}}' ;;\n"
           "  esac\n"
           "  exit\n"
           "fi\n"
           "if [ -f \"$HOME/steam-response\" ]; then "
           "cat \"$HOME/steam-response\"; exit; fi\n"
           "case \"$*\" in\n"
        << "*" << idA
        << "*) echo "
           "'{\"response\":{\"game_count\":1,\"games\":[{\"appid\":101,"
           "\"name\":\"First "
           "owned\"}]}}' ;;\n"
        << "*" << idB
        << "*) echo "
           "'{\"response\":{\"game_count\":1,\"games\":[{\"appid\":202,"
           "\"name\":\"Second "
           "owned\"}]}}' ;;\n"
        << "*) exit 1 ;;\nesac\n";
  }
  fs::permissions(curl, fs::perms::owner_all);
  const fs::path cache = home / "achievements";
  const auto expiry = static_cast<long long>(std::time(nullptr)) + 3600;
  std::ofstream(cache.string() + "." + idA) << "101 25 " << expiry << "\n";
  std::ofstream(cache.string() + "." + idB) << "202 75 " << expiry << "\n";
  auto check = [&](GameLibrary &lib, const std::string &owned,
                   const std::string &shortcut, const std::string &other,
                   int percent) {
    lib.scanSteam();
    std::string error;
    assert(lib.scanSteamOwned("~/.omnicon/steam.conf", "", error));
    lib.fetchSteamAchievements(cache.string());
    bool foundOwned = false, foundShortcut = false;
    for (const auto &game : lib.games()) {
      assert(game.displayName != other);
      if (game.displayName == owned) {
        foundOwned = true;
        assert(game.achievementPercent == percent);
      }
      if (game.displayName == shortcut)
        foundShortcut = true;
    }
    assert(foundOwned && foundShortcut);
  };

  setRecent(true);
  GameLibrary first;
  assert(first.recentSteamAccount().second == "First");
  assert(first.configureSteamAccount());
  check(first, "First owned", "First shortcut", "Second shortcut", 25);

  setRecent(false);
  GameLibrary second;
  assert(second.recentSteamAccount().second == "Second");
  assert(second.configureSteamAccount());
  check(second, "Second owned", "Second shortcut", "First shortcut", 75);

  setRecent(true);
  const fs::path responseFile = home / "steam-response";
  auto steamResponse = [&](const std::string &response, bool valid,
                           size_t expected) {
    std::ofstream(responseFile) << response;
    GameLibrary lib;
    assert(lib.configureSteamAccount());
    std::string responseError;
    assert(lib.scanSteamOwned("~/.omnicon/steam.conf", "", responseError) ==
           valid);
    if (!valid)
      assert(!responseError.empty());
    assert(lib.gamesForSystem(SystemType::Steam).size() == expected);
    return lib;
  };
  GameLibrary parsed = steamResponse(
      R"({"response":{"game_count":3,"games":[{"name":"Quoted \"title\"","appid":301},{"appid":302,"name":"\u4e16\u754c \ud83c\udfae"},{"appid":303}]}})",
      true, 3);
  const auto parsedGames = parsed.gamesForSystem(SystemType::Steam);
  bool quoted = false, unicode = false, unnamed = false;
  for (const auto &game : parsedGames) {
    quoted |= game.displayName == "Quoted \"title\"";
    unicode |= game.displayName == "\xe4\xb8\x96\xe7\x95\x8c \xf0\x9f\x8e\xae";
    unnamed |= game.displayName == "Steam app 303 (name unavailable)";
  }
  assert(quoted && unicode && unnamed);
  fs::create_directories(steam / "appcache" / "librarycache");
  std::ofstream(steam / "steamapps" / "appmanifest_301.acf")
      << "\"AppState\" { \"appid\" \"301\" \"name\" \"Installed title\" "
         "\"StateFlags\" \"4\" }\n";
  const fs::path installedCover =
      steam / "appcache" / "librarycache" / "301_library_600x900.jpg";
  std::ofstream(installedCover) << "cover";
  parsed.scanSteam();
  bool installed = false;
  for (const auto &game : parsed.gamesForSystem(SystemType::Steam))
    if (game.romPath == "301")
      installed = game.displayName == "Installed title" &&
                  game.coverPath == installedCover.string();
  assert(installed);
  std::ofstream(steam / "steamapps" / "appmanifest_304.acf")
      << "\"AppState\" { \"appid\" \"304\" \"name\" \"Installed Demo\" "
         "\"StateFlags\" \"4\" }\n";
  std::ofstream(home / "steam-demo-response") << "enabled";
  GameLibrary demos;
  assert(demos.configureSteamAccount());
  demos.scanSteam();
  std::string demoError;
  assert(demos.scanSteamOwned("~/.omnicon/steam.conf", "", demoError));
  int installedDemos = 0, uninstalledDemos = 0;
  for (const auto &game : demos.gamesForSystem(SystemType::Steam)) {
    if (game.romPath == "304" && game.displayName == "Installed Demo")
      ++installedDemos;
    if (game.romPath == "305" && game.displayName == "Uninstalled Demo")
      ++uninstalledDemos;
  }
  assert(installedDemos == 1 && uninstalledDemos == 1);
  fs::remove(home / "steam-demo-response");
  fs::remove(steam / "steamapps" / "appmanifest_304.acf");
  steamResponse(R"({"response":{}})", false, 0);
  steamResponse(
      R"({"response":{"game_count":2,"games":[{"appid":301,"name":"One"}]}})",
      false, 0);
  steamResponse(R"({"response":{"game_count":0}})", true, 0);
  steamResponse(
      R"({"response":{"game_count":2,"games":[{"appid":301},{"appid":"bad"}]}})",
      false, 0);
  steamResponse(R"({"response":{"game_count":1,"games":[)", false, 0);
  fs::remove(responseFile);

  {
    std::ifstream in(home / "steam-requests");
    const std::string requests((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
    assert(requests.find("key=0123456789abcdef0123456789abcdef&steamid=" +
                         idA) != std::string::npos);
  }

  setRecent(true);
  fs::remove(home / ".omnicon" / ("steam-" + idA + ".conf"));
  GameLibrary defaultKey;
  assert(defaultKey.configureSteamAccount());
  assert(defaultKey.hasSteamApiKey("~/.omnicon/steam.conf"));
  std::string defaultError;
  assert(defaultKey.scanSteamOwned("~/.omnicon/steam.conf", "", defaultError));
  assert(!fs::exists(home / ".omnicon" / ("steam-" + idA + ".conf")));
  {
    std::ifstream in(home / "steam-requests");
    const std::string requests((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
    assert(requests.find("key=11111111111111111111111111111111&steamid=" +
                         idA) != std::string::npos);
  }
  GameLibrary suppliedKey;
  assert(suppliedKey.configureSteamAccount());
  assert(suppliedKey.scanSteamOwned("~/.omnicon/steam.conf",
                                    "22222222222222222222222222222222",
                                    defaultError));
  {
    std::ifstream in(home / "steam-requests");
    const std::string requests((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
    assert(requests.find("key=22222222222222222222222222222222&steamid=" +
                         idA) != std::string::npos);
  }
  fs::remove(home / ".omnicon" / ("steam-" + idA + ".conf"));
  fs::remove(home / ".omnicon" / "steam.conf");
  GameLibrary setup;
  assert(setup.configureSteamAccount());
  const fs::path originalDir = fs::current_path();
  fs::create_directories(home / "~" / ".omnicon");
  std::ofstream(home / "~" / ".omnicon" / "steam.conf")
      << "steam_api_key=33333333333333333333333333333333\n";
  fs::current_path(home);
  assert(!setup.hasSteamApiKey("~/.omnicon/steam.conf"));
  fs::current_path(originalDir);
  std::string error;
  assert(!setup.scanSteamOwned("~/.omnicon/steam.conf", "invalid", error));
  assert(!error.empty());
  assert(!setup.hasSteamApiKey("~/.omnicon/steam.conf"));
  assert(setup.scanSteamOwned("~/.omnicon/steam.conf",
                              "0123456789abcdef0123456789abcdef", error));
  const fs::path savedKey = home / ".omnicon" / ("steam-" + idA + ".conf");
  assert(fs::exists(savedKey));
  assert((fs::status(savedKey).permissions() & fs::perms::group_all) ==
         fs::perms::none);
  assert((fs::status(savedKey).permissions() & fs::perms::others_all) ==
         fs::perms::none);

  fs::remove(login);
  GameLibrary signedIn;
  assert(!signedIn.configureSteamAccount());
  setRecent(true);
  assert(signedIn.configureSteamAccount());
  check(signedIn, "First owned", "First shortcut", "Second shortcut", 25);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root(argv[1]);
  fs::create_directories(root / "nes");
  fs::create_directories(root / "switch");
  fs::create_directories(root / "switch2");
  fs::create_directories(root / "switch2" / "Decomped Game" / "exefs");
  fs::create_directories(root / "switch2" / "Another Decomp" / "exefs");
  std::ofstream(root / "switch" / "first.nsp").put('x');
  std::ofstream(root / "switch2" / "second.nsp").put('x');
  std::ofstream(root / "switch2" / "Decomped Game" / "exefs" / "main.main")
      .put('x');
  std::ofstream(root / "switch2" / "Another Decomp" / "exefs" / "main")
      .put('x');
  assert(GameLibrary::systemFromName("Nintendo Switch 2") ==
         SystemType::NintendoSwitch2);
  assert(GameLibrary::systemFromUrl(
             "https://example.test/roms_switch2/game.nsp") ==
         SystemType::NintendoSwitch2);
  assert(GameLibrary::systemFromExtension(".nsp") ==
         SystemType::NintendoSwitch);
  assert(GameLibrary::systemName(SystemType::NintendoSwitch2) ==
         "Nintendo Switch 2");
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
  assert(local.gamesForSystem(SystemType::NintendoSwitch).size() == 1);
  const auto switch2Games = local.gamesForSystem(SystemType::NintendoSwitch2);
  assert(switch2Games.size() == 3);
  bool foundDecompMain = false;
  bool foundExtensionlessMain = false;
  for (const auto &game : switch2Games) {
    foundDecompMain |=
        game.romPath ==
        (root / "switch2" / "Decomped Game" / "exefs" / "main.main").string();
    foundExtensionlessMain |=
        game.romPath ==
        (root / "switch2" / "Another Decomp" / "exefs" / "main").string();
  }
  assert(foundDecompMain);
  assert(foundExtensionlessMain);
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
      assert(game.displayName == "Super Mario Bros. 3 (USA)");
      assert(game.catalogName == "Super Mario Bros. 3 (USA)");
    }
  }
  assert(merged);

  const fs::path previousDir = fs::current_path();
  fs::current_path(root);
  fs::create_directories("Roms/nes");
  std::ofstream("Roms/nes/moved.nes").put('x');
  std::ofstream("Roms/nes/other.nes").put('x');
  rows = {row(21, "Moved", "", "NES"), row(22, "Other", "", "NES"),
          row(23, "Missing", "", "NES"), row(24, "Moved again", "", "NES")};
  rows[0].localPath = "/old/moved.nes";
  rows[1].localPath = "/old/other.nes";
  rows[2].localPath = "/old/missing.nes";
  rows[3].localPath = "/old/moved.nes";
  GameLibrary relocated;
  relocated.loadFromDB(OracleDBConfig{});
  assert(relocated.games().size() == 3);
  bool moved = false, other = false, missing = false;
  for (const auto &game : relocated.games()) {
    moved |= game.dbId == 24 && game.romPath == "Roms/nes/moved.nes";
    other |= game.dbId == 22 && game.romPath == "Roms/nes/other.nes";
    missing |= game.dbId == 23 && game.romPath.empty();
  }
  assert(moved && other && missing);
  fs::current_path(previousDir);

  const fs::path reload = root / "reload";
  fs::create_directories(reload / "Roms" / "nes");
  fs::create_directories(reload / "saves" / "covers" / "nes");
  const fs::path firstRom = reload / "Roms" / "nes" / "payload.nes";
  const fs::path quotedRom = reload / "Roms" / "nes" / "quoted\"game.nes";
  std::ofstream(firstRom).put('x');
  std::ofstream(quotedRom).put('x');
  std::ofstream(reload / "Roms" / "nes" / "Unmanaged (USA).nes").put('x');
  const fs::path firstCover =
      reload / "saves" / "covers" / "nes" / "Zebra (USA).jpg";
  const fs::path quotedCover =
      reload / "saves" / "covers" / "nes" / "Alpha (Europe).jpg";
  std::ofstream(firstCover).put('x');
  std::ofstream(quotedCover).put('x');
  const std::string firstUrl = "https://example.test/zebra.zip";
  const std::string quotedUrl = "https://example.test/quoted\"game.zip";
  rows = {row(31, "Zebra (USA)", firstUrl, "NES"),
          row(32, "Alpha (Europe)", quotedUrl, "NES")};
  GameLibrary beforeDownload;
  beforeDownload.loadFromDB(OracleDBConfig{});
  beforeDownload.resolveCoverPaths((reload / "saves" / "covers").string());
  assert(beforeDownload.games().size() == 2);
  assert(beforeDownload.games()[0].displayName == "Alpha (Europe)");
  assert(beforeDownload.games()[0].coverPath == quotedCover.string());
  assert(beforeDownload.games()[1].displayName == "Zebra (USA)");
  assert(beforeDownload.games()[1].coverPath == firstCover.string());

  {
    std::ofstream downloaded(reload / "saves" / "downloaded.json");
    downloaded << "{\"https://example.test/quoted\\\"game.zip\":\""
               << (reload / "Roms" / "nes").string()
               << "/quoted\\\"game.nes\"}";
  }
  auto &manager = DownloadManager::instance();
  manager.init((reload / "saves" / "queue.json").string(),
               (reload / "Roms").string());
  assert(manager.localPath(quotedUrl) == quotedRom.string());
  rows[0].localPath = firstRom.string();
  fs::current_path(reload);
  GameLibrary afterRestart;
  afterRestart.scan("Roms");
  for (auto &game : afterRestart.games()) {
    game.coverPath = "stale-cover.jpg";
    game.coverLookupDone = true;
  }
  afterRestart.loadFromDB(OracleDBConfig{});
  afterRestart.resolveCoverPaths((reload / "saves" / "covers").string());
  assert(afterRestart.games().size() == 3);
  assert(afterRestart.games()[0].displayName == "Alpha (Europe)");
  assert(afterRestart.games()[0].coverPath == quotedCover.string());
  assert(afterRestart.games()[1].displayName == "Unmanaged");
  assert(afterRestart.games()[2].displayName == "Zebra (USA)");
  assert(afterRestart.games()[2].coverPath == firstCover.string());
  fs::current_path(previousDir);
  const fs::path apk = fs::absolute(root / "Catalog.apk");
  std::ofstream(apk) << "apk";
  rows = {row(100, "Local Android", "", "Android"),
          row(101, "Remote Android", "https://example.test/Game.APK", "")};
  rows[0].localPath = apk.string();
  GameLibrary androidLibrary;
  androidLibrary.loadFromDB({});
  const auto androidGames = androidLibrary.gamesForSystem(SystemType::Android);
  assert(androidGames.size() == 2);
  assert(androidGames[0].dbId == 100 &&
         androidGames[0].romPath == apk.string());
  assert(androidGames[1].dbId == 101 && androidGames[1].romPath.empty() &&
         androidGames[1].downloadUrl == "https://example.test/Game.APK");
  testSteamAccounts(root);
  return 0;
}

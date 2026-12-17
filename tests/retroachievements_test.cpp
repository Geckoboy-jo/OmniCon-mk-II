#include "RetroAchievements.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>

namespace fs = std::filesystem;

int main(int argc, char **argv) {
  assert(argc == 3);
  const fs::path root = fs::absolute(argv[1]);
  const fs::path mock = fs::absolute(argv[2]);
  fs::current_path(root);
  fs::create_directories("home/.omnicon");
  fs::create_directories("bin");
  fs::create_directories("third_party/rcheevos");
  fs::copy_file(mock, "third_party/rcheevos/libomnicon_rcheevos.so");
  assert(setenv("HOME", (root / "home").c_str(), 1) == 0);
  const std::string path = (root / "bin").string() + ":" + getenv("PATH");
  assert(setenv("PATH", path.c_str(), 1) == 0);

  std::ofstream("bin/curl") << R"SH(#!/bin/sh
case "$*" in *testsecret*) exit 7;; esac
input=$(cat)
case "$input" in
  *API_GetUserProfile*)
    if [ -f invalid-user ]; then printf '{}'; else printf '{"User":"testuser"}'; fi ;;
  *API_GetUserCompletionProgress*)
    if [ -f bad-response ]; then printf '{}'; exit 0; fi
    case "$input" in
      *'o=2'*) printf '{"Total":3,"Results":[{"GameID":128,"MaxPossible":0,"NumAwarded":0}]}' ;;
      *'o=1'*) printf '{"Total":3,"Results":[{"GameID":124,"MaxPossible":10,"NumAwarded":0}]}' ;;
      *) printf '{"Total":3,"Results":[{"GameID":123,"MaxPossible":4,"NumAwarded":3}]}' ;;
    esac ;;
  *API_GetGameList*)
    echo list >> calls.txt
    printf '[{"ID":123,"NumAchievements":4,"Hashes":["aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"]},{"ID":125,"NumAchievements":5,"Hashes":["bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"]},{"ID":126,"NumAchievements":3,"Hashes":["cccccccccccccccccccccccccccccccc"]},{"ID":127,"NumAchievements":3,"Hashes":["cccccccccccccccccccccccccccccccc"]},{"ID":128,"NumAchievements":3,"Hashes":["dddddddddddddddddddddddddddddddd"]}]' ;;
  *) exit 8 ;;
esac
)SH";
  assert(chmod("bin/curl", 0700) == 0);
  std::vector<GameEntry> games(4);
  const char *names[] = {"one.nes", "two.nes", "ambiguous.nes", "zero.nes"};
  for (int i = 0; i < 4; ++i) {
    std::ofstream(names[i]) << "rom";
    games[i].romPath = names[i];
    games[i].system = SystemType::NES;
  }
  auto result = fetchRetroAchievementProgress(games, nullptr);
  assert(!result.error.empty());
  std::ofstream("home/.omnicon/retroachievements.conf")
      << "username=testuser\napi_key=testsecret\n";
  assert(chmod("home/.omnicon/retroachievements.conf", 0600) == 0);
  result = fetchRetroAchievementProgress(games, nullptr);
  assert(result.error.empty());
  assert(result.games.size() == 2);
  assert(result.games[0].romPath == "one.nes" && result.games[0].percent == 75);
  assert(result.games[1].romPath == "two.nes" && result.games[1].percent == 0);

  result = fetchRetroAchievementProgress(games, nullptr);
  assert(result.error.empty() && result.games.size() == 2);
  std::ifstream calls("calls.txt");
  std::string line;
  assert(std::getline(calls, line) && line == "list");
  assert(!std::getline(calls, line));

  std::vector<GameEntry> arcadeGames(3);
  const SystemType arcadeSystems[] = {SystemType::IGS_PGM,
                                      SystemType::SegaSystem16,
                                      SystemType::SegaSystem32};
  for (std::size_t i = 0; i < arcadeGames.size(); ++i) {
    arcadeGames[i].system = arcadeSystems[i];
    arcadeGames[i].romPath = "one.zip";
  }
  std::ofstream("one.zip") << "arcade romset";
  result = fetchRetroAchievementProgress(arcadeGames, nullptr);
  assert(result.error.empty() && result.games.size() == arcadeGames.size());
  for (std::size_t i = 0; i < arcadeGames.size(); ++i) {
    assert(result.games[i].system == arcadeSystems[i]);
    assert(result.games[i].percent == 75);
  }

  std::ofstream("bad-response") << "bad";
  result = fetchRetroAchievementProgress(games, nullptr);
  assert(!result.error.empty() && result.games.empty());
  fs::remove("bad-response");
  std::ofstream("invalid-user") << "bad";
  result = fetchRetroAchievementProgress(games, nullptr);
  assert(!result.error.empty() && result.games.empty());
  assert(chmod("home/.omnicon/retroachievements.conf", 0644) == 0);
  result = fetchRetroAchievementProgress(games, nullptr);
  assert(result.error.find("private") != std::string::npos);
  assert(isRetroAchievementSystem(SystemType::PS1));
  assert(!isRetroAchievementSystem(SystemType::Steam));
}

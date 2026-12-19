#include "StoreCatalog.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <openssl/evp.h>
#include <openssl/sha.h>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

static std::string readFile(const fs::path &path) {
  std::ifstream file(path);
  return {std::istreambuf_iterator<char>(file),
          std::istreambuf_iterator<char>()};
}

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root = fs::absolute(argv[1]);
  fs::current_path(root);
  fs::create_directories("bin");
  setenv("HOME", root.c_str(), 1);
  const std::string path = (root / "bin").string() + ":" + getenv("PATH");
  setenv("PATH", path.c_str(), 1);
  unsetenv("OMNICON_ITCH_CLIENT_ID");

  std::ofstream("bin/curl") << R"SH(#!/bin/sh
printf '%s\n' "$*" >> arguments.txt
while [ "$#" -gt 0 ]; do
  if [ "$1" = "-K" ]; then shift; config=$1; fi
  shift
done
test "$(stat -c %a "$config")" = 600 || exit 1
printf '%s\n' "$config" > config-path.txt
cp "$config" request.txt
url=$(sed -n 's/^url = "\(.*\)"$/\1/p' "$config")
case "$url" in
  https://api.itch.io/oauth/token) response=token ;;
  https://api.itch.io/profile/owned-keys?per_page=500\&page=*)
    response=page${url##*=}
    grep -q 'header = "Authorization: Bearer fixture_token"' "$config" || exit 1
    ;;
  *) exit 1 ;;
esac
cat "$response.json"
printf '\n%s' "$(cat "$response.status")"
)SH";
  fs::permissions("bin/curl", fs::perms::owner_all);
  std::ofstream("token.json")
      << R"({"access_token":"fixture_token","token_type":"bearer","scope":"profile:owned"})";
  std::ofstream("token.status") << "200";
  std::ofstream("page1.json") << R"({"page":1,"owned_keys":[
    {"game":{"id":3,"title":"Zulu","classification":"game",
             "url":"https://studio.itch.io/zulu",
             "cover_url":"https://img.itch.zone/cover.jpg"}},
    {"game":{"id":3,"title":"Zulu","classification":"game",
             "url":"https://studio.itch.io/zulu"}}
  ]})";
  std::ofstream("page2.json") << R"({"page":2,"owned_keys":[
    {"game":{"id":4,"title":"Alpha","classification":"game",
             "url":"http://studio.itch.io/alpha"}},
    {"game":{"id":5,"title":"Tool","classification":"tool",
             "url":"https://studio.itch.io/tool"}}
  ]})";
  std::ofstream("page3.json") << R"({"page":3,"owned_keys":[]})";
  for (int i = 1; i <= 3; ++i)
    std::ofstream("page" + std::to_string(i) + ".status") << "200";

  store::ItchAuthorization auth, second;
  std::string error;
  assert(!store::beginItchAuthorization(auth, error) && !error.empty());
  assert(!store::itchSignedIn());
  assert(store::loadItchOwned(error, nullptr).empty() && !error.empty());
  setenv("OMNICON_ITCH_CLIENT_ID", "fixture_client", 1);
  assert(store::beginItchAuthorization(auth, error));
  assert(store::beginItchAuthorization(second, error));
  assert(auth.verifier.size() == 43 && auth.verifier != second.verifier);
  assert(auth.url.find("scope=profile%3Aowned") != std::string::npos);
  assert(auth.url.find("code_challenge_method=S256") != std::string::npos);
  assert(auth.url.find(auth.verifier) == std::string::npos);
  unsigned char digest[SHA256_DIGEST_LENGTH];
  SHA256(reinterpret_cast<const unsigned char *>(auth.verifier.data()),
         auth.verifier.size(), digest);
  unsigned char encoded[45];
  const int length = EVP_EncodeBlock(encoded, digest, sizeof(digest));
  std::string challenge(reinterpret_cast<const char *>(encoded),
                        static_cast<size_t>(length));
  for (char &ch : challenge) {
    if (ch == '+')
      ch = '-';
    else if (ch == '/')
      ch = '_';
  }
  while (challenge.back() == '=')
    challenge.pop_back();
  assert(auth.url.find("code_challenge=" + challenge) != std::string::npos);
  assert(!store::completeItchAuthorization(auth, "bad\ncode", error));
  assert(store::completeItchAuthorization(auth, "fixture_code", error));
  assert(error.empty() && store::itchSignedIn());
  const std::string request = readFile("request.txt");
  assert(request.find("grant_type=authorization_code") != std::string::npos);
  assert(request.find("code_verifier=" + auth.verifier) != std::string::npos);
  assert(request.find("code=fixture_code") != std::string::npos);
  assert(readFile("arguments.txt").find(auth.verifier) == std::string::npos);
  assert(readFile("arguments.txt").find("fixture_token") == std::string::npos);
  struct stat tokenInfo{};
  assert(stat((root / ".omnicon/itch_token").c_str(), &tokenInfo) == 0);
  assert((tokenInfo.st_mode & 0777) == 0600);

  auto games = store::loadItchOwned(error, nullptr);
  assert(error.empty() && games.size() == 2);
  assert(games[0].displayName == "Alpha" && games[0].romPath == "4");
  assert(games[0].storeUrl == "https://studio.itch.io/alpha");
  assert(games[0].downloadUrl.empty() && store::isItchOwned(games[0]));
  assert(store::remoteCoverPath(games[1], "covers") == "covers/itch/3.jpg");
  assert(readFile("request.txt").find("page=3") != std::string::npos);
  std::string configPath = readFile("config-path.txt");
  configPath.pop_back();
  assert(!fs::exists(configPath));

  std::ofstream("page2.status") << "401";
  bool signInRequired = false;
  assert(store::loadItchOwned(error, nullptr, &signInRequired).empty() &&
         signInRequired);
  assert(error.find("sign in again") != std::string::npos);
  std::ofstream("page2.status") << "429";
  assert(store::loadItchOwned(error, nullptr, &signInRequired).empty() &&
         !signInRequired && error.find("rate limit") != std::string::npos);
  std::ofstream("page2.status") << "200";
  std::ofstream("page2.json")
      << R"({"page":2,"owned_keys":[{"game":{"id":4,"title":"Unsafe",
          "classification":"game","url":"https://example.test/evil"}}]})";
  assert(store::loadItchOwned(error, nullptr).empty() && !error.empty());
  std::ofstream("page1.json") << R"({"page":1,"owned_keys":[]})";
  assert(store::loadItchOwned(error, nullptr).empty() && error.empty());
  std::atomic<bool> cancel{true};
  assert(store::loadItchOwned(error, &cancel).empty() && !error.empty());
  std::ofstream("token.status") << "400";
  assert(!store::completeItchAuthorization(auth, "expired_code", error));
  assert(readFile(".omnicon/itch_token") == "fixture_token");
  std::ofstream("token.status") << "200";
  std::ofstream("token.json")
      << R"({"access_token":"wrong_scope","token_type":"bearer","scope":"profile:me"})";
  assert(!store::completeItchAuthorization(auth, "fixture_code", error));
  assert(readFile(".omnicon/itch_token") == "fixture_token");
  fs::permissions(".omnicon/itch_token",
                  fs::perms::owner_all | fs::perms::group_read);
  assert(!store::itchSignedIn());
}

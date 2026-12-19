#include "StoreCatalog.hpp"
#include "GameLibrary.hpp"
#include "Json.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <openssl/sha.h>
#include <regex>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;
using omnicon_json::JsonParser;
using omnicon_json::JsonValue;

namespace store {
namespace {

std::string shellQuote(const std::string &value) {
  std::string quoted = "'";
  for (char c : value)
    quoted += c == '\'' ? std::string("'\"'\"'") : std::string(1, c);
  return quoted + "'";
}

std::string homeDir() {
  const char *home = std::getenv("HOME");
  return home ? home : "";
}

std::string expandHome(const std::string &path) {
  if (path.rfind("~/", 0) == 0 && !homeDir().empty())
    return homeDir() + path.substr(1);
  return path;
}

bool runCapture(const std::string &command, std::string &out) {
  out.clear();
  FILE *pipe = popen(command.c_str(), "r");
  if (!pipe)
    return false;
  char buf[65536];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), pipe)) > 0)
    out.append(buf, n);
  return pclose(pipe) == 0;
}

// Escapes a value for a double-quoted curl config string.
std::string curlConfigString(const std::string &value) {
  std::string escaped;
  for (char c : value) {
    if (c == '"' || c == '\\')
      escaped += '\\';
    escaped += c;
  }
  return "\"" + escaped + "\"";
}

// Writes a private curl config so API keys never appear on a command line.
std::string writeCurlConfig(const std::string &body) {
  char path[] = "/tmp/omnicon_curl_XXXXXX";
  const int fd = mkstemp(path);
  if (fd < 0)
    return "";
  fchmod(fd, 0600);
  const ssize_t written = write(fd, body.data(), body.size());
  close(fd);
  if (written != static_cast<ssize_t>(body.size())) {
    unlink(path);
    return "";
  }
  return path;
}

// Fetches url; returns the HTTP status (0 on transport failure).
int fetch(const std::string &url, const std::string &header, std::string &body,
          int timeoutSeconds = 60, const std::string &form = "",
          bool followRedirects = true) {
  body.clear();
  std::string config = "url = " + curlConfigString(url) + "\n";
  if (!header.empty())
    config += "header = " + curlConfigString(header) + "\n";
  if (!form.empty())
    config += "request = \"POST\"\ndata = " + curlConfigString(form) + "\n";
  const std::string file = writeCurlConfig(config);
  if (file.empty())
    return 0;
  std::string out;
  runCapture(
      "curl " +
          std::string(followRedirects ? "--location " : "--proto '=https' ") +
          "--silent --show-error --max-time " + std::to_string(timeoutSeconds) +
          " --write-out '\\n%{http_code}' -K " + shellQuote(file) +
          " 2>/dev/null",
      out);
  unlink(file.c_str());
  const size_t nl = out.rfind('\n');
  if (nl == std::string::npos)
    return 0;
  const int status = std::atoi(out.c_str() + nl + 1);
  body = out.substr(0, nl);
  return status;
}

std::string urlEncode(const std::string &value) {
  static const char *hex = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : value) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += static_cast<char>(c);
    } else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 15];
    }
  }
  return out;
}

bool safeId(const std::string &value) {
  return !value.empty() && value.size() <= 128 &&
         std::all_of(value.begin(), value.end(), [](unsigned char c) {
           return std::isalnum(c) || c == '-' || c == '_' || c == '.';
         });
}

std::string stringField(const JsonValue &object, const char *key) {
  const JsonValue *value = object.find(key);
  return value && value->kind == JsonValue::Kind::String ? value->str : "";
}

std::string cleanText(std::string text) {
  for (char &c : text)
    if (c == '\t' || c == '\n' || c == '\r')
      c = ' ';
  return text;
}

// Picks the best portrait image from Epic keyImages, asking Epic's CDN for a
// cover-sized copy instead of the full-resolution original.
std::string pickEpicImage(const JsonValue *images) {
  if (!images || images->kind != JsonValue::Kind::Array)
    return "";
  for (const char *type :
       {"DieselGameBoxTall", "OfferImageTall", "DieselStoreFrontTall",
        "Thumbnail", "DieselGameBox", "OfferImageWide"}) {
    for (const JsonValue &image : images->array) {
      if (stringField(image, "type") != type)
        continue;
      const std::string url = stringField(image, "url");
      if (url.rfind("https://", 0) != 0)
        continue;
      return url.find('?') == std::string::npos ? url + "?h=340&w=260&resize=1"
                                                : url;
    }
  }
  return "";
}

void sortByTitle(std::vector<GameEntry> &games) {
  auto lower = [](std::string s) {
    for (char &c : s)
      c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
  };
  std::vector<std::pair<std::string, size_t>> keys;
  keys.reserve(games.size());
  for (size_t i = 0; i < games.size(); ++i)
    keys.emplace_back(lower(games[i].displayName), i);
  std::stable_sort(keys.begin(), keys.end());
  std::vector<GameEntry> sorted;
  sorted.reserve(games.size());
  for (const auto &key : keys)
    sorted.push_back(std::move(games[key.second]));
  games = std::move(sorted);
}

std::string legendaryConfigDir() {
  if (const char *path = std::getenv("LEGENDARY_CONFIG_PATH"); path && *path)
    return path;
  if (const char *xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
    return std::string(xdg) + "/legendary";
  return homeDir().empty() ? "" : homeDir() + "/.config/legendary";
}

} // namespace

// ── Process helpers ──────────────────────────────────────────────────────────

bool runningInWSL() {
  std::ifstream version("/proc/version");
  std::string line;
  return std::getline(version, line) &&
         (line.find("Microsoft") != std::string::npos ||
          line.find("microsoft") != std::string::npos);
}

bool commandOnPath(const std::string &name) {
  if (name.find('/') != std::string::npos)
    return access(name.c_str(), X_OK) == 0;
  const char *path = std::getenv("PATH");
  std::stringstream dirs(path ? path : "");
  std::string dir;
  while (std::getline(dirs, dir, ':'))
    if (!dir.empty() && access((dir + "/" + name).c_str(), X_OK) == 0)
      return true;
  return false;
}

// ── Epic owned library (Legendary) ───────────────────────────────────────────

std::string legendaryCommand() {
  if (const char *env = std::getenv("OMNICON_LEGENDARY"); env && *env)
    return commandOnPath(env) ? env : "";
  if (commandOnPath("legendary"))
    return "legendary";
  const std::string venv =
      homeDir() + "/.local/share/omnicon/legendary-venv/bin/legendary";
  return !homeDir().empty() && access(venv.c_str(), X_OK) == 0 ? venv : "";
}

bool epicSignedIn() {
  const std::string dir = legendaryConfigDir();
  std::error_code ec;
  return !dir.empty() && fs::is_regular_file(dir + "/user.json", ec);
}

std::string extractEpicAuthCode(const std::string &text) {
  static const std::regex jsonCode(
      R"re("authorizationCode"\s*:\s*"([A-Za-z0-9]{8,128})")re");
  static const std::regex urlCode(R"re([?&]code=([A-Za-z0-9]{8,128}))re");
  static const std::regex bareCode(R"re(\s*([A-Za-z0-9]{16,128})\s*)re");
  std::smatch match;
  if (std::regex_search(text, match, jsonCode) ||
      std::regex_search(text, match, urlCode) ||
      std::regex_match(text, match, bareCode))
    return match[1].str();
  return "";
}

bool epicSignIn(const std::string &authCode, std::string &error) {
  error.clear();
  const std::string legendary = legendaryCommand();
  if (legendary.empty()) {
    error = "Legendary is not installed; run scripts/install_deps.sh.";
    return false;
  }
  if (!safeId(authCode)) {
    error = "That is not an Epic login code.";
    return false;
  }
  std::string out;
  const bool ok = runCapture(shellQuote(legendary) + " auth --code " +
                                 shellQuote(authCode) + " </dev/null 2>&1",
                             out);
  if (!ok || !epicSignedIn()) {
    error = "Epic sign-in failed; the code may have expired. Log in again.";
    return false;
  }
  return true;
}

std::vector<GameEntry> loadEpicOwned(std::string &error) {
  error.clear();
  std::vector<GameEntry> games;
  const std::string legendary = legendaryCommand();
  if (legendary.empty()) {
    error = "Legendary is not installed.";
    return games;
  }
  std::string json;
  if (!runCapture(shellQuote(legendary) + " list --json </dev/null 2>/dev/null",
                  json)) {
    error = "Could not load the Epic library; check that Legendary is signed "
            "in.";
    return games;
  }
  JsonValue root;
  if (!JsonParser(json).parse(root) || root.kind != JsonValue::Kind::Array) {
    error = "Legendary returned an invalid Epic library.";
    return games;
  }
  for (const JsonValue &item : root.array) {
    const std::string app = stringField(item, "app_name");
    const JsonValue *meta = item.find("metadata");
    if (!meta)
      continue;
    const std::string ns = stringField(*meta, "namespace");
    const std::string id = stringField(*meta, "id");
    if (!safeId(app) || !safeId(ns) || !safeId(id))
      continue;
    GameEntry game;
    game.system = SystemType::EpicGames;
    game.romPath = ns + ":" + id + ":" + app;
    game.displayName = cleanText(stringField(item, "app_title"));
    if (game.displayName.empty())
      game.displayName = app;
    game.coverUrl = pickEpicImage(meta->find("keyImages"));
    games.push_back(std::move(game));
  }
  sortByTitle(games);
  return games;
}

std::string epicAppName(const std::string &romPath) {
  const size_t colon = romPath.rfind(':');
  return colon == std::string::npos ? romPath : romPath.substr(colon + 1);
}

std::string epicNamespace(const std::string &romPath) {
  const size_t colon = romPath.find(':');
  return colon == std::string::npos ? "" : romPath.substr(0, colon);
}

namespace {
constexpr const char *kItchRedirect = "urn:ietf:wg:oauth:2.0:oob";

std::string itchTokenPath() {
  return homeDir().empty() ? "" : homeDir() + "/.omnicon/itch_token";
}

bool validItchToken(const std::string &token) {
  return !token.empty() && token.size() <= 4096 &&
         std::all_of(token.begin(), token.end(), [](unsigned char c) {
           return std::isalnum(c) || c == '-' || c == '_' || c == '.' ||
                  c == '~' || c == '+' || c == '/' || c == '=';
         });
}

std::string readItchToken() {
  const std::string path = itchTokenPath();
  const int fd = path.empty() ? -1 : open(path.c_str(), O_RDONLY | O_NOFOLLOW);
  if (fd < 0)
    return "";
  struct stat info{};
  std::string token;
  if (fstat(fd, &info) == 0 && S_ISREG(info.st_mode) &&
      info.st_uid == geteuid() && (info.st_mode & 077) == 0 &&
      info.st_size > 0 && info.st_size <= 4096) {
    token.resize(static_cast<size_t>(info.st_size));
    if (read(fd, token.data(), token.size()) !=
        static_cast<ssize_t>(token.size()))
      token.clear();
  }
  close(fd);
  if (!validItchToken(token))
    token.clear();
  return token;
}

bool saveItchToken(const std::string &token, std::string &error) {
  const std::string path = itchTokenPath();
  if (path.empty()) {
    error = "HOME is unset; cannot save itch.io authorization.";
    return false;
  }
  std::error_code ec;
  fs::create_directories(fs::path(path).parent_path(), ec);
  if (ec) {
    error = "Cannot create itch.io settings directory: " + ec.message();
    return false;
  }
  std::string temp = path + ".XXXXXX";
  const int fd = mkstemp(temp.data());
  if (fd < 0) {
    error = "Cannot create private itch.io token file.";
    return false;
  }
  bool ok = fchmod(fd, 0600) == 0 && write(fd, token.data(), token.size()) ==
                                         static_cast<ssize_t>(token.size());
  if (close(fd) != 0)
    ok = false;
  if (ok)
    ok = rename(temp.c_str(), path.c_str()) == 0;
  if (!ok) {
    error = "Cannot save private itch.io token file.";
    if (unlink(temp.c_str()) != 0)
      std::cerr << "[itch.io] Could not remove temporary token file.\n";
  }
  return ok;
}

std::string base64Url(const unsigned char *data, size_t size) {
  static constexpr char alphabet[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  std::string result;
  unsigned int bits = 0;
  int count = 0;
  for (size_t i = 0; i < size; ++i) {
    bits = (bits << 8) | data[i];
    count += 8;
    while (count >= 6) {
      count -= 6;
      result += alphabet[(bits >> count) & 63];
    }
  }
  if (count)
    result += alphabet[(bits << (6 - count)) & 63];
  return result;
}

bool itchResponse(int status, const std::string &body, JsonValue &root,
                  std::string &error) {
  if (status != 200) {
    error =
        status == 401 || status == 403
            ? "itch.io authorization is invalid or lacks profile:owned; "
              "sign in again."
        : status == 429 ? "itch.io rate limit reached; try refreshing later."
        : status == 0
            ? "Cannot reach itch.io; check your connection."
            : "itch.io request failed (HTTP " + std::to_string(status) + ").";
    return false;
  }
  if (!JsonParser(body).parse(root) || root.kind != JsonValue::Kind::Object) {
    error = "itch.io returned an invalid response.";
    return false;
  }
  if (root.find("errors") || root.find("error")) {
    error = "itch.io rejected the request; sign in again or retry later.";
    return false;
  }
  return true;
}
} // namespace

bool isItchGameUrl(const std::string &url) {
  static const std::regex gameUrl(
      R"(^https://[A-Za-z0-9-]+\.itch\.io/[A-Za-z0-9_/-]+$)");
  return std::regex_match(url, gameUrl);
}

bool isItchOwned(const GameEntry &game) {
  return game.system == SystemType::ItchStore && !game.romPath.empty() &&
         std::all_of(game.romPath.begin(), game.romPath.end(),
                     [](unsigned char c) { return std::isdigit(c) != 0; });
}

bool itchSignedIn() { return !readItchToken().empty(); }

bool beginItchAuthorization(ItchAuthorization &authorization,
                            std::string &error) {
  authorization = {};
  error.clear();
  const char *client = std::getenv("OMNICON_ITCH_CLIENT_ID");
  if (!client || !safeId(client)) {
    error = "Register an OmniCon OAuth app at itch.io/user/settings/oauth-apps "
            "and set OMNICON_ITCH_CLIENT_ID (public application ID).";
    return false;
  }
  unsigned char random[32];
  std::ifstream entropy("/dev/urandom", std::ios::binary);
  if (!entropy.read(reinterpret_cast<char *>(random), sizeof(random))) {
    error = "Could not generate secure itch.io authorization randomness.";
    return false;
  }
  authorization.clientId = client;
  authorization.verifier = base64Url(random, sizeof(random));
  unsigned char digest[SHA256_DIGEST_LENGTH];
  SHA256(reinterpret_cast<const unsigned char *>(authorization.verifier.data()),
         authorization.verifier.size(), digest);
  authorization.url =
      "https://itch.io/user/oauth?client_id=" + urlEncode(client) +
      "&scope=profile%3Aowned&redirect_uri=" + urlEncode(kItchRedirect) +
      "&response_type=code&code_challenge_method=S256&code_challenge=" +
      base64Url(digest, sizeof(digest));
  return true;
}

bool completeItchAuthorization(const ItchAuthorization &authorization,
                               const std::string &code, std::string &error) {
  error.clear();
  if (!safeId(authorization.clientId) || authorization.verifier.size() != 43 ||
      code.empty() || code.size() > 4096 ||
      !std::all_of(code.begin(), code.end(),
                   [](unsigned char c) { return c > 32 && c < 127; })) {
    error = "Copy the itch.io authorization code, then paste it within ten "
            "minutes of starting sign-in.";
    return false;
  }
  std::string body;
  const int status =
      fetch("https://api.itch.io/oauth/token", "", body, 30,
            "grant_type=authorization_code&client_id=" +
                urlEncode(authorization.clientId) +
                "&redirect_uri=" + urlEncode(kItchRedirect) +
                "&code_verifier=" + urlEncode(authorization.verifier) +
                "&code=" + urlEncode(code),
            false);
  JsonValue root;
  if (!itchResponse(status, body, root, error)) {
    if (status == 400)
      error = "itch.io rejected the authorization code or app settings; start "
              "sign-in again and copy a fresh code.";
    return false;
  }
  const std::string token = stringField(root, "access_token");
  const std::string type = stringField(root, "token_type");
  std::istringstream scopes(stringField(root, "scope"));
  std::string scope;
  bool ownedScope = false;
  while (scopes >> scope)
    ownedScope = ownedScope || scope == "profile:owned" || scope == "profile";
  if (!validItchToken(token) || (type != "bearer" && type != "Bearer") ||
      !ownedScope) {
    error = "itch.io did not grant a valid profile:owned authorization.";
    return false;
  }
  return saveItchToken(token, error);
}

std::vector<GameEntry> loadItchOwned(std::string &error,
<<<<<<< Updated upstream
                                     const std::atomic<bool> *cancel) {
=======
                                   const std::atomic<bool> *cancel,
                                   bool *signInRequired) {
>>>>>>> Stashed changes
  error.clear();
  if (signInRequired)
    *signInRequired = false;
  const std::string token = readItchToken();
  if (token.empty()) {
    if (signInRequired)
      *signInRequired = true;
    error = "Sign in to itch.io. Existing tokens must be private (chmod 600 "
            "~/.omnicon/itch_token).";
    return {};
  }
  std::vector<GameEntry> games;
  std::set<std::string> ids;
  for (int page = 1; page <= 10000; ++page) {
    if (cancel && cancel->load()) {
      error = "itch.io library loading cancelled.";
      return {};
    }
    std::string body;
    const int status =
        fetch("https://api.itch.io/profile/owned-keys?per_page=500&page=" +
                  std::to_string(page),
              "Authorization: Bearer " + token, body, 30, "", false);
    JsonValue root;
    if (!itchResponse(status, body, root, error)) {
      if (signInRequired)
        *signInRequired = status == 401 || status == 403;
      return {};
    }
    const JsonValue *returnedPage = root.find("page");
    if (!returnedPage || returnedPage->kind != JsonValue::Kind::Number ||
        returnedPage->number != page) {
      error = "itch.io returned an unexpected library page.";
      return {};
    }
    const JsonValue *keys = root.find("owned_keys");
    if (!keys || keys->kind != JsonValue::Kind::Array) {
      error = "itch.io returned an invalid owned-game list.";
      return {};
    }
    if (keys->array.empty()) {
      sortByTitle(games);
      return games;
    }
    for (const auto &key : keys->array) {
      const JsonValue *game = key.find("game");
      const JsonValue *id = game ? game->find("id") : nullptr;
      if (!id || id->kind != JsonValue::Kind::Number || id->number < 1 ||
          id->number > 9007199254740991.0 ||
          std::floor(id->number) != id->number) {
        error = "itch.io returned a game without a valid ID.";
        return {};
      }
      const std::string classification = stringField(*game, "classification");
      if (classification != "game")
        continue;
      GameEntry entry;
      entry.system = SystemType::ItchStore;
      entry.romPath = std::to_string(static_cast<long long>(id->number));
      entry.displayName = cleanText(stringField(*game, "title"));
      entry.storeUrl = stringField(*game, "url");
      if (entry.storeUrl.rfind("http://", 0) == 0)
        entry.storeUrl.replace(0, 7, "https://");
      if (entry.displayName.empty() || !isItchGameUrl(entry.storeUrl)) {
        error = "itch.io returned a game with an invalid title or page URL.";
        return {};
      }
      entry.coverUrl = stringField(*game, "cover_url");
      if (entry.coverUrl.rfind("http://", 0) == 0)
        entry.coverUrl.replace(0, 7, "https://");
      if (entry.coverUrl.rfind("https://img.itch.zone/", 0) != 0 &&
          entry.coverUrl.rfind("https://img.itch.io/", 0) != 0)
        entry.coverUrl.clear();
      if (ids.insert(entry.romPath).second)
        games.push_back(std::move(entry));
    }
  }
  error = "itch.io pagination did not finish; library was not replaced.";
  return {};
}

// ── Catalog cache ────────────────────────────────────────────────────────────

std::vector<GameEntry> readCatalogCache(const std::string &file,
                                        SystemType system, double &ageHours) {
  std::vector<GameEntry> games;
  ageHours = 1e9;
  struct stat info{};
  if (stat(file.c_str(), &info) != 0)
    return games;
  ageHours = std::difftime(std::time(nullptr), info.st_mtime) / 3600.0;
  std::ifstream in(file);
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#')
      continue;
    const size_t a = line.find('\t');
    const size_t b = a == std::string::npos ? a : line.find('\t', a + 1);
    if (b == std::string::npos)
      continue;
    GameEntry game;
    game.system = system;
    game.romPath = line.substr(0, a);
    game.displayName = line.substr(a + 1, b - a - 1);
    game.coverUrl = line.substr(b + 1);
    if (!game.romPath.empty() && !game.displayName.empty())
      games.push_back(std::move(game));
  }
  return games;
}

bool writeCatalogCache(const std::string &file,
                       const std::vector<GameEntry> &games) {
  std::error_code ec;
  const fs::path path(file);
  if (path.has_parent_path())
    fs::create_directories(path.parent_path(), ec);
  const std::string tmp = file + ".tmp";
  {
    std::ofstream out(tmp, std::ios::trunc);
    if (!out)
      return false;
    out << "# OmniCon store catalog: romPath<TAB>title<TAB>coverUrl\n";
    for (const GameEntry &game : games)
      out << game.romPath << '\t' << cleanText(game.displayName) << '\t'
          << game.coverUrl << '\n';
    if (!out.flush())
      return false;
  }
  fs::rename(tmp, file, ec);
  return !ec;
}

// ── Steam catalog ────────────────────────────────────────────────────────────

std::vector<GameEntry> fetchSteamCatalog(const std::string &apiKey,
                                         std::string &error,
                                         const std::atomic<bool> *cancel,
                                         std::atomic<size_t> *progress) {
  error.clear();
  std::vector<GameEntry> games;
  std::string lastAppId;
  for (int page = 0; page < 20; ++page) {
    if (cancel && cancel->load())
      break;
    std::string url =
        "https://api.steampowered.com/IStoreService/GetAppList/v1/?key=" +
        apiKey +
        "&include_games=true&include_dlc=false&include_software=false"
        "&include_videos=false&include_hardware=false&max_results=50000";
    if (!lastAppId.empty())
      url += "&last_appid=" + lastAppId;
    std::string body;
    const int status = fetch(url, "", body, 90);
    JsonValue root;
    const JsonValue *response = nullptr;
    if (status == 200 && JsonParser(body).parse(root))
      response = root.find("response");
    if (!response) {
      error = status == 401 || status == 403
                  ? "Steam rejected the API key."
                  : "Could not download the Steam catalog (HTTP " +
                        std::to_string(status) + ").";
      break;
    }
    const JsonValue *apps = response->find("apps");
    if (apps && apps->kind == JsonValue::Kind::Array) {
      for (const JsonValue &app : apps->array) {
        const JsonValue *appid = app.find("appid");
        const std::string name = cleanText(stringField(app, "name"));
        if (!appid || appid->kind != JsonValue::Kind::Number ||
            appid->number < 1 || appid->number > 4294967295.0 ||
            std::floor(appid->number) != appid->number || name.empty())
          continue;
        GameEntry game;
        game.system = SystemType::SteamStore;
        game.romPath = std::to_string(static_cast<uint32_t>(appid->number));
        game.displayName = name;
        games.push_back(std::move(game));
      }
    }
    if (progress)
      progress->store(games.size());
    const JsonValue *more = response->find("have_more_results");
    const JsonValue *last = response->find("last_appid");
    if (!more || more->kind != JsonValue::Kind::Bool || !more->boolean ||
        !last || last->kind != JsonValue::Kind::Number)
      break;
    lastAppId = std::to_string(static_cast<uint32_t>(last->number));
  }
  sortByTitle(games);
  return games;
}

// ── Epic catalog ─────────────────────────────────────────────────────────────

std::string readEpicCatalogKey(const std::string &credFile) {
  std::ifstream in(expandHome(credFile));
  std::string line;
  while (std::getline(in, line)) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos)
      continue;
    auto trim = [](std::string s) {
      const char *ws = " \t\r\n";
      const size_t a = s.find_first_not_of(ws);
      if (a == std::string::npos)
        return std::string();
      return s.substr(a, s.find_last_not_of(ws) - a + 1);
    };
    if (trim(line.substr(0, eq)) == "egdata_api_key") {
      const std::string key = trim(line.substr(eq + 1));
      return safeId(key) ? key : "";
    }
  }
  return "";
}

std::vector<GameEntry> fetchEpicCatalog(const std::string &apiKey,
                                        std::string &error,
                                        const std::atomic<bool> *cancel,
                                        std::atomic<size_t> *progress) {
  error.clear();
  std::vector<GameEntry> games;
  std::string cursor;
  for (int page = 0; page < 300; ++page) {
    if (cancel && cancel->load())
      break;
    std::string url = "https://api.egdata.app/v1/search?offerType=BASE_GAME"
                      "&fields=card&limit=100";
    if (!cursor.empty())
      url += "&cursor=" + urlEncode(cursor);
    std::string body;
    const int status = fetch(url, "X-API-Key: " + apiKey, body);
    JsonValue root;
    const JsonValue *data = nullptr;
    if (status == 200 && JsonParser(body).parse(root))
      data = root.find("data");
    if (!data || data->kind != JsonValue::Kind::Array) {
      error = status == 401 || status == 403
                  ? "egdata.app rejected the API key in ~/.omnicon/epic.conf."
              : status == 429
                  ? "egdata.app rate limit reached; try again later."
                  : "Could not download the Epic catalog (HTTP " +
                        std::to_string(status) + ").";
      break;
    }
    for (const JsonValue &offer : data->array) {
      const std::string ns = stringField(offer, "namespace");
      const std::string id = stringField(offer, "id");
      const std::string title = cleanText(stringField(offer, "title"));
      if (!safeId(ns) || !safeId(id) || title.empty())
        continue;
      GameEntry game;
      game.system = SystemType::EpicStore;
      game.romPath = ns + ":" + id;
      game.displayName = title;
      game.coverUrl = pickEpicImage(offer.find("keyImages"));
      games.push_back(std::move(game));
    }
    if (progress)
      progress->store(games.size());
    const JsonValue *meta = root.find("meta");
    const JsonValue *pagination = meta ? meta->find("pagination") : nullptr;
    const JsonValue *more = pagination ? pagination->find("hasMore") : nullptr;
    cursor = pagination ? stringField(*pagination, "nextCursor") : "";
    if (!more || more->kind != JsonValue::Kind::Bool || !more->boolean ||
        cursor.empty())
      break;
  }
  sortByTitle(games);
  return games;
}

std::string epicStoreUrl(const GameEntry &game, const std::string &apiKey) {
  const size_t colon = game.romPath.find(':');
  const std::string offerId =
      colon == std::string::npos ? "" : game.romPath.substr(colon + 1);
  if (!apiKey.empty() && safeId(offerId)) {
    std::string body;
    JsonValue root;
    if (fetch("https://api.egdata.app/v1/offers/" + offerId,
              "X-API-Key: " + apiKey, body, 15) == 200 &&
        JsonParser(body).parse(root)) {
      const JsonValue *offer = root.find("data");
      if (!offer || offer->kind != JsonValue::Kind::Object)
        offer = &root;
      std::string slug;
      if (const JsonValue *mappings = offer->find("offerMappings");
          mappings && mappings->kind == JsonValue::Kind::Array)
        for (const JsonValue &mapping : mappings->array)
          if (stringField(mapping, "pageType") == "productHome")
            slug = stringField(mapping, "pageSlug");
      if (slug.empty())
        slug = stringField(*offer, "productSlug");
      const size_t home = slug.find("/home");
      if (home != std::string::npos)
        slug.erase(home);
      if (safeId(slug))
        return "https://store.epicgames.com/p/" + slug;
    }
  }
  return "https://store.epicgames.com/browse?q=" + urlEncode(game.displayName);
}

// ── Remote cover art ─────────────────────────────────────────────────────────

std::string remoteCoverPath(const GameEntry &game,
                            const std::string &coversDir) {
  if (isItchOwned(game) && !game.coverUrl.empty())
    return coversDir + "/itch/" + game.romPath + ".jpg";
  if (game.system == SystemType::Steam ||
      game.system == SystemType::SteamStore) {
    const bool numeric =
        !game.romPath.empty() && game.romPath.size() <= 10 &&
        std::all_of(game.romPath.begin(), game.romPath.end(),
                    [](unsigned char c) { return std::isdigit(c) != 0; });
    return numeric ? coversDir + "/steam/" + game.romPath + ".jpg" : "";
  }
  if ((game.system == SystemType::EpicGames ||
       game.system == SystemType::EpicStore) &&
      !game.coverUrl.empty()) {
    std::string key = game.romPath;
    for (char &c : key)
      if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_')
        c = '_';
    return coversDir + "/epicgames/" +
           (game.system == SystemType::EpicStore ? "store_" : "owned_") + key +
           ".jpg";
  }
  return "";
}

std::vector<std::string> remoteCoverUrls(const GameEntry &game) {
  if (game.system == SystemType::Steam ||
      game.system == SystemType::SteamStore) {
    const std::string base =
        "https://cdn.akamai.steamstatic.com/steam/apps/" + game.romPath + "/";
    return {base + "library_600x900.jpg", base + "header.jpg"};
  }
  if (!game.coverUrl.empty())
    return {game.coverUrl};
  return {};
}

std::vector<CoverJob> downloadCovers(std::vector<CoverJob> jobs,
                                     const std::atomic<bool> *cancel) {
  std::vector<CoverJob> done;
  std::error_code ec;
  for (size_t attempt = 0; !jobs.empty() && attempt < 3; ++attempt) {
    if (cancel && cancel->load())
      break;
    std::string config;
    for (const CoverJob &job : jobs) {
      if (attempt >= job.urls.size())
        continue;
      fs::create_directories(fs::path(job.dest).parent_path(), ec);
      config += "url = " + curlConfigString(job.urls[attempt]) + "\n" +
                "output = " + curlConfigString(job.dest + ".part") + "\n";
    }
    if (config.empty())
      break;
    const std::string file = writeCurlConfig(config);
    if (file.empty())
      break;
    std::string out;
    runCapture("curl --parallel --parallel-max 8 --location --fail --silent "
               "--max-time 20 -K " +
                   shellQuote(file) + " 2>/dev/null",
               out);
    unlink(file.c_str());
    std::vector<CoverJob> retry;
    for (CoverJob &job : jobs) {
      const std::string part = job.dest + ".part";
      if (fs::is_regular_file(part, ec) && fs::file_size(part, ec) > 0) {
        fs::rename(part, job.dest, ec);
        if (!ec) {
          done.push_back(std::move(job));
          continue;
        }
      }
      fs::remove(part, ec);
      retry.push_back(std::move(job));
    }
    jobs = std::move(retry);
  }
  return done;
}

} // namespace store

#include "RetroAchievements.hpp"
#include "Json.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {
namespace fs = std::filesystem;
using omnicon_json::JsonParser;
using omnicon_json::JsonValue;

int consoleId(SystemType system) {
  switch (system) {
  case SystemType::SegaGenesis:
    return 1;
  case SystemType::N64:
    return 2;
  case SystemType::SNES:
  case SystemType::Satellaview:
    return 3;
  case SystemType::GameBoy:
    return 4;
  case SystemType::GBA:
    return 5;
  case SystemType::GameBoyColor:
    return 6;
  case SystemType::NES:
    return 7;
  case SystemType::PCEngine:
  case SystemType::SuperGrafx:
    return 8;
  case SystemType::SegaCD:
    return 9;
  case SystemType::Sega32X:
    return 10;
  case SystemType::SegaMasterSystem:
    return 11;
  case SystemType::PS1:
    return 12;
  case SystemType::AtariLynx:
    return 13;
  case SystemType::NeoGeoPocket:
  case SystemType::NeoGeoPocketColor:
    return 14;
  case SystemType::GameGear:
    return 15;
  case SystemType::GameCube:
    return 16;
  case SystemType::AtariJaguar:
    return 17;
  case SystemType::NDS:
    return 18;
  case SystemType::Wii:
    return 19;
  case SystemType::PS2:
    return 21;
  case SystemType::Odyssey2:
    return 23;
  case SystemType::PokemonMini:
    return 24;
  case SystemType::Atari2600:
    return 25;
  case SystemType::Arcade:
  case SystemType::CPS1:
  case SystemType::CPS2:
  case SystemType::CPS3:
  case SystemType::IGS_PGM:
  case SystemType::SegaSystem16:
  case SystemType::SegaSystem32:
  case SystemType::NeoGeoAES:
  case SystemType::NeoGeoMVS:
  case SystemType::Atomiswave:
  case SystemType::Naomi:
  case SystemType::Naomi2:
    return 27;
  case SystemType::VirtualBoy:
    return 28;
  case SystemType::SG1000:
    return 33;
  case SystemType::SegaSaturn:
    return 39;
  case SystemType::Dreamcast:
    return 40;
  case SystemType::PSP:
    return 41;
  case SystemType::Panasonic3DO:
    return 43;
  case SystemType::ColecoVision:
    return 44;
  case SystemType::Intellivision:
    return 45;
  case SystemType::Vectrex:
    return 46;
  case SystemType::PCFX:
    return 49;
  case SystemType::Atari7800:
    return 51;
  case SystemType::WonderSwan:
  case SystemType::WonderswanColor:
  case SystemType::SwanCrystal:
    return 53;
  case SystemType::NeoGeoCD:
    return 56;
  case SystemType::FairchildChannelF:
    return 57;
  case SystemType::WataraSupervision:
    return 63;
  case SystemType::PCEngineCD:
    return 76;
  case SystemType::FamicomDiskSystem:
    return 81;
  default:
    return 0;
  }
}

bool integer(const JsonValue *value, int &out) {
  if (!value || value->kind != JsonValue::Kind::Number ||
      !std::isfinite(value->number) || value->number < 0 ||
      value->number > 1000000000 || std::floor(value->number) != value->number)
    return false;
  out = static_cast<int>(value->number);
  return true;
}

std::string trim(const std::string &text) {
  const auto begin = text.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos)
    return {};
  const auto end = text.find_last_not_of(" \t\r\n");
  return text.substr(begin, end - begin + 1);
}

bool readCredentials(std::string &user, std::string &key, std::string &error) {
  const char *home = std::getenv("HOME");
  if (!home || !*home) {
    error = "HOME is not set; cannot read RetroAchievements settings.";
    return false;
  }
  const fs::path file = fs::path(home) / ".omnicon/retroachievements.conf";
  struct stat info{};
  if (stat(file.c_str(), &info) == 0 &&
      (!S_ISREG(info.st_mode) || info.st_uid != geteuid() ||
       (info.st_mode & 077) != 0)) {
    error = "RetroAchievements settings must be a private file owned by the "
            "current user (chmod 600).";
    return false;
  }
  std::ifstream in(file);
  if (!in) {
    error = "Configure ~/.omnicon/retroachievements.conf to load "
            "RetroAchievements progress.";
    return false;
  }
  std::string line;
  while (std::getline(in, line)) {
    const auto equal = line.find('=');
    if (equal == std::string::npos)
      continue;
    const auto name = trim(line.substr(0, equal));
    if (name == "username")
      user = trim(line.substr(equal + 1));
    else if (name == "api_key")
      key = trim(line.substr(equal + 1));
  }
  if (in.bad() || user.empty() || key.empty() ||
      user.find_first_of("\r\n") != std::string::npos ||
      key.find_first_of("\r\n") != std::string::npos) {
    error = "RetroAchievements settings must contain username and api_key.";
    return false;
  }
  return true;
}

std::string curlQuote(const std::string &text) {
  std::string result = "\"";
  for (const char c : text) {
    if (c == '\\' || c == '"')
      result += '\\';
    result += c;
  }
  return result + "\"";
}

bool request(const std::string &endpoint,
             const std::vector<std::pair<std::string, std::string>> &params,
             std::string &body) {
  std::string config =
      "url = " +
      curlQuote("https://retroachievements.org/API/" + endpoint + ".php") +
      "\nget\n";
  for (const auto &param : params)
    config +=
        "data-urlencode = " + curlQuote(param.first + "=" + param.second) +
        "\n";

  char path[] = "/tmp/omnicon-ra-curl-XXXXXX";
  const int input = mkstemp(path);
  if (input < 0)
    return false;
  unlink(path);
  size_t offset = 0;
  while (offset < config.size()) {
    const ssize_t count =
        write(input, config.data() + offset, config.size() - offset);
    if (count < 0 && errno == EINTR)
      continue;
    if (count <= 0) {
      close(input);
      return false;
    }
    offset += static_cast<size_t>(count);
  }
  if (lseek(input, 0, SEEK_SET) < 0) {
    close(input);
    return false;
  }
  int output[2];
  if (pipe(output) != 0) {
    close(input);
    return false;
  }
  const pid_t pid = fork();
  if (pid == 0) {
    dup2(input, STDIN_FILENO);
    dup2(output[1], STDOUT_FILENO);
    close(input);
    close(output[0]);
    close(output[1]);
    execlp("curl", "curl", "--disable", "--config", "-", "--fail", "--silent",
           "--show-error", "--compressed", "--max-time", "45",
           static_cast<char *>(nullptr));
    _exit(127);
  }
  close(input);
  close(output[1]);
  if (pid < 0) {
    close(output[0]);
    return false;
  }
  body.clear();
  char buffer[8192];
  bool ok = true;
  for (;;) {
    const ssize_t count = read(output[0], buffer, sizeof(buffer));
    if (count < 0 && errno == EINTR)
      continue;
    if (count < 0) {
      ok = false;
      break;
    }
    if (count == 0)
      break;
    if (body.size() + static_cast<size_t>(count) > 128 * 1024 * 1024) {
      ok = false;
      break;
    }
    body.append(buffer, static_cast<size_t>(count));
  }
  close(output[0]);
  int status = 0;
  pid_t waited;
  do {
    waited = waitpid(pid, &status, 0);
  } while (waited < 0 && errno == EINTR);
  return ok && waited == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool completion(const std::string &user, const std::string &key,
                const std::atomic<bool> *cancel, std::map<int, int> &progress) {
  if (cancel && cancel->load())
    return false;
  std::string profileBody;
  JsonValue profile;
  if (!request("API_GetUserProfile", {{"y", key}, {"u", user}}, profileBody) ||
      !JsonParser(profileBody).parse(profile))
    return false;
  const auto *profileUser = profile.find("User");
  if (!profileUser || profileUser->kind != JsonValue::Kind::String ||
      profileUser->str.empty())
    return false;
  int offset = 0;
  while (!cancel || !cancel->load()) {
    std::string body;
    if (!request("API_GetUserCompletionProgress",
                 {{"y", key},
                  {"u", user},
                  {"c", "500"},
                  {"o", std::to_string(offset)}},
                 body))
      return false;
    JsonValue root;
    if (!JsonParser(body).parse(root))
      return false;
    const auto *items = root.find("Results");
    int total = 0;
    if (!items || items->kind != JsonValue::Kind::Array ||
        !integer(root.find("Total"), total))
      return false;
    for (const auto &item : items->array) {
      int id = 0, maximum = 0, earned = 0;
      if (!integer(item.find("GameID"), id) ||
          !integer(item.find("MaxPossible"), maximum) ||
          !integer(item.find("NumAwarded"), earned) || earned > maximum)
        return false;
      progress[id] =
          maximum > 0 ? static_cast<int>(100LL * earned / maximum) : -1;
    }
    offset += static_cast<int>(items->array.size());
    if (offset >= total)
      return true;
    if (items->array.empty())
      return false;
  }
  return false;
}

bool gameList(int id, const std::string &key, JsonValue &root) {
  const fs::path file =
      fs::path("saves/retroachievements") / (std::to_string(id) + ".json");
  std::error_code ec;
  const auto modified = fs::last_write_time(file, ec);
  if (!ec && fs::file_time_type::clock::now() - modified <
                 std::chrono::hours(24 * 7)) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream data;
    data << in.rdbuf();
    const std::string contents = data.str();
    if (!in.bad() && JsonParser(contents).parse(root) &&
        root.kind == JsonValue::Kind::Array)
      return true;
  }
  std::string body;
  if (!request("API_GetGameList",
               {{"y", key}, {"i", std::to_string(id)}, {"f", "1"}, {"h", "1"}},
               body) ||
      !JsonParser(body).parse(root) || root.kind != JsonValue::Kind::Array)
    return false;
  fs::create_directories(file.parent_path(), ec);
  if (ec)
    return false;
  std::string temporary = file.string() + ".tmp.XXXXXX";
  std::vector<char> name(temporary.begin(), temporary.end());
  name.push_back('\0');
  const int fd = mkstemp(name.data());
  if (fd < 0)
    return false;
  size_t offset = 0;
  bool written = true;
  while (offset < body.size()) {
    const ssize_t count = write(fd, body.data() + offset, body.size() - offset);
    if (count < 0 && errno == EINTR)
      continue;
    if (count <= 0) {
      written = false;
      break;
    }
    offset += static_cast<size_t>(count);
  }
  if (close(fd) != 0)
    written = false;
  if (written && std::rename(name.data(), file.c_str()) != 0)
    written = false;
  if (!written) {
    unlink(name.data());
    return false;
  }
  return true;
}
} // namespace

bool isRetroAchievementSystem(SystemType system) {
  return consoleId(system) != 0;
}

RetroAchievementResult
fetchRetroAchievementProgress(const std::vector<GameEntry> &games,
                              const std::atomic<bool> *cancel) {
  RetroAchievementResult result;
  std::string user, key;
  if (!readCredentials(user, key, result.error))
    return result;

  void *library = dlopen("third_party/rcheevos/libomnicon_rcheevos.so",
                         RTLD_NOW | RTLD_LOCAL);
  if (!library) {
    result.error = "Run scripts/setup_rcheevos.sh to enable RetroAchievements "
                   "game identification.";
    return result;
  }
  using HashFile = int (*)(char *, unsigned, const char *);
  using InitDisc = void (*)();
  auto hashFile =
      reinterpret_cast<HashFile>(dlsym(library, "rc_hash_generate_from_file"));
  auto initDisc = reinterpret_cast<InitDisc>(
      dlsym(library, "rc_hash_init_default_cdreader"));
  if (!hashFile || !initDisc) {
    result.error = "RetroAchievements hashing library is incompatible.";
    dlclose(library);
    return result;
  }
  initDisc();
  std::map<int, int> progress;
  if (!completion(user, key, cancel, progress)) {
    if (!cancel || !cancel->load())
      result.error = "Could not load RetroAchievements progress; check the "
                     "account, API key and network.";
    dlclose(library);
    return result;
  }
  std::map<int, std::vector<const GameEntry *>> systems;
  for (const auto &game : games) {
    const int id = consoleId(game.system);
    std::error_code ec;
    if (id && !game.romPath.empty() && fs::is_regular_file(game.romPath, ec))
      systems[id].push_back(&game);
  }
  for (const auto &system : systems) {
    if (cancel && cancel->load())
      break;
    JsonValue list;
    if (!gameList(system.first, key, list)) {
      result.error = "Could not load one or more RetroAchievements game lists; "
                     "check the network and cache permissions.";
      continue;
    }
    std::map<std::string, std::pair<int, int>> hashes;
    for (const auto &item : list.array) {
      int id = 0, total = 0;
      const auto *values = item.find("Hashes");
      if (!integer(item.find("ID"), id) ||
          !integer(item.find("NumAchievements"), total) || total == 0 ||
          !values || values->kind != JsonValue::Kind::Array)
        continue;
      for (const auto &value : values->array) {
        if (value.kind != JsonValue::Kind::String)
          continue;
        const auto inserted =
            hashes.emplace(value.str, std::make_pair(id, total));
        if (!inserted.second && inserted.first->second.first != id)
          inserted.first->second.first = 0;
      }
    }
    for (const auto *game : system.second) {
      if (cancel && cancel->load())
        break;
      std::string extension = fs::path(game->romPath).extension().string();
      std::transform(extension.begin(), extension.end(), extension.begin(),
                     [](unsigned char c) { return std::tolower(c); });
      if (system.first != 27 &&
          (extension == ".zip" || extension == ".7z" || extension == ".rar"))
        continue;
      char hash[33] = {};
      if (!hashFile(hash, static_cast<unsigned>(system.first),
                    game->romPath.c_str()))
        continue;
      const auto found = hashes.find(hash);
      if (found == hashes.end() || found->second.first == 0)
        continue;
      const auto earned = progress.find(found->second.first);
      if (earned != progress.end() && earned->second < 0)
        continue;
      result.games.push_back({game->system, game->romPath,
                              earned == progress.end() ? 0 : earned->second});
    }
  }
  dlclose(library);
  return result;
}

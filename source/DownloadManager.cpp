#include "DownloadManager.hpp"
#include "DiscImage.hpp"
#include "ExtraSystems.hpp"
#include "GameLibrary.hpp"
#include "Json.hpp"
#include "PS4Content.hpp"
#include "PS5Content.hpp"
#include "Switch2Content.hpp"
#include "Xbox360Content.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

#if !defined(_WIN32)
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>

#define close _close
#define pclose _pclose
#define popen _popen
#define unlink _unlink

static std::tm *gmtime_r(const std::time_t *source, std::tm *destination) {
  return gmtime_s(destination, source) == 0 ? destination : nullptr;
}

static int mkstemp(char *pathTemplate) {
  const std::string original(pathTemplate);
  for (int attempt = 0; attempt < 32; ++attempt) {
    std::memcpy(pathTemplate, original.c_str(), original.size() + 1);
    if (_mktemp_s(pathTemplate, original.size() + 1) != 0)
      return -1;
    const int file =
        _open(pathTemplate, _O_CREAT | _O_EXCL | _O_RDWR | _O_BINARY,
              _S_IREAD | _S_IWRITE);
    if (file >= 0)
      return file;
  }
  return -1;
}

static char *mkdtemp(char *pathTemplate) {
  const std::string original(pathTemplate);
  for (int attempt = 0; attempt < 32; ++attempt) {
    std::memcpy(pathTemplate, original.c_str(), original.size() + 1);
    if (_mktemp_s(pathTemplate, original.size() + 1) != 0)
      return nullptr;
    std::error_code error;
    if (fs::create_directory(pathTemplate, error))
      return pathTemplate;
    if (error && error != std::errc::file_exists)
      return nullptr;
  }
  return nullptr;
}
#endif

// Allowed ROM extensions (lower-cased, without leading dot)
static const std::vector<std::string> kRomExts = {
    "nes", "sfc",  "smc",     "gb",   "gbc", "sgb",  "gba", "nds", "3ds", "cci",
    "cxi", "3dsx", "cia",     "z64",  "n64", "v64",  "a26", "a52", "a78", "atr",
    "xfd", "atx",  "xex",     "car",  "cas", "com",  "lnx", "j64", "jag", "md",
    "gen", "smd",  "68k",     "sgd",  "sms", "gg",   "pce", "sgx", "col", "int",
    "cso", "pbp",  "vpk",     "wbfs", "wad", "dol",  "wud", "wux", "rpx", "wua",
    "nsp", "xci",  "nsz",     "xcz",  "xbe", "xiso", "god", "zar", "gcm", "gcz",
    "rvz", "ciso", "iso",     "cue",  "chd", "gdi",  "cdi", "img", "mdf", "pkg",
    "bin", "exe",  "odyssey", "apk"};

bool DownloadManager::isPcSystem(const std::string &system) {
  std::string normalized = system;
  std::transform(normalized.begin(), normalized.end(), normalized.begin(),
                 ::tolower);
  return normalized == "pc" || normalized == "pc games";
}

bool DownloadManager::ensurePcCue(const std::string &path) {
  fs::path binPath(path);
  std::string ext = binPath.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
  if (ext != ".bin" || !fs::is_regular_file(binPath))
    return true;

  fs::path cuePath = binPath;
  cuePath.replace_extension(".cue");
  if (fs::exists(cuePath))
    return fs::is_regular_file(cuePath);

  std::ofstream cue(cuePath, std::ios::trunc);
  if (!cue) {
    std::cerr << "[DL] Could not create PC cue descriptor: " << cuePath << "\n";
    return false;
  }
  cue << "FILE \"" << binPath.filename().string() << "\" BINARY\n"
      << "  TRACK 01 MODE1/2352\n"
      << "    INDEX 01 00:00:00\n";
  if (!cue) {
    std::cerr << "[DL] Could not write PC cue descriptor: " << cuePath << "\n";
    return false;
  }
  std::cout << "[DL] Created PC cue descriptor: " << cuePath << "\n";
  return true;
}

static std::string shellQuote(const std::string &s) {
  std::string q = "'";
  for (char c : s) {
    if (c == '\'')
      q += "'\"'\"'";
    else
      q += c;
  }
  return q + "'";
}

static std::string cookieOption(const std::string &cookieFile,
                                const std::string &runtimeCookieFile) {
  std::string options;
  if (!cookieFile.empty()) {
    options += " --cookie " + shellQuote(cookieFile);
  }
  if (!runtimeCookieFile.empty()) {
    options += " --cookie-jar " + shellQuote(runtimeCookieFile);
  }
  return options;
}

// ─── URL helpers ─────────────────────────────────────────────────────────────
static std::string urlDecode(const std::string &s) {
  std::string r;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) &&
        isxdigit((unsigned char)s[i + 2])) {
      r += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
      i += 2;
    } else if (s[i] == '+') {
      r += ' ';
    } else {
      r += s[i];
    }
  }
  return r;
}

static std::string urlEncode(const std::string &s) {
  std::ostringstream oss;
  for (unsigned char c : s) {
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
      oss << c;
    else
      oss << '%' << std::uppercase << std::setw(2) << std::setfill('0')
          << std::hex << static_cast<int>(c);
  }
  return oss.str();
}

// ─── Archive.org fallback
// ───────────────────────────────────────────────────── If an archive.org
// download URL returns 404, attempt to recover a working URL. Case 1 —
// /download/IDENTIFIER/FILE : file may have moved; query metadata API. Case 2 —
// /download/FILENAME (no identifier) : use archive.org search to find
//           an item, then query its metadata for the ROM file.
// Returns "" if unresolvable.
static std::string archiveOrgFixUrl(const std::string &url,
                                    const std::string &cookieFile,
                                    const std::string &runtimeCookieFile) {
  static const std::set<std::string> kAllowed(kRomExts.begin(), kRomExts.end());
  static const std::set<std::string> kArchives = {"zip", "7z", "gz",
                                                  "bz2", "xz", "rar"};

  // Run a curl GET and return stdout.
  auto curlGet = [&](const std::string &curlUrl) -> std::string {
    std::string cmd = "curl --silent --fail --location --max-time 15"
                      " --user-agent 'Mozilla/5.0'" +
                      cookieOption(cookieFile, runtimeCookieFile) + " " +
                      shellQuote(curlUrl);
    FILE *f = popen(cmd.c_str(), "r");
    if (!f)
      return "";
    std::ostringstream ss;
    char buf[4096];
    while (fgets(buf, sizeof(buf), f))
      ss << buf;
    pclose(f);
    return ss.str();
  };

  auto matchingFile = [&](const std::string &metaJson,
                          const std::string &requested) -> std::string {
    omnicon_json::JsonValue root;
    if (!omnicon_json::JsonParser(metaJson).parse(root)) {
      std::cerr << "[DL] archive.org returned invalid metadata JSON\n";
      return "";
    }
    const auto *files = root.find("files");
    if (!files || files->kind != omnicon_json::JsonValue::Kind::Array)
      return "";
    const std::string requestedName = fs::path(requested).filename().string();
    std::string match;
    bool ambiguous = false;
    for (const auto &item : files->array) {
      const auto *value = item.find("name");
      if (!value || value->kind != omnicon_json::JsonValue::Kind::String)
        continue;
      const std::string &name = value->str;
      std::string ext = fs::path(name).extension().string();
      if (ext.size() > 1)
        ext = ext.substr(1);
      std::transform(ext.begin(), ext.end(), ext.begin(),
                     [](unsigned char c) { return std::tolower(c); });
      if (!(kAllowed.count(ext) || kArchives.count(ext)))
        continue;
      if (name == requested)
        return name;
      if (fs::path(name).filename().string() == requestedName) {
        if (!match.empty())
          ambiguous = true;
        match = name;
      }
    }
    if (ambiguous) {
      std::cerr << "[DL] archive.org metadata contains multiple files named "
                << requestedName << "\n";
      return "";
    }
    return match;
  };

  // Build a corrected archive.org download URL from identifier + filename.
  auto makeUrl = [](const std::string &id,
                    const std::string &file) -> std::string {
    std::string encoded;
    for (unsigned char c : file) {
      if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '(' ||
          c == ')' || c == ',' || c == '\'' || c == '/')
        encoded += static_cast<char>(c);
      else if (c == ' ')
        encoded += "%20";
      else {
        char buf[4];
        std::snprintf(buf, sizeof(buf), "%%%02X", c);
        encoded += buf;
      }
    }
    return "https://archive.org/download/" + id + "/" + encoded;
  };

  // ── Case 1: /download/IDENTIFIER/FILENAME ─────────────────────────────────
  {
    std::regex re(
        R"(https?://archive\.org/download/([^/?#]+)/([^?#]+)(?:[?#].*)?)");
    std::smatch m;
    if (std::regex_match(url, m, re)) {
      std::string json = curlGet("https://archive.org/metadata/" + m[1].str());
      if (json.empty())
        return "";
      std::string requested = m[2].str();
      // '+' is literal in URL paths, unlike query parameters.
      requested = std::regex_replace(requested, std::regex(R"(\+)"), "%2B");
      std::string file = matchingFile(json, urlDecode(requested));
      if (file.empty()) {
        std::cerr << "[DL] archive.org metadata has no unambiguous match for "
                  << urlDecode(requested) << "\n";
        return "";
      }
      std::string newUrl = makeUrl(m[1].str(), file);
      std::cout << "[DL] archive.org fallback (metadata): " << newUrl << "\n";
      return newUrl;
    }
  }

  // ── Case 2: /download/FILENAME (no identifier) ────────────────────────────
  {
    std::regex re(R"(https?://archive\.org/download/([^/?#]+))");
    std::smatch m;
    if (!std::regex_match(url, m, re))
      return "";

    // rawSeg is still percent-encoded, e.g.
    // "10-Yard%20Fight%20%28USA%2C%20Europe%29.zip"
    std::string rawSeg = m[1].str();
    std::string filename =
        urlDecode(std::regex_replace(rawSeg, std::regex(R"(\+)"), "%2B"));

    // ── Step 1: Direct derivation ─────────────────────────────────────────
    // Many archive.org items use the No-Intro filename-stem as their
    // identifier, so try metadata/ENCODED_STEM before touching the search API.
    {
      // Strip the extension from the already-encoded segment.
      std::string encodedStem = rawSeg;
      auto dotPos = encodedStem.rfind('.');
      if (dotPos != std::string::npos)
        encodedStem = encodedStem.substr(0, dotPos);

      std::string metaJson =
          curlGet("https://archive.org/metadata/" + encodedStem);
      // archive.org returns {"error":"..."} when the item doesn't exist.
      if (!metaJson.empty() &&
          metaJson.find("\"error\"") == std::string::npos) {
        std::string file = matchingFile(metaJson, filename);
        if (!file.empty()) {
          std::string newUrl = makeUrl(encodedStem, file);
          std::cout << "[DL] archive.org fallback (direct): " << newUrl << "\n";
          return newUrl;
        }
      }
    }

    // ── Step 2: Filename search ───────────────────────────────────────────
    // Direct derivation failed. The URL already encodes the exact filename
    // we want, so ask archive.org which item hosts that specific file —
    // far more precise than a title or keyword search.
    std::cout << "[DL] archive.org: searching for file: " << filename << "\n";
    std::string searchJson =
        curlGet("https://archive.org/advancedsearch.php?q=" +
                urlEncode("filename:\"" + filename + "\"") +
                "&fl[]=identifier&rows=5&output=json");
    if (searchJson.empty())
      return "";

    omnicon_json::JsonValue search;
    if (!omnicon_json::JsonParser(searchJson).parse(search)) {
      std::cerr << "[DL] archive.org returned invalid search JSON\n";
      return "";
    }
    const auto *response = search.find("response");
    const auto *docs = response ? response->find("docs") : nullptr;
    if (!docs || docs->kind != omnicon_json::JsonValue::Kind::Array)
      return "";
    for (const auto &doc : docs->array) {
      const auto *id = doc.find("identifier");
      if (!id || id->kind != omnicon_json::JsonValue::Kind::String ||
          id->str.empty())
        continue;
      const std::string identifier = urlEncode(id->str);
      const std::string metadata =
          curlGet("https://archive.org/metadata/" + identifier);
      if (metadata.empty())
        continue;
      const std::string file = matchingFile(metadata, filename);
      if (file.empty())
        continue;
      const std::string newUrl = makeUrl(identifier, file);
      std::cout << "[DL] archive.org fallback (filename search): " << newUrl
                << "\n";
      return newUrl;
    }
    std::cerr << "[DL] archive.org search found no matching file for "
              << filename << "\n";
    return "";
  }
}

static std::string jsonEscape(const std::string &s) {
  std::string r;
  for (char c : s) {
    if (c == '"')
      r += "\\\"";
    else if (c == '\\')
      r += "\\\\";
    else if (c == '\n')
      r += "\\n";
    else if (c == '\r')
      r += "\\r";
    else if (c == '\t')
      r += "\\t";
    else
      r += c;
  }
  return r;
}

static std::string jsonUnescape(const std::string &v) {
  std::string out;
  for (size_t i = 0; i < v.size(); ++i) {
    if (v[i] == '\\' && i + 1 < v.size()) {
      ++i;
      switch (v[i]) {
      case 'n':
        out += '\n';
        break;
      case 'r':
        out += '\r';
        break;
      case 't':
        out += '\t';
        break;
      default: // '"', '\\' and anything else map to themselves
        out += v[i];
        break;
      }
    } else {
      out += v[i];
    }
  }
  return out;
}

// Read a string value for a given key from a flat JSON object
static std::string jsonGetStr(const std::string &obj, const std::string &key) {
  std::regex re("\"" + key + "\"\\s*:\\s*\"((?:[^\"\\\\]|\\\\.)*)\"");
  std::smatch m;
  if (std::regex_search(obj, m, re))
    return jsonUnescape(m[1].str());
  return "";
}

static long long jsonGetLL(const std::string &obj, const std::string &key) {
  std::regex re("\"" + key + "\"\\s*:\\s*(-?\\d+)");
  std::smatch m;
  if (std::regex_search(obj, m, re)) {
    try {
      return std::stoll(m[1].str());
    } catch (...) {
    }
  }
  return 0;
}

static std::string normalizedPath(const std::string &path) {
  if (path.empty())
    return path;
  return fs::path(path).lexically_normal().generic_string();
}

static bool invalidSwitch2Cache(const std::string &romsDir,
                                const std::string &path) {
  const fs::path cachedPath(path);
  return normalizedPath(cachedPath.parent_path().string()) ==
             normalizedPath((fs::path(romsDir) / "switch2").string()) &&
         !switch2::isLaunchable(cachedPath);
}

static std::string formatBytes(long long bytes) {
  constexpr double kMiB = 1024.0 * 1024;
  const double value = static_cast<double>(std::max(0LL, bytes));
  std::ostringstream ss;
  ss << std::fixed << std::setprecision(2);
  if (value < 1024 * kMiB)
    ss << value / kMiB << " MB";
  else
    ss << value / (1024 * kMiB) << " GB";
  return ss.str();
}

static std::string isoTimestamp() {
  auto now = std::chrono::system_clock::now();
  std::time_t t = std::chrono::system_clock::to_time_t(now);
  std::tm tm{};
  gmtime_r(&t, &tm);
  std::ostringstream ss;
  ss << std::put_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
  return ss.str();
}

static fs::path uniqueDestinationPath(const fs::path &directory,
                                      const fs::path &filename) {
  fs::path candidate = directory / filename;
  if (!fs::exists(candidate))
    return candidate;

  const std::string stem = filename.stem().string();
  const std::string extension = filename.extension().string();
  for (unsigned int suffix = 2;; ++suffix) {
    candidate =
        directory / (stem + " (" + std::to_string(suffix) + ")" + extension);
    if (!fs::exists(candidate))
      return candidate;
  }
}

static bool isSafeArchiveMember(const std::string &member) {
  if (member.empty() || member.find('\\') != std::string::npos ||
      member.find(':') != std::string::npos ||
      std::any_of(member.begin(), member.end(),
                  [](unsigned char ch) { return ch < 32 || ch == 127; }))
    return false;
  const fs::path memberPath(member);
  if (memberPath.is_absolute() || memberPath.has_root_name() ||
      memberPath.has_root_directory())
    return false;
  for (const auto &component : memberPath)
    if (component == ".." || component == ".")
      return false;
  return true;
}

static std::string tempTitle(const std::string &name) {
  std::string title;
  for (unsigned char c : name) {
    if (title.size() == 80)
      break;
    title += ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_')
                 ? static_cast<char>(c)
                 : '_';
  }
  const auto first = title.find_first_not_of(' ');
  if (first == std::string::npos)
    return "untitled";
  title.erase(0, first);
  title.erase(title.find_last_not_of(' ') + 1);
  return title;
}

static std::string createTempFile(const fs::path &directory,
                                  const std::string &suffix,
                                  const std::string &title) {
  std::string pattern =
      (directory / ("_omnicon_download_" + title + "_XXXXXX")).string();
  std::vector<char> writablePattern(pattern.begin(), pattern.end());
  writablePattern.push_back('\0');
  const int fd = mkstemp(writablePattern.data());
  if (fd < 0)
    return "";
  close(fd);

  std::string tempPath(writablePattern.data());
  if (suffix.empty())
    return tempPath;

  const std::string suffixedPath = tempPath + suffix;
  if (rename(tempPath.c_str(), suffixedPath.c_str()) != 0) {
    unlink(tempPath.c_str());
    return "";
  }
  return suffixedPath;
}

static std::string createTempDirectory(const fs::path &directory,
                                       const std::string &operation,
                                       const std::string &label) {
  std::string pattern =
      (directory / ("_omnicon_" + operation + "_" + label + "_XXXXXX"))
          .string();
  std::vector<char> writablePattern(pattern.begin(), pattern.end());
  writablePattern.push_back('\0');
  char *createdPath = mkdtemp(writablePattern.data());
  return createdPath ? std::string(createdPath) : "";
}

static void removeTemporary(const fs::path &path, bool directory,
                            std::string &message) {
  std::error_code error;
  if (directory)
    fs::remove_all(path, error);
  else
    fs::remove(path, error);
  if (error) {
    const std::string warning = "Could not remove temporary " + path.string() +
                                ": " + error.message() + ".";
    std::cerr << "[DL] " << warning << "\n";
    if (!message.empty())
      message += " ";
    message += warning;
  }
}

struct HttpHeaders {
  int status = 0;
  long long length = 0;
  std::string ranges;
  std::string etag;
  std::string contentRange;
  std::string contentEncoding;
};

static HttpHeaders readHttpHeaders(std::istream &input) {
  HttpHeaders headers;
  std::string line;
  while (std::getline(input, line)) {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    if (line.rfind("HTTP/", 0) == 0) {
      headers = {};
      std::istringstream status(line);
      std::string version;
      status >> version >> headers.status;
      continue;
    }
    const auto colon = line.find(':');
    if (colon == std::string::npos)
      continue;
    std::string key = line.substr(0, colon);
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) {
      return static_cast<char>(std::tolower(c));
    });
    const auto start = line.find_first_not_of(" \t", colon + 1);
    std::string value = start == std::string::npos ? "" : line.substr(start);
    const auto end = value.find_last_not_of(" \t");
    if (end != std::string::npos)
      value.resize(end + 1);
    if (key == "content-length")
      headers.length = std::atoll(value.c_str());
    else if (key == "accept-ranges") {
      std::transform(
          value.begin(), value.end(), value.begin(),
          [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      headers.ranges = value;
    } else if (key == "etag")
      headers.etag = value;
    else if (key == "content-range")
      headers.contentRange = value;
    else if (key == "content-encoding")
      headers.contentEncoding = value;
  }
  return headers;
}

// Only combine ranges from the same strongly identified representation.
static bool
downloadRanges(const std::string &url, const std::string &referer,
               const std::string &cookieFile, const std::string &directory,
               const std::string &output, const std::string &tempLabel,
               const HttpHeaders &headers,
               const std::function<void(long long, long long)> &progress) {
  constexpr int workers = 4;
  const std::string staging =
      createTempDirectory(directory, "ranges", tempLabel);
  if (staging.empty()) {
    std::cerr << "[DL] Could not create range download directory; using a "
                 "single connection.\n";
    return false;
  }
  struct Cleanup {
    std::string path;
    ~Cleanup() {
      std::error_code ec;
      fs::remove_all(path, ec);
      if (ec)
        std::cerr << "[DL] Could not remove range download files: "
                  << ec.message() << "\n";
    }
  } cleanup{staging};

  std::vector<std::future<bool>> tasks;
  std::vector<fs::path> parts;
  for (int i = 0; i < workers; ++i) {
    const long long start = headers.length / workers * i;
    const long long end = i == workers - 1
                              ? headers.length - 1
                              : headers.length / workers * (i + 1) - 1;
    const fs::path part = fs::path(staging) / std::to_string(i);
    const fs::path response = part.string() + ".headers";
    parts.push_back(part);
    tasks.push_back(std::async(std::launch::async, [=]() {
      const std::string range =
          std::to_string(start) + "-" + std::to_string(end);
      const std::string command =
          "curl --location --fail --silent --show-error"
          " --user-agent 'Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36"
          " (KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36'"
          " --connect-timeout 30 --speed-limit 1024 --speed-time 90"
          " --retry 3 --retry-delay 2" +
          (cookieFile.empty() ? "" : " --cookie " + shellQuote(cookieFile)) +
          " --referer " + shellQuote(referer) + " --header " +
          shellQuote("If-Match: " + headers.etag) +
          " --header 'Accept-Encoding: identity' --range " + range +
          " --max-filesize " + std::to_string(end - start + 1) +
          " --dump-header " + shellQuote(response.string()) + " -o " +
          shellQuote(part.string()) + " " + shellQuote(url) + " 2>/dev/null";
      if (system(command.c_str()) != 0)
        return false;
      std::ifstream responseFile(response);
      const auto received = readHttpHeaders(responseFile);
      std::error_code ec;
      const auto size = fs::file_size(part, ec);
      return !ec && received.status == 206 && received.etag == headers.etag &&
             (received.contentEncoding.empty() ||
              received.contentEncoding == "identity") &&
             received.contentRange ==
                 "bytes " + range + "/" + std::to_string(headers.length) &&
             size == static_cast<uintmax_t>(end - start + 1);
    }));
  }
  bool ready = false;
  while (!ready) {
    ready = true;
    long long received = 0;
    for (size_t i = 0; i < tasks.size(); ++i) {
      if (tasks[i].wait_for(std::chrono::milliseconds(0)) !=
          std::future_status::ready)
        ready = false;
      std::error_code ec;
      const auto size = fs::file_size(parts[i], ec);
      if (!ec)
        received += static_cast<long long>(size);
    }
    if (progress)
      progress(std::min(received, headers.length - 1), headers.length);
    if (!ready)
      std::this_thread::sleep_for(std::chrono::milliseconds(150));
  }
  bool valid = true;
  for (auto &task : tasks)
    valid = task.get() && valid;
  if (!valid) {
    std::cerr << "[DL] Parallel ranges failed validation; retrying with a "
                 "single connection.\n";
    return false;
  }
  if (progress)
    progress(0, -2);
  std::ofstream out(output, std::ios::binary | std::ios::trunc);
  for (const auto &part : parts) {
    std::ifstream in(part, std::ios::binary);
    if (!in || !out) {
      std::cerr << "[DL] Could not assemble parallel ranges; retrying with a "
                   "single connection.\n";
      return false;
    }
    out << in.rdbuf();
    if (in.bad() || !out) {
      std::cerr << "[DL] Could not assemble parallel ranges; retrying with a "
                   "single connection.\n";
      return false;
    }
  }
  out.close();
  if (!out) {
    std::cerr << "[DL] Could not finish assembling parallel ranges.\n";
    return false;
  }
  return true;
}

static bool isWiiUSystem(const std::string &system) {
  return GameLibrary::systemFromName(system) == SystemType::WiiU;
}

static fs::path downloadDestinationDirectory(const std::string &romsDir,
                                             const std::string &system) {
  const SystemType systemType = GameLibrary::systemFromName(system);
  if (systemType == SystemType::Unknown || systemType == SystemType::Steam)
    return romsDir;

  const fs::path directory =
      fs::path(romsDir) / GameLibrary::systemDirName(systemType);
  std::error_code error;
  fs::create_directories(directory, error);
  if (error) {
    std::cerr << "[DL] Could not create download directory " << directory
              << ": " << error.message() << "\n";
    return {};
  }
  return directory;
}

// ─── Xbox 360 archives ───────────────────────────────────────────────────────
// Xbox 360 releases are often whole game folders (default.xex plus data) or
// Games on Demand packages instead of one image, so extractRom()'s "first ROM
// file" approach cannot work. Extract the whole archive into destDir, then
// return the file Xenia should open ("" if none is found).

static std::string lowerCopy(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

static bool runSevenZipExtraction(
    const std::string &command,
    const std::function<void(long long, long long)> &progress) {
  FILE *output = popen((command + " 2>/dev/null").c_str(), "r");
  if (!output)
    return false;
  bool candidate = true;
  int digits = 0;
  int percent = 0;
  int lastReported = -1;
  for (int ch; (ch = fgetc(output)) != EOF;) {
    if (ch == '\b' || ch == '\r' || ch == '\n') {
      candidate = true;
      digits = 0;
      percent = 0;
    } else if (candidate && ch == ' ' && digits == 0) {
      continue;
    } else if (candidate && ch >= '0' && ch <= '9' && digits < 3) {
      percent = percent * 10 + ch - '0';
      ++digits;
    } else {
      if (candidate && ch == '%' && digits > 0 && percent <= 100) {
        const int value = std::min(percent, 99);
        if (progress && value > lastReported) {
          progress(value, -1);
          lastReported = value;
        }
      }
      candidate = false;
    }
  }
  const bool success = pclose(output) == 0;
  if (success && progress)
    progress(100, -1);
  return success;
}

static bool usesDiscDescriptors(SystemType system) {
  switch (system) {
  case SystemType::PS1:
  case SystemType::PS2:
  case SystemType::PC:
  case SystemType::Dreamcast:
  case SystemType::SegaCD:
  case SystemType::SegaSaturn:
  case SystemType::NeoGeoCD:
  case SystemType::PCFX:
  case SystemType::PCEngineCD:
  case SystemType::Panasonic3DO:
  case SystemType::AmigaCD32:
    return true;
  default:
    return false;
  }
}

// Returns 1 for an extracted disc, 0 when no CUE is present, and -1 on error.
static int extractCueArchive(const std::string &archive,
                             const std::string &destDir, std::string &result,
                             std::string &error, bool pcContent) {
  const std::string ext = lowerCopy(fs::path(archive).extension().string());
  std::string tool;
  if (ext == ".zip" && system("unzip -v >/dev/null 2>&1") == 0) {
    tool = "unzip";
  } else {
    for (const char *candidate : {"7z", "7zz", "7zr"}) {
      if (system((std::string(candidate) + " i >/dev/null 2>&1").c_str()) ==
          0) {
        tool = candidate;
        break;
      }
    }
  }
  if (tool.empty()) {
    error = "A disc archive requires unzip or 7z to inspect its tracks.";
    return -1;
  }
  const std::string listCommand =
      tool == "unzip"
          ? "unzip -Z1 " + shellQuote(archive) + " 2>/dev/null"
          : tool + " l -ba -slt " + shellQuote(archive) + " 2>/dev/null";
  FILE *listing = popen(listCommand.c_str(), "r");
  if (!listing) {
    error = "Could not list disc archive.";
    return -1;
  }
  std::vector<std::string> members;
  char buffer[8192];
  while (fgets(buffer, sizeof(buffer), listing)) {
    std::string line(buffer);
    if (line.empty() || line.back() != '\n') {
      pclose(listing);
      error = "Disc archive contains an unsupported member name.";
      return -1;
    }
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
      line.pop_back();
    if (tool != "unzip") {
      if (line.rfind("Path = ", 0) != 0)
        continue;
      line.erase(0, 7);
    }
    if (!line.empty() && line.back() != '/')
      members.push_back(line);
  }
  if (pclose(listing) != 0) {
    error = "Could not read disc archive listing.";
    return -1;
  }
  std::string cue;
  for (const auto &member : members) {
    if (lowerCopy(fs::path(member).extension().string()) == ".cue") {
      cue = member;
      break;
    }
  }
  if (cue.empty()) {
    size_t trackCount = 0;
    bool nestedArchive = false;
    bool pcLaunchFile = false;
    for (const auto &member : members) {
      const auto extension = lowerCopy(fs::path(member).extension().string());
      if (extension == ".bin" || extension == ".wav")
        ++trackCount;
      if (extension == ".rar" || extension == ".zip" || extension == ".7z")
        nestedArchive = true;
      if (extension == ".bin" || extension == ".exe")
        pcLaunchFile = true;
      if (std::regex_search(
              fs::path(member).filename().string(),
              std::regex(R"(\(track\s*\d+\))", std::regex::icase))) {
        error = "Archive contains a disc track without a CUE.";
        return -1;
      }
    }
    if (trackCount > 1) {
      error = "Archive contains multiple disc tracks without a CUE.";
      return -1;
    }
    if (pcContent && nestedArchive && !pcLaunchFile) {
      error = "PC archive contains a nested archive. Supply an extracted, "
              "playable CUE/BIN disc or executable instead.";
      return -1;
    }
    return 0;
  }
  auto extract = [&](const std::string &member, std::string &extractError) {
    if (!isSafeArchiveMember(member) ||
        std::count(members.begin(), members.end(), member) != 1) {
      extractError =
          "Disc archive has an unsafe, missing, or duplicate track: " + member;
      return false;
    }
    const fs::path destination = fs::path(destDir) / member;
    std::error_code ec;
    fs::create_directories(destination.parent_path(), ec);
    if (ec) {
      extractError = "Could not create disc track directory: " + ec.message();
      return false;
    }
    std::string pattern;
    if (tool == "unzip") {
      for (char c : member) {
        if (c == '\\' || c == '[' || c == ']' || c == '*' || c == '?')
          pattern += '\\';
        pattern += c;
      }
    } else {
      pattern = member;
    }
    const std::string command =
        (tool == "unzip"
             ? "unzip -p " + shellQuote(archive) + " " + shellQuote(pattern)
             : tool + " x -mmt=on -so -spd -- " + shellQuote(archive) + " " +
                   shellQuote(pattern)) +
        " > " + shellQuote(destination.string()) + " 2>/dev/null";
    if (system(command.c_str()) != 0) {
      extractError = "Could not extract disc file: " + member;
      return false;
    }
    return true;
  };
  if (!extract(cue, error))
    return -1;
  std::vector<fs::path> tracks;
  const fs::path cuePath = fs::path(destDir) / cue;
  if (!disc::cueFiles(cuePath, tracks, error))
    return -1;
  std::vector<std::string> trackMembers;
  for (const auto &track : tracks) {
    const fs::path member = fs::path(cue).parent_path() / track;
    if (member == fs::path(cue) || member == fs::path(disc::kMarker)) {
      error = "CUE track conflicts with disc metadata.";
      return -1;
    }
    trackMembers.push_back(member.generic_string());
  }
  constexpr size_t maxTrackWorkers = 4;
  for (size_t first = 0; first < trackMembers.size();
       first += maxTrackWorkers) {
    std::vector<std::future<std::string>> tasks;
    const size_t last = std::min(first + maxTrackWorkers, trackMembers.size());
    for (size_t i = first; i < last; ++i) {
      tasks.push_back(std::async(std::launch::async, [&, i] {
        std::string trackError;
        extract(trackMembers[i], trackError);
        return trackError;
      }));
    }
    for (auto &task : tasks) {
      const auto trackError = task.get();
      if (error.empty() && !trackError.empty())
        error = trackError;
    }
    if (!error.empty())
      return -1;
  }
  if (!disc::completeCue(cuePath, error))
    return -1;
  result = cuePath.string();
  return 1;
}

static bool
extractWholeArchive(const std::string &archivePath, const std::string &destDir,
                    const std::function<void(long long, long long)> &progress) {
  const std::string ext = lowerCopy(fs::path(archivePath).extension().string());
  const std::string quotedArchive = shellQuote(archivePath);
  const std::string quotedDest = shellQuote(destDir);

  if (ext == ".zip") {
    if (system("unzip -v >/dev/null 2>&1") == 0) // NOLINT
      return system(("unzip -o -q " + quotedArchive + " -d " + quotedDest +
                     " >/dev/null 2>&1")
                        .c_str()) == 0; // NOLINT
    return system(("python3 -c \"import zipfile,sys;"
                   "zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])\" " +
                   quotedArchive + " " + quotedDest + " 2>/dev/null")
                      .c_str()) == 0; // NOLINT
  }
  for (const char *tool : {"7z", "7zz", "7zr"}) {
    if (system((std::string(tool) + " i >/dev/null 2>&1").c_str()) ==
        0) // NOLINT
      return runSevenZipExtraction(std::string(tool) +
                                       " x -mmt=on -bso0 -bsp1 -aoa -o" +
                                       quotedDest + " " + quotedArchive,
                                   progress);
  }
  return system(("python3 -c \"import py7zr,sys;"
                 "py7zr.SevenZipFile(sys.argv[1],mode='r').extractall(sys.argv["
                 "2])\" " +
                 quotedArchive + " " + quotedDest + " 2>/dev/null")
                    .c_str()) == 0; // NOLINT
}

static bool extractInspectedArchive(
    const std::string &archive, const std::string &directory,
    const std::string &systemName, const char *marker, std::string &error,
    const std::function<void(long long, long long)> &progress) {
  std::string tool;
  for (const char *candidate : {"7z", "7zz", "7zr"}) {
    if (system((std::string(candidate) + " i >/dev/null 2>&1").c_str()) == 0) {
      tool = candidate;
      break;
    }
  }
  if (tool.empty()) {
    error =
        systemName + " archives require 7z to inspect and extract their files.";
    return false;
  }
  const std::string listCommand =
      tool + " l -ba -slt -- " + shellQuote(archive) + " 2>/dev/null";
  FILE *listing = popen(listCommand.c_str(), "r");
  if (!listing) {
    error = "Could not inspect " + systemName + " archive.";
    return false;
  }
  std::set<std::string> paths;
  bool safe = true;
  char buffer[8192];
  while (fgets(buffer, sizeof(buffer), listing)) {
    std::string line(buffer);
    if (line.empty() || line.back() != '\n') {
      safe = false;
      break;
    }
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
      line.pop_back();
    // 7z prints embedded newlines literally, including in member paths.
    if (!line.empty()) {
      std::string components = line;
      std::replace(components.begin(), components.end(), '\\', '/');
      if (line.find(" = ") == std::string::npos ||
          line.find('\r') != std::string::npos) {
        safe = false;
        break;
      }
      for (const auto &part : fs::path(components)) {
        if (part == "..") {
          safe = false;
          break;
        }
      }
      if (!safe)
        break;
    }
    if (line.rfind("Path = ", 0) == 0) {
      const std::string name = line.substr(7);
      if (!isSafeArchiveMember(name) || fs::path(name).filename() == marker ||
          !paths.insert(lowerCopy(name)).second) {
        safe = false;
        break;
      }
    } else if (line.rfind("Symbolic Link = ", 0) == 0 ||
               line.rfind("Hard Link = ", 0) == 0 || line == "Encrypted = +" ||
               (line.rfind("Attributes = ", 0) == 0 &&
                ((line.size() > 13 && (line[13] == 'l' || line[13] == 's')) ||
                 line.find(" l", 13) != std::string::npos ||
                 line.find(" s", 13) != std::string::npos))) {
      safe = false;
      break;
    }
  }
  const int status = pclose(listing);
  if (!safe || status != 0 || paths.empty()) {
    error = systemName +
            " archive has unsafe, encrypted, duplicate, or unreadable entries.";
    return false;
  }
  const std::string command = tool + " x -mmt=on -bso0 -bsp1 -aoa -o" +
                              shellQuote(directory) + " -- " +
                              shellQuote(archive);
  if (!runSevenZipExtraction(command, progress)) {
    error = "Could not extract " + systemName + " archive.";
    return false;
  }
  return true;
}

static fs::path managedXbox360AddonRoot(const std::string &romsDir,
                                        const std::string &path) {
  if (romsDir.empty() || path.empty())
    return {};
  const fs::path base =
      fs::absolute(fs::path(romsDir) / ".omnicon_xbox360_addons")
          .lexically_normal();
  const fs::path candidate = fs::absolute(path).lexically_normal();
  const fs::path relative = candidate.lexically_relative(base);
  if (relative.empty() || relative.has_parent_path() ||
      relative.filename().string().rfind("_omnicon_addon_", 0) != 0)
    return {};
  return candidate;
}

// ─── Thread-pool helpers
// ───────────────────────────────────────────────────────────
namespace {
struct Semaphore {
  explicit Semaphore(int n) : count_(n) {}
  void acquire() {
    std::unique_lock<std::mutex> lk(mx_);
    cv_.wait(lk, [this] { return count_ > 0; });
    --count_;
  }
  void release() {
    std::lock_guard<std::mutex> lk(mx_);
    ++count_;
    cv_.notify_one();
  }

private:
  std::mutex mx_;
  std::condition_variable cv_;
  int count_;
};
} // namespace
// ─── Singleton ───────────────────────────────────────────────────────────────

DownloadManager &DownloadManager::instance() {
  static DownloadManager inst;
  return inst;
}

DownloadManager::~DownloadManager() {
  {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    stopping_ = true;
  }
  queueChanged_.notify_all();
  if (worker_.joinable())
    worker_.join();
}

void DownloadManager::startWorker(
    std::function<void(const Result &)> onComplete) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (worker_.joinable())
    return;
  onComplete_ = std::move(onComplete);
  {
    std::lock_guard<std::mutex> stateLock(statusMutex_);
    status_.waiting = queue_.size();
  }
  worker_ = std::thread(&DownloadManager::workerLoop, this);
}

DownloadManager::Status DownloadManager::status() const {
  std::lock_guard<std::mutex> lock(statusMutex_);
  return status_;
}

std::vector<DownloadManager::Result> DownloadManager::takeResults() {
  std::lock_guard<std::mutex> lock(statusMutex_);
  std::vector<Result> results;
  results.swap(results_);
  return results;
}

void DownloadManager::workerLoop() {
  for (;;) {
    QueuedDownload entry;
    {
      std::unique_lock<std::recursive_mutex> lock(mutex_);
      queueChanged_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
      if (stopping_)
        return;
      entry = queue_.front();
      activeUrl_ = entry.url;
      std::lock_guard<std::mutex> stateLock(statusMutex_);
      status_ = {entry.name, 0, 0, queue_.size() - 1, true};
    }

    Result result;
    result.entry = entry;
    result.resolvedUrl = entry.url;
    try {
      result.path = downloadBlocking(
          entry,
          [this](long long received, long long total) {
            std::lock_guard<std::mutex> lock(statusMutex_);
            status_.received = received;
            status_.total = total;
          },
          &result.error, &result.resolvedUrl);
      if (result.path.empty() && result.error.empty())
        result.error = "Download failed; see the log for details.";
      if (!result.path.empty() && onComplete_)
        onComplete_(result);
    } catch (const std::exception &ex) {
      result.error = ex.what();
      std::cerr << "[DL] Background download failed: " << result.error << "\n";
    }

    {
      std::lock_guard<std::recursive_mutex> lock(mutex_);
      // Failed downloads must not be retried in a tight loop. Selecting the
      // game again queues a fresh attempt.
      queue_.erase(std::remove_if(queue_.begin(), queue_.end(),
                                  [&](const QueuedDownload &q) {
                                    return q.url == entry.url;
                                  }),
                   queue_.end());
      if (result.path.empty() && !entry.xbox360Addon &&
          GameLibrary::systemFromName(entry.system) == SystemType::Xbox360) {
        const auto before = queue_.size();
        queue_.erase(std::remove_if(queue_.begin(), queue_.end(),
                                    [&](const QueuedDownload &q) {
                                      return q.parentUrl == entry.url;
                                    }),
                     queue_.end());
        if (queue_.size() != before) {
          result.error += " Associated add-ons were not downloaded.";
          std::cerr << "[DL] " << result.error << "\n";
        }
      }
      activeUrl_.clear();
      saveToDisk();
      std::lock_guard<std::mutex> stateLock(statusMutex_);
      status_ = {};
      status_.waiting = queue_.size();
      results_.push_back(std::move(result));
    }
  }
}

void DownloadManager::init(const std::string &queuePath,
                           const std::string &romsDir) {
  queuePath_ = queuePath;
  romsDir_ = romsDir;
  const char *configuredCookieFile = std::getenv("OMNICON_COOKIE_FILE");
  cookieFile_ =
      (configuredCookieFile && *configuredCookieFile)
          ? configuredCookieFile
          : (fs::path(queuePath).parent_path() / "archive_cookies.txt")
                .string();
  runtimeCookieFile_ =
      (fs::path(queuePath).parent_path() / "archive_cookies.runtime.txt")
          .string();

  // downloaded.json lives next to the queue file
  fs::path qp(queuePath);
  downloadedPath_ = (qp.parent_path() / "downloaded.json").string();
  settingsPath_ = (qp.parent_path() / "download_settings.json").string();

  if (!qp.parent_path().empty())
    fs::create_directories(qp.parent_path());
  fs::create_directories(romsDir_);
  loadFromDisk();
}

// ─── Persistence ─────────────────────────────────────────────────────────────

void DownloadManager::loadFromDisk() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  // Load queue
  {
    std::ifstream f(queuePath_);
    if (f) {
      std::ostringstream ss;
      ss << f.rdbuf();
      std::string json = ss.str();
      // Parse array of objects with regex
      std::regex objRe(R"(\{[^{}]+\})");
      for (auto it = std::sregex_iterator(json.begin(), json.end(), objRe);
           it != std::sregex_iterator(); ++it) {
        std::string obj = (*it).str();
        QueuedDownload qd;
        qd.id = static_cast<int>(jsonGetLL(obj, "id"));
        qd.name = jsonGetStr(obj, "name");
        qd.url = jsonGetStr(obj, "url");
        qd.system = jsonGetStr(obj, "system");
        qd.sizeBytes = jsonGetLL(obj, "sizeBytes");
        qd.queuedAt = jsonGetStr(obj, "queuedAt");
        qd.xbox360Addon = jsonGetLL(obj, "xbox360Addon") != 0;
        qd.parentUrl = jsonGetStr(obj, "parentUrl");
        if (!qd.url.empty())
          queue_.push_back(std::move(qd));
      }
    }
  }

  // Load downloaded map
  {
    std::ifstream f(downloadedPath_);
    if (f) {
      std::ostringstream ss;
      ss << f.rdbuf();
      std::string json = ss.str();
      std::regex pairRe(R"x("((?:[^"\\]|\\.)+)"\s*:\s*"((?:[^"\\]|\\.)*)")x");
      for (auto it = std::sregex_iterator(json.begin(), json.end(), pairRe);
           it != std::sregex_iterator(); ++it) {
        std::string url = jsonUnescape((*it)[1].str());
        std::string path = jsonUnescape((*it)[2].str());
        if (url.empty())
          continue;
        urlToLocal_[url] = path;
        if (invalidSwitch2Cache(romsDir_, path))
          std::cerr << "[DL] Cached Switch 2 file is not a game; re-download: "
                    << path << "\n";
        std::string urlLower = url;
        std::transform(urlLower.begin(), urlLower.end(), urlLower.begin(),
                       ::tolower);
        if (urlLower.find("pc_redump") != std::string::npos &&
            !ensurePcCue(path)) {
          std::cerr
              << "[DL] Existing PC download needs a valid cue descriptor: "
              << path << "\n";
        }
      }
    }
  }

  // Load storage limit and favorites
  {
    std::ifstream f(settingsPath_);
    if (f) {
      std::ostringstream ss;
      ss << f.rdbuf();
      const std::string json = ss.str();
      const long long limit = jsonGetLL(json, "maxStorageBytes");
      if (limit > 0)
        maxStorageBytes_ = limit;
      std::smatch parentsMatch;
      if (std::regex_search(
              json, parentsMatch,
              std::regex(
                  R"x("addonParents"\s*:\s*\[((?:"(?:\\.|[^"\\])*"|[^\]"])*)\])x"))) {
        const std::string objects = parentsMatch[1].str();
        const std::regex objectRe(R"x(\{(?:"(?:\\.|[^"\\])*"|[^{}"])*\})x");
        for (auto it =
                 std::sregex_iterator(objects.begin(), objects.end(), objectRe);
             it != std::sregex_iterator(); ++it) {
          const std::string addon = jsonGetStr(it->str(), "addon");
          const std::string parent = jsonGetStr(it->str(), "parent");
          if (!addon.empty() && !parent.empty())
            addonParents_[addon].insert(parent);
        }
      }
      std::smatch m;
      if (std::regex_search(
              json, m, std::regex(R"x("favorites"\s*:\s*\[([^\]]*)\])x"))) {
        const std::string list = m[1].str();
        std::regex strRe(R"x("((?:[^"\\]|\\.)*)")x");
        for (auto it = std::sregex_iterator(list.begin(), list.end(), strRe);
             it != std::sregex_iterator(); ++it) {
          const std::string path = normalizedPath(jsonUnescape((*it)[1].str()));
          if (!path.empty())
            favorites_.insert(path);
        }
      }
      for (const auto &queued : queue_)
        if (queued.xbox360Addon && !queued.parentUrl.empty())
          addonParents_[queued.url].insert(queued.parentUrl);
    }
  }
}

void DownloadManager::saveToDisk() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  managedPathsDirty_ = true; // every urlToLocal_ change is followed by a save
  if (queuePath_.empty())
    return;
  // Save queue
  {
    std::ofstream f(queuePath_);
    f << "[\n";
    for (size_t i = 0; i < queue_.size(); ++i) {
      const auto &q = queue_[i];
      f << "  {\"id\":" << q.id << ",\"name\":\"" << jsonEscape(q.name) << "\""
        << ",\"url\":\"" << jsonEscape(q.url) << "\""
        << ",\"system\":\"" << jsonEscape(q.system) << "\""
        << ",\"sizeBytes\":" << q.sizeBytes << ",\"queuedAt\":\""
        << jsonEscape(q.queuedAt)
        << "\",\"xbox360Addon\":" << (q.xbox360Addon ? 1 : 0)
        << ",\"parentUrl\":\"" << jsonEscape(q.parentUrl) << "\"}";
      if (i + 1 < queue_.size())
        f << ",";
      f << "\n";
    }
    f << "]\n";
    f.flush();
    if (!f)
      std::cerr << "[DL] Could not save download queue: " << queuePath_ << "\n";
  }
  // Save downloaded map
  {
    std::ofstream f(downloadedPath_);
    f << "{\n";
    bool first = true;
    for (const auto &kv : urlToLocal_) {
      if (!first)
        f << ",\n";
      first = false;
      f << "  \"" << jsonEscape(kv.first) << "\": \"" << jsonEscape(kv.second)
        << "\"";
    }
    f << "\n}\n";
    f.flush();
    if (!f)
      std::cerr << "[DL] Could not save downloaded file map: "
                << downloadedPath_ << "\n";
  }
  // Save storage limit and favorites
  {
    std::ofstream f(settingsPath_);
    f << "{\n  \"maxStorageBytes\": " << maxStorageBytes_
      << ",\n  \"favorites\": [";
    bool first = true;
    for (const auto &path : favorites_) {
      f << (first ? "\n" : ",\n") << "    \"" << jsonEscape(path) << "\"";
      first = false;
    }
    f << (first ? "]" : "\n  ]") << ",\n  \"addonParents\": [";
    first = true;
    for (const auto &addon : addonParents_)
      for (const auto &parent : addon.second) {
        f << (first ? "\n" : ",\n") << "    {\"addon\":\""
          << jsonEscape(addon.first) << "\",\"parent\":\"" << jsonEscape(parent)
          << "\"}";
        first = false;
      }
    f << (first ? "]" : "\n  ]") << "\n}\n";
    f.flush();
    if (!f)
      std::cerr << "[DL] Could not save download settings: " << settingsPath_
                << "\n";
  }
}

void DownloadManager::flush() { saveToDisk(); }

// ─── Public API ──────────────────────────────────────────────────────────────

std::string DownloadManager::localPath(const std::string &url) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  auto it = urlToLocal_.find(url);
  return (it != urlToLocal_.end() && isDownloaded(url)) ? it->second : "";
}

bool DownloadManager::isDownloaded(const std::string &url) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  auto it = urlToLocal_.find(url);
  if (it == urlToLocal_.end())
    return false;
  if (it->second.empty() || !fs::exists(it->second))
    return false;
  if (invalidSwitch2Cache(romsDir_, it->second))
    return false;
  if (const fs::path root = ps4::managedRoot(romsDir_, it->second);
      !root.empty() && fs::is_directory(it->second)) {
    fs::path target;
    std::string error;
    if (!ps4::resolveGame(it->second, target, error)) {
      std::cerr << "[DL] Invalid cached PS4 game: " << error << "\n";
      return false;
    }
    if (const fs::path root = ps5::managedRoot(romsDir_, it->second);
        !root.empty() && fs::is_directory(it->second)) {
      fs::path target;
      std::string error;
      if (!ps5::resolveGame(it->second, target, error)) {
        std::cerr << "[DL] Invalid cached PS5 game: " << error << "\n";
        return false;
      }
    }
  }
  if (!managedXbox360AddonRoot(romsDir_, it->second).empty() ||
      addonParents_.count(url) != 0) {
    std::vector<xbox360::Package> packages;
    std::string error;
    if (!xbox360::findAddons(it->second, packages, error)) {
      std::cerr << "[DL] Invalid cached add-on: " << error << "\n";
      return false;
    }
  }
  if (lowerCopy(fs::path(it->second).extension().string()) == ".cue") {
    std::string error;
    if (!disc::completeCue(it->second, error)) {
      std::cerr << "[DL] Incomplete cached disc: " << error << "\n";
      return false;
    }
  }
  return true;
}

void DownloadManager::enqueue(const QueuedDownload &entry) {
  enqueueBatch({entry});
}

void DownloadManager::enqueueBatch(const std::vector<QueuedDownload> &entries) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  for (const auto &entry : entries) {
    if (entry.url.empty()) {
      std::cerr << "[DL] Cannot queue a download without a URL.\n";
      continue;
    }
    if (entry.xbox360Addon && !entry.parentUrl.empty())
      addonParents_[entry.url].insert(entry.parentUrl);
    if (isDownloaded(entry.url) ||
        std::any_of(queue_.begin(), queue_.end(), [&](const QueuedDownload &q) {
          return q.url == entry.url;
        }))
      continue;
    QueuedDownload qd = entry;
    if (qd.queuedAt.empty())
      qd.queuedAt = isoTimestamp();
    queue_.push_back(std::move(qd));
  }
  saveToDisk();
  {
    std::lock_guard<std::mutex> stateLock(statusMutex_);
    const bool activeQueued = std::any_of(
        queue_.begin(), queue_.end(),
        [this](const QueuedDownload &q) { return q.url == activeUrl_; });
    status_.waiting = queue_.size() - (activeQueued ? 1 : 0);
  }
  queueChanged_.notify_one();
}

void DownloadManager::dequeue(const std::string &url) {
  if (url.empty())
    return;
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (url == activeUrl_) {
    std::cerr << "[DL] Cannot remove an active download.\n";
    return;
  }

  // Delete the local file if one exists
  auto it = urlToLocal_.find(url);
  if (it != urlToLocal_.end() && !it->second.empty()) {
    const std::string localFile = it->second;
    std::error_code ec;
    const fs::path discRoot = disc::managedRoot(romsDir_, localFile);
    const fs::path addonRoot = managedXbox360AddonRoot(romsDir_, localFile);
    const fs::path ps4Root = ps4::managedRoot(romsDir_, localFile);
    const fs::path ps5Root = ps5::managedRoot(romsDir_, localFile);
    const fs::path switch2Root = switch2::managedRoot(romsDir_, localFile);
    if (!addonRoot.empty())
      fs::remove_all(addonRoot, ec);
    else if (!ps4Root.empty())
      fs::remove_all(ps4Root, ec);
    else if (!ps5Root.empty())
      fs::remove_all(ps5Root, ec);
    else if (!switch2Root.empty())
      fs::remove_all(switch2Root, ec);
    else if (discRoot.empty())
      fs::remove(localFile, ec);
    else
      fs::remove_all(discRoot, ec);
    if (!ec) {
      std::cout << "[DL] Deleted local file: " << localFile << "\n";
      favorites_.erase(normalizedPath(localFile));
      for (auto mapIt = urlToLocal_.begin(); mapIt != urlToLocal_.end();) {
        if (mapIt->second == localFile)
          mapIt = urlToLocal_.erase(mapIt);
        else
          ++mapIt;
      }
    } else {
      std::cerr << "[DL] Could not delete " << localFile << ": " << ec.message()
                << "\n";
    }
  }

  // Remove from the pending queue
  queue_.erase(
      std::remove_if(queue_.begin(), queue_.end(),
                     [&](const QueuedDownload &q) { return q.url == url; }),
      queue_.end());

  saveToDisk();
  {
    std::lock_guard<std::mutex> stateLock(statusMutex_);
    const bool activeQueued = std::any_of(
        queue_.begin(), queue_.end(),
        [this](const QueuedDownload &q) { return q.url == activeUrl_; });
    status_.waiting = queue_.size() - (activeQueued ? 1 : 0);
  }
}

// ─── Storage management
// ───────────────────────────────────────────────────────

long long DownloadManager::usedStorageBytes() const {
  std::string romsDir;
  {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    romsDir = romsDir_;
  }
  if (romsDir.empty() || !fs::exists(romsDir))
    return 0;
  long long total = 0;
  std::error_code ec;
  for (const auto &de : fs::recursive_directory_iterator(romsDir, ec))
    if (!de.is_directory(ec))
      total += static_cast<long long>(de.file_size(ec));
  return total;
}

long long DownloadManager::managedBytes(const std::string &path) const {
  std::error_code ec;
  fs::path root = disc::managedRoot(romsDir_, path);
  if (root.empty())
    root = managedXbox360AddonRoot(romsDir_, path);
  if (root.empty())
    root = ps4::managedRoot(romsDir_, path);
  if (root.empty())
    root = ps5::managedRoot(romsDir_, path);
  if (root.empty())
    root = switch2::managedRoot(romsDir_, path);
  if (root.empty()) {
    const auto size = fs::file_size(path, ec);
    return ec ? 0 : static_cast<long long>(size);
  }
  long long total = 0;
  for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end;
       it.increment(ec)) {
    std::error_code fileError;
    if (it->is_regular_file(fileError)) {
      const auto size = it->file_size(fileError);
      if (!fileError)
        total += static_cast<long long>(size);
    }
  }
  return total;
}

bool DownloadManager::isFavoritePathLocked(const std::string &path) const {
  return !path.empty() && favorites_.count(normalizedPath(path)) != 0;
}

bool DownloadManager::ensureSpace(long long neededBytes,
                                  std::string *reasonOut) {
  std::lock_guard<std::mutex> spaceLock(spaceMutex_);
  long long used = usedStorageBytes();
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  const long long limit = maxStorageBytes_;
  if (used + neededBytes <= limit)
    return true;

  // Collect non-favorited downloads sorted by queuedAt (oldest first)
  struct CandidateFile {
    std::string url;
    std::string path;
    std::string queuedAt;
    long long bytes;
  };
  std::vector<CandidateFile> candidates;
  std::set<std::string> seenPaths;
  long long evictableBytes = 0;
  long long favoriteBytes = 0;
  size_t favoriteCount = 0;
  std::set<std::string> activeParents;
  for (const auto &queued : queue_)
    if (!queued.parentUrl.empty())
      activeParents.insert(queued.parentUrl);
  std::map<std::string, bool> protectedPaths;
  std::map<std::string, bool> favoritePaths;
  for (const auto &kv : urlToLocal_) {
    const std::string path = normalizedPath(kv.second);
    if (path.empty())
      continue;
    protectedPaths[path] =
        protectedPaths[path] || activeParents.count(kv.first) != 0;
    favoritePaths[path] =
        favoritePaths[path] || isFavoritePathLocked(kv.second);
    const auto parents = addonParents_.find(kv.first);
    if (parents == addonParents_.end())
      continue;
    for (const auto &parent : parents->second) {
      protectedPaths[path] =
          protectedPaths[path] || activeParents.count(parent) != 0;
      const auto game = urlToLocal_.find(parent);
      if (game != urlToLocal_.end() && isFavoritePathLocked(game->second))
        favoritePaths[path] = true;
    }
  }
  for (const auto &kv : urlToLocal_) {
    if (kv.second.empty() || !fs::exists(kv.second))
      continue;
    // Several URLs (e.g. archive.org fallbacks) can map to one file.
    if (!seenPaths.insert(normalizedPath(kv.second)).second)
      continue;
    const long long bytes = managedBytes(kv.second);
    const bool protectedFile = protectedPaths[normalizedPath(kv.second)];
    const bool favorited = favoritePaths[normalizedPath(kv.second)];
    if (favorited || protectedFile) {
      favoriteBytes += bytes;
      if (isFavoritePathLocked(kv.second))
        ++favoriteCount;
      continue;
    }
    // Find queuedAt in queue_
    std::string qa;
    for (const auto &q : queue_)
      if (q.url == kv.first) {
        qa = q.queuedAt;
        break;
      }
    candidates.push_back({kv.first, kv.second, qa, bytes});
    evictableBytes += bytes;
  }

  // Favorites are never evicted: when deleting every other download still
  // cannot make room, cancel instead of deleting anything.
  if (used - evictableBytes + neededBytes > limit) {
    std::string reason = std::string(kStorageLimitError) + ": needs " +
                         formatBytes(neededBytes) + " but only " +
                         formatBytes(limit - (used - evictableBytes)) +
                         " of the " + formatBytes(limit) +
                         " download allotment can be freed";
    if (favoriteCount > 0)
      reason += " (" + std::to_string(favoriteCount) +
                " favorited game(s) use " + formatBytes(favoriteBytes) + ")";
    reason += ". Unfavorite games or increase the space maximum with "
              "'storage-limit <GB>' in the REPL.";
    std::cerr << "[DL] " << reason << "\n";
    if (reasonOut)
      *reasonOut = reason;
    return false;
  }

  std::sort(candidates.begin(), candidates.end(),
            [](const CandidateFile &a, const CandidateFile &b) {
              return a.queuedAt < b.queuedAt;
            });

  for (const auto &c : candidates) {
    if (used + neededBytes <= limit)
      break;
    std::error_code ec;
    const fs::path discRoot = disc::managedRoot(romsDir_, c.path);
    const fs::path addonRoot = managedXbox360AddonRoot(romsDir_, c.path);
    const fs::path ps4Root = ps4::managedRoot(romsDir_, c.path);
    const fs::path ps5Root = ps5::managedRoot(romsDir_, c.path);
    const fs::path switch2Root = switch2::managedRoot(romsDir_, c.path);
    if (!addonRoot.empty())
      fs::remove_all(addonRoot, ec);
    else if (!ps4Root.empty())
      fs::remove_all(ps4Root, ec);
    else if (!ps5Root.empty())
      fs::remove_all(ps5Root, ec);
    else if (!switch2Root.empty())
      fs::remove_all(switch2Root, ec);
    else if (discRoot.empty())
      fs::remove(c.path, ec);
    else
      fs::remove_all(discRoot, ec);
    if (!ec) {
      used -= c.bytes;
      for (auto mapIt = urlToLocal_.begin(); mapIt != urlToLocal_.end();) {
        if (mapIt->second == c.path)
          mapIt = urlToLocal_.erase(mapIt);
        else
          ++mapIt;
      }
      // Do NOT remove from queue_ — the game entry stays in the library
      // and can be re-downloaded when selected again.
      std::cout << "[DL] Evicted " << c.path << " to free space.\n";
    }
  }
  saveToDisk();
  const bool fits = used + neededBytes <= limit;
  if (!fits && reasonOut)
    *reasonOut = std::string(kStorageLimitError) +
                 ": could not free enough space in the " + formatBytes(limit) +
                 " download allotment. Unfavorite games or increase the "
                 "space maximum with 'storage-limit <GB>' in the REPL.";
  return fits;
}

// ─── Favorites / storage allotment ───────────────────────────────────────────

bool DownloadManager::setFavorite(const std::string &romPath,
                                  const std::string &url, bool favorite) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::string path;
  const std::string wanted = normalizedPath(romPath);
  if (!wanted.empty())
    for (const auto &kv : urlToLocal_)
      if (normalizedPath(kv.second) == wanted) {
        path = wanted;
        break;
      }
  if (path.empty() && !url.empty()) {
    auto it = urlToLocal_.find(url);
    if (it != urlToLocal_.end())
      path = normalizedPath(it->second);
  }
  if (favorite && (path.empty() || !fs::exists(path)))
    return false;
  if (path.empty()) // unfavoriting a path that is no longer managed
    path = wanted;
  if (path.empty())
    return false;
  const bool changed =
      favorite ? favorites_.insert(path).second : favorites_.erase(path) != 0;
  if (changed)
    saveToDisk();
  return true;
}

bool DownloadManager::isFavorite(const std::string &romPath,
                                 const std::string &url) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (favorites_.empty())
    return false;
  if (isFavoritePathLocked(romPath))
    return true;
  if (url.empty())
    return false;
  auto it = urlToLocal_.find(url);
  return it != urlToLocal_.end() && isFavoritePathLocked(it->second);
}

std::vector<std::string> DownloadManager::favorites() const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return {favorites_.begin(), favorites_.end()};
}

bool DownloadManager::isManagedDownload(const std::string &romPath,
                                        const std::string &url) const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (!url.empty()) {
    auto it = urlToLocal_.find(url);
    if (it != urlToLocal_.end() && !it->second.empty())
      return true;
  }
  if (romPath.empty())
    return false;
  if (managedPathsDirty_) {
    managedPaths_.clear();
    for (const auto &kv : urlToLocal_)
      if (!kv.second.empty())
        managedPaths_.insert(normalizedPath(kv.second));
    managedPathsDirty_ = false;
  }
  return managedPaths_.count(normalizedPath(romPath)) != 0;
}

DownloadManager::StorageInfo DownloadManager::storageInfo() const {
  StorageInfo info;
  info.usedBytes = usedStorageBytes();
  std::set<std::string> favorites;
  {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    info.maxBytes = maxStorageBytes_;
    favorites = favorites_;
  }
  for (const auto &path : favorites) {
    if (!fs::exists(path))
      continue;
    info.favoriteBytes += managedBytes(path);
    ++info.favoriteCount;
  }
  return info;
}

long long DownloadManager::maxStorageBytes() const {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return maxStorageBytes_;
}

bool DownloadManager::setMaxStorageBytes(long long bytes) {
  if (bytes <= 0)
    return false;
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  maxStorageBytes_ = bytes;
  saveToDisk();
  return true;
}

// ─── Extraction ──────────────────────────────────────────────────────────────

std::string DownloadManager::extractRom(
    const std::string &archivePath, const std::string &destDir,
    bool allowGbaFallback, bool preferPcContent,
    const std::function<void(long long, long long)> &progress) {
  std::string arcExt = fs::path(archivePath).extension().string();
  std::transform(arcExt.begin(), arcExt.end(), arcExt.begin(), ::tolower);

  std::string foundFile;
  auto isRomCandidate = [&](const std::string &fname) {
    std::string ext = fs::path(fname).extension().string();
    if (!ext.empty())
      ext = ext.substr(1);
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    if (preferPcContent)
      return ext == "bin" || ext == "exe";
    if (std::find(kRomExts.begin(), kRomExts.end(), ext) != kRomExts.end()) {
      return true;
    }
    if (extraSystemKnowsExtension(ext))
      return true;
    return allowGbaFallback && (ext.empty() || ext == "bin");
  };

  if (arcExt == ".7z" || arcExt == ".rar" || arcExt == ".gz" ||
      arcExt == ".bz2" || arcExt == ".xz") {
    // ── 7z branch ──────────────────────────────────────────────────────
    // Prefer CLI tools if available; fall back to Python py7zr when absent.
    std::string sevenZipCmd;
    if (system("7z i >/dev/null 2>&1") == 0) { // NOLINT
      sevenZipCmd = "7z";
    } else if (system("7zz i >/dev/null 2>&1") == 0) { // NOLINT
      sevenZipCmd = "7zz";
    } else if (system("7zr i >/dev/null 2>&1") == 0) { // NOLINT
      sevenZipCmd = "7zr";
    }

    if (!sevenZipCmd.empty()) {
      // "7z l -ba -slt" emits one block per entry; "Path = <name>" lines
      // contain the member filename without extra column formatting.
      std::string listCmd = sevenZipCmd + " l -ba -slt " +
                            shellQuote(archivePath) + " 2>/dev/null";
      FILE *f = popen(listCmd.c_str(), "r");
      if (!f)
        return "";
      char buf[2048];
      while (fgets(buf, sizeof(buf), f)) {
        std::string line(buf);
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
          line.pop_back();
        if (line.rfind("Path = ", 0) != 0)
          continue;
        std::string fname = line.substr(7);
        if (fname.empty() || fname.back() == '/')
          continue;
        if (isRomCandidate(fname))
          foundFile = fname;
        if (!foundFile.empty())
          break;
      }
      pclose(f);
      if (foundFile.empty())
        return "";
      if (!isSafeArchiveMember(foundFile)) {
        std::cerr << "[DL] Refusing unsafe archive member path: " << foundFile
                  << "\n";
        return "";
      }

      // -aoa = overwrite all without prompt; -o<dir> has no space in 7z syntax
      std::string extractCmd =
          sevenZipCmd + " e -mmt=on -bso0 -bsp1 -aoa -o" + shellQuote(destDir) +
          " " + shellQuote(archivePath) + " " + shellQuote(foundFile);
      if (!runSevenZipExtraction(extractCmd, progress))
        return "";
    } else {
      std::string extList;
      for (size_t i = 0; i < kRomExts.size(); ++i) {
        if (i)
          extList += ',';
        extList += kRomExts[i];
      }

      std::string pyList =
          "python3 -c \""
          "import sys,os;"
          "import py7zr;"
          "z=py7zr.SevenZipFile(sys.argv[1],mode='r');"
          "exts={e for e in sys.argv[2].split(',')};"
          "names=[n for n in z.getnames() if not n.endswith('/') and "
          "((sys.argv[4]=='1' and os.path.splitext(n)[1].lstrip('.').lower() "
          "in ('bin','exe')) or "
          "(sys.argv[4]!='1' and (os.path.splitext(n)[1].lstrip('.').lower() "
          "in exts or "
          "(sys.argv[3]=='1' and os.path.splitext(n)[1].lstrip('.').lower() in "
          "('','bin')))))];"
          "z.close();"
          "print(names[0] if names else '')\" " +
          shellQuote(archivePath) + " '" + extList + "' '" +
          (allowGbaFallback ? "1" : "0") + "' '" +
          (preferPcContent ? "1" : "0") + "' 2>/dev/null";
      FILE *f = popen(pyList.c_str(), "r");
      if (!f)
        return "";
      char buf[2048] = {};
      if (fgets(buf, sizeof(buf), f)) {
        foundFile = buf;
        while (!foundFile.empty() &&
               (foundFile.back() == '\n' || foundFile.back() == '\r'))
          foundFile.pop_back();
      }
      pclose(f);
      if (foundFile.empty())
        return "";
      if (!isSafeArchiveMember(foundFile)) {
        std::cerr << "[DL] Refusing unsafe archive member path: " << foundFile
                  << "\n";
        return "";
      }

      std::string pyExtract =
          "python3 -c \""
          "import sys;"
          "import py7zr;"
          "z=py7zr.SevenZipFile(sys.argv[1],mode='r');"
          "z.extract(path=sys.argv[3], targets=[sys.argv[2]]);"
          "z.close()\" " +
          shellQuote(archivePath) + " " + shellQuote(foundFile) + " " +
          shellQuote(destDir) + " 2>/dev/null";
      if (system(pyExtract.c_str()) != 0)
        return ""; // NOLINT
    }
  } else {
    // ── zip branch (default) ────────────────────────────────────────────
    // Prefer unzip (fast C tool); fall back to Python zipfile if absent.
    bool haveUnzip = (system("unzip -v >/dev/null 2>&1") == 0); // NOLINT

    if (haveUnzip) {
      // Use "unzip -Z1" (zipinfo short format) to get one clean filename
      // per line, avoiding column-based parsing that breaks on names with
      // spaces.
      std::string listCmd =
          "unzip -Z1 " + shellQuote(archivePath) + " 2>/dev/null";
      FILE *f = popen(listCmd.c_str(), "r");
      if (!f)
        return "";
      char buf[2048];
      while (fgets(buf, sizeof(buf), f)) {
        std::string fname(buf);
        while (!fname.empty() && (fname.back() == '\n' || fname.back() == '\r'))
          fname.pop_back();
        if (fname.empty() || fname.back() == '/')
          continue;
        if (isRomCandidate(fname))
          foundFile = fname;
        if (!foundFile.empty())
          break;
      }
      pclose(f);
      if (foundFile.empty())
        return "";
      if (!isSafeArchiveMember(foundFile)) {
        std::cerr << "[DL] Refusing unsafe archive member path: " << foundFile
                  << "\n";
        return "";
      }

      // Shell quoting does not disable unzip's own wildcard matching.
      std::string memberPattern;
      for (char c : foundFile) {
        if (c == '\\' || c == '[' || c == ']' || c == '*' || c == '?')
          memberPattern += '\\';
        memberPattern += c;
      }
      std::string extractCmd = "unzip -j -o " + shellQuote(archivePath) + " " +
                               shellQuote(memberPattern) + " -d " +
                               shellQuote(destDir);
      if (system(extractCmd.c_str()) != 0) { // NOLINT
        std::cerr << "[DL] unzip failed to extract archive member: "
                  << foundFile << "\n";
        return "";
      }
    } else {
      // ── Python zipfile fallback ───────────────────────────────────────
      // Build a comma-separated list of allowed extensions for the script.
      std::string extList;
      for (size_t i = 0; i < kRomExts.size(); ++i) {
        if (i)
          extList += ',';
        extList += kRomExts[i];
      }
      // List zip members and pick the first ROM file.
      std::string pyList =
          "python3 -c \""
          "import zipfile,sys,os;"
          "z=zipfile.ZipFile(sys.argv[1]);"
          "exts={e for e in sys.argv[2].split(',')};"
          "names=[n for n in z.namelist() if not n.endswith('/') and "
          "((sys.argv[4]=='1' and os.path.splitext(n)[1].lstrip('.').lower() "
          "in ('bin','exe')) or "
          "(sys.argv[4]!='1' and (os.path.splitext(n)[1].lstrip('.').lower() "
          "in exts or "
          "(sys.argv[3]=='1' and os.path.splitext(n)[1].lstrip('.').lower() in "
          "('','bin')))))];"
          "print(names[0] if names else '')\" " +
          shellQuote(archivePath) + " '" + extList + "' '" +
          (allowGbaFallback ? "1" : "0") + "' '" +
          (preferPcContent ? "1" : "0") + "' 2>/dev/null";
      FILE *f = popen(pyList.c_str(), "r");
      if (!f)
        return "";
      char buf[2048] = {};
      if (fgets(buf, sizeof(buf), f)) {
        foundFile = buf;
        while (!foundFile.empty() &&
               (foundFile.back() == '\n' || foundFile.back() == '\r'))
          foundFile.pop_back();
      }
      pclose(f);
      if (foundFile.empty())
        return "";
      if (!isSafeArchiveMember(foundFile)) {
        std::cerr << "[DL] Refusing unsafe archive member path: " << foundFile
                  << "\n";
        return "";
      }

      std::string pyExtract = "python3 -c \""
                              "import zipfile,sys;"
                              "z=zipfile.ZipFile(sys.argv[1]);"
                              "z.extract(sys.argv[2],sys.argv[3])\" " +
                              shellQuote(archivePath) + " " +
                              shellQuote(foundFile) + " " +
                              shellQuote(destDir) + " 2>/dev/null";
      if (system(pyExtract.c_str()) != 0)
        return ""; // NOLINT
    }
  }

  fs::path extractedPath = fs::path(destDir) / fs::path(foundFile).filename();
  if (!fs::is_regular_file(extractedPath)) {
    const fs::path nestedPath = fs::path(destDir) / fs::path(foundFile);
    if (fs::is_regular_file(nestedPath))
      extractedPath = nestedPath;
  }
  if (!fs::is_regular_file(extractedPath)) {
    std::cerr << "[DL] Archive extraction completed but ROM was not found at "
              << extractedPath << "\n";
    return "";
  }
  return extractedPath.string();
}

// ─── Download ────────────────────────────────────────────────────────────────

static int curlExitCode(int status) {
#if defined(_WIN32)
  return status;
#else
  return status >= 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

static int readCurlOutput(const char *path, std::string &error) {
  std::ifstream input(path);
  if (!input) {
    std::cerr << "[DL] Could not read curl diagnostics: " << path << "\n";
    return 0;
  }
  int httpStatus = 0;
  std::string line, previous;
  const std::string marker = "OMNICON_HTTP_STATUS:";
  while (std::getline(input, line)) {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    if (line.compare(0, marker.size(), marker) == 0 &&
        line.size() == marker.size() + 3 &&
        line.find_first_not_of("0123456789", marker.size()) ==
            std::string::npos) {
      httpStatus = std::stoi(line.substr(marker.size()));
    } else if (!line.empty() && line != previous) {
      if (!error.empty())
        error += '\n';
      error += line;
      previous = line;
    }
  }
  if (input.bad())
    std::cerr << "[DL] Could not fully read curl diagnostics: " << path << "\n";
  return httpStatus;
}

static std::string downloadFailure(int exitCode, int httpStatus,
                                   const std::string &details) {
  std::string message;
  if (exitCode == 22 && (httpStatus == 401 || httpStatus == 403)) {
    message = "Access denied (HTTP " + std::to_string(httpStatus) +
              "). Check that your account is allowed to download this file "
              "and that any configured session cookies are current. "
              "Retrying alone will not grant access.";
  } else if (exitCode == 28) {
    message = "Connection or transfer timed out after automatic retries. "
              "Check your network and the source site's availability, then "
              "retry.";
  } else if (exitCode == 22 && httpStatus == 404) {
    message =
        "File not found (HTTP 404). Verify the source link before retrying.";
  } else {
    message = "Download failed (curl exit " + std::to_string(exitCode) + ").";
  }
  if (!details.empty())
    message += "\n" + details;
  return message;
}

std::string DownloadManager::downloadBlocking(
    const QueuedDownload &entry,
    std::function<void(long long, long long)> progress, std::string *errorOut,
    std::string *resolvedUrlOut) {

  if (entry.url.empty())
    return "";

  // ── Check state and space before building the temporary path ──────────────
  std::string tmpPath;
  std::string tempLabel;
  {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (isDownloaded(entry.url))
      return urlToLocal_[entry.url];
  }
  const long long spaceNeeded =
      (entry.sizeBytes > 0) ? entry.sizeBytes : 500LL * 1024 * 1024;
  std::string spaceError;
  if (!ensureSpace(spaceNeeded, &spaceError)) {
    std::cerr << "[DL] Download cancelled for " << entry.name << ".\n";
    if (errorOut)
      *errorOut = spaceError.empty() ? "Not enough disk space for the download."
                                     : spaceError;
    return "";
  }
  {
    std::lock_guard<std::recursive_mutex> lock(mutex_);

    // Already downloaded?
    if (isDownloaded(entry.url))
      return urlToLocal_[entry.url];

    // Ensure destination directory exists
    if (!fs::exists(romsDir_))
      fs::create_directories(romsDir_);

    // Build safe temp file path.
    // Strip query/fragment before extracting filename so extensions survive.
    std::string cleanUrl = entry.url;
    auto qpos = cleanUrl.find_first_of("?#");
    if (qpos != std::string::npos)
      cleanUrl.resize(qpos);
    std::string safeName;
    for (char c : fs::path(cleanUrl).filename().string()) {
      safeName += (std::isalnum(static_cast<unsigned char>(c)) || c == '.' ||
                   c == '-' || c == '_')
                      ? c
                      : '_';
    }
    if (safeName.empty())
      safeName = "download";
    const std::string extension = fs::path(safeName).extension().string();
    tmpPath = createTempFile(romsDir_, extension, tempTitle(entry.name));
    if (tmpPath.empty()) {
      const std::string message =
          "Could not create a temporary download file in " + romsDir_;
      std::cerr << "[DL] " << message << "\n";
      if (errorOut)
        *errorOut = message;
      return "";
    }
    const std::string prefix = "_omnicon_download_";
    tempLabel = fs::path(tmpPath).stem().string().substr(prefix.size());
  }

  // ── UNLOCKED: perform network download ───────────────────────────────

  // Build curl command — progress written to a temp file we poll
  char progressTmp[] = "/tmp/omnicon_curl_prog_XXXXXX";
  int pfd = mkstemp(progressTmp);
  if (pfd < 0) {
    const std::string message = "Could not create download diagnostics file.";
    std::cerr << "[DL] " << message << "\n";
    if (errorOut)
      *errorOut = message;
    unlink(tmpPath.c_str());
    return "";
  }
  close(pfd);

  // Derive the URL origin for use as a Referer (satisfies hotlink-protection
  // checks).
  std::string referer = entry.url;
  {
    auto p = referer.find("://");
    if (p != std::string::npos) {
      auto s = referer.find('/', p + 3);
      referer =
          (s != std::string::npos) ? referer.substr(0, s + 1) : referer + "/";
    }
  }

  std::string downloadUrlUsed = entry.url;
  std::string curlCmd =
      "curl --location --fail --silent --show-error"
      " --user-agent 'Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36"
      " (KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36'" +
      cookieOption(cookieFile_, runtimeCookieFile_) + " --referer " +
      shellQuote(referer) +
      " --connect-timeout 30 --speed-limit 1024 --speed-time 90"
      " --retry 3 --retry-delay 2"
      " --write-out '\\nOMNICON_HTTP_STATUS:%{http_code}\\n'"
      " -o " +
      shellQuote(tmpPath) + " " + shellQuote(entry.url) + " >" +
      shellQuote(progressTmp) + " 2>&1";

  long long progressTotal = 0;
  HttpHeaders headHeaders;
  // The database size is often missing or wrong (large Wii U archives are
  // several GB), which pinned the bar at 99%. Ask the server for the real size.
  {
    std::string headCmd = "curl --location --silent --head --max-time 20"
                          " --user-agent 'Mozilla/5.0 (X11; Linux x86_64)'" +
                          cookieOption(cookieFile_, runtimeCookieFile_) + " " +
                          shellQuote(entry.url) + " 2>/dev/null";
    if (FILE *hp = popen(headCmd.c_str(), "r")) {
      char line[1024];
      std::ostringstream rawHeaders;
      while (fgets(line, sizeof line, hp))
        rawHeaders << line;
      pclose(hp);
      std::istringstream input(rawHeaders.str());
      headHeaders = readHttpHeaders(input);
      if (headHeaders.length > 0)
        progressTotal = headHeaders.length;
    }
  }

  if (progress)
    progress(0, progressTotal);

  auto runCurl = [&](const std::string &command, long long total,
                     const std::string &outputPath) {
    if (!progress)
      return system(command.c_str()); // NOLINT
    std::mutex doneMutex;
    std::condition_variable doneChanged;
    bool done = false;
    int exitCode = 0;
    std::thread curlThread([&]() {
      const int result = system(command.c_str()); // NOLINT
      {
        std::lock_guard<std::mutex> lock(doneMutex);
        exitCode = result;
        done = true;
      }
      doneChanged.notify_one();
    });
    for (;;) {
      std::error_code fsec;
      long long current = 0;
      if (fs::exists(outputPath, fsec)) {
        const auto size = fs::file_size(outputPath, fsec);
        if (!fsec)
          current = static_cast<long long>(size);
      }
      if (total > 0 && current >= total)
        current = total - 1;
      progress(current, total);
      std::unique_lock<std::mutex> lock(doneMutex);
      if (doneChanged.wait_for(lock, std::chrono::milliseconds(150),
                               [&] { return done; }))
        break;
    }
    curlThread.join();
    return exitCode;
  };
  bool parallel = false;
  constexpr long long minParallelSize = 8LL * 1024 * 1024;
  if ((entry.url.rfind("http://", 0) == 0 ||
       entry.url.rfind("https://", 0) == 0) &&
      headHeaders.status == 200 && headHeaders.ranges == "bytes" &&
      headHeaders.length >= minParallelSize && headHeaders.etag.size() >= 2 &&
      headHeaders.etag.front() == '"' && headHeaders.etag.back() == '"') {
    std::error_code ec;
    const auto space = fs::space(romsDir_, ec);
    const auto used = usedStorageBytes();
    const auto remaining = maxStorageBytes() - used;
    const bool hasCacheSpace =
        remaining >= 0 && headHeaders.length <= remaining / 2;
    if (!ec &&
        static_cast<uintmax_t>(headHeaders.length) <= space.available / 2 &&
        hasCacheSpace)
      parallel = downloadRanges(entry.url, referer, cookieFile_, romsDir_,
                                tmpPath, tempLabel, headHeaders, progress);
  }
  int rc = parallel ? 0 : runCurl(curlCmd, progressTotal, tmpPath);

  // Read curl's error output before deleting the temp file
  std::string curlError;
  int httpStatus = readCurlOutput(progressTmp, curlError);
  unlink(progressTmp);

  if (rc != 0) {
    std::cerr << "[DL] curl failed for " << entry.url << " (exit "
              << curlExitCode(rc) << ", HTTP " << httpStatus << ")";
    if (!curlError.empty())
      std::cerr << "\n[DL] curl error: " << curlError;
    std::cerr << "\n";

    const bool fromArchiveOrg = std::regex_search(
        entry.url, std::regex(R"(^https?://archive\.org/download/)"));
    if (fromArchiveOrg && curlExitCode(rc) == 22 && httpStatus == 404) {
      std::string altUrl =
          archiveOrgFixUrl(entry.url, cookieFile_, runtimeCookieFile_);
      if (!altUrl.empty() && altUrl != entry.url) {
        std::cout << "[DL] Retrying with corrected URL...\n";
        if (progress)
          progress(0, 0);
        // Re-use the same tmpPath; rebuild the command with the new URL
        std::string altReferer = altUrl;
        {
          auto p = altReferer.find("://");
          if (p != std::string::npos) {
            auto s = altReferer.find('/', p + 3);
            altReferer = (s != std::string::npos) ? altReferer.substr(0, s + 1)
                                                  : altReferer + "/";
          }
        }
        char p2tmp[] = "/tmp/omnicon_curl_prog_XXXXXX";
        int p2fd = mkstemp(p2tmp);
        if (p2fd < 0) {
          std::cerr << "[DL] Could not create fallback download diagnostics.\n";
          if (errorOut)
            *errorOut = "Could not create fallback download diagnostics file.";
          unlink(tmpPath.c_str());
          return "";
        }
        close(p2fd);
        std::string altCmd =
            "curl --location --fail --silent --show-error"
            " --user-agent 'Mozilla/5.0 (X11; Linux x86_64)"
            " AppleWebKit/537.36 (KHTML, like Gecko)"
            " Chrome/124.0.0.0 Safari/537.36'" +
            cookieOption(cookieFile_, runtimeCookieFile_) + " --referer " +
            shellQuote(altReferer) +
            " --connect-timeout 30 --speed-limit 1024 --speed-time 90"
            " --retry 2 --retry-delay 2"
            " --write-out '\\nOMNICON_HTTP_STATUS:%{http_code}\\n'"
            " -o " +
            shellQuote(tmpPath) + " " + shellQuote(altUrl) + " >" +
            shellQuote(p2tmp) + " 2>&1";
        int rc2 = runCurl(altCmd, 0, tmpPath);
        std::string altError;
        const int altHttpStatus = readCurlOutput(p2tmp, altError);
        unlink(p2tmp);
        if (rc2 == 0) {
          // Fallback succeeded — clear error state and let the
          // extraction logic below handle the downloaded file.
          rc = 0;
          curlError.clear();
          downloadUrlUsed = altUrl;
          if (resolvedUrlOut)
            *resolvedUrlOut = altUrl;
          goto download_succeeded; // NOLINT
        } else {
          std::cerr << "[DL] Fallback also failed";
          if (!altError.empty())
            std::cerr << ": " << altError;
          std::cerr << "\n";
          rc = rc2;
          httpStatus = altHttpStatus;
          curlError = altError;
        }
      }
    }

    if (errorOut)
      *errorOut = downloadFailure(curlExitCode(rc), httpStatus, curlError);
    unlink(tmpPath.c_str());
    return "";
  }
download_succeeded:

  std::error_code fileError;
  const auto downloadedSize = fs::file_size(tmpPath, fileError);
  if (fileError || downloadedSize == 0) {
    const std::string message =
        fileError ? "Could not inspect downloaded file: " + fileError.message()
                  : "Downloaded file is empty.";
    std::cerr << "[DL] " << message << "\n";
    if (errorOut)
      *errorOut = message;
    unlink(tmpPath.c_str());
    return "";
  }

  if (progress)
    progress(progressTotal, progressTotal);

  // Determine if it's an archive
  std::string successfulUrlPath = downloadUrlUsed;
  const auto queryPos = successfulUrlPath.find_first_of("?#");
  if (queryPos != std::string::npos)
    successfulUrlPath.resize(queryPos);
  std::string ext = fs::path(successfulUrlPath).extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
  std::string tempExt = fs::path(tmpPath).extension().string();
  std::transform(tempExt.begin(), tempExt.end(), tempExt.begin(), ::tolower);
  if (!ext.empty() && ext != tempExt) {
    fs::path renamedTemp(tmpPath);
    renamedTemp.replace_extension(ext);
    std::error_code renameError;
    fs::rename(tmpPath, renamedTemp, renameError);
    if (renameError) {
      unlink(tmpPath.c_str());
      const std::string message =
          "Could not prepare downloaded file for extraction: " +
          renameError.message();
      std::cerr << "[DL] " << message << "\n";
      if (errorOut)
        *errorOut = message;
      return "";
    }
    tmpPath = renamedTemp.string();
  }

  std::string finalPath;
  // Wii U NUS archives hold no ROM file; keep them intact so the launcher can
  // convert them for Cemu on first run. MAME romsets must also stay zipped.
  const SystemType entrySystem = GameLibrary::systemFromName(entry.system);
  if (entry.xbox360Addon) {
    if (entrySystem != SystemType::Xbox360) {
      unlink(tmpPath.c_str());
      if (errorOut)
        *errorOut = "Add-on download has an invalid system.";
      return "";
    }
    const std::string stagingDir =
        createTempDirectory(romsDir_, "extract", tempLabel);
    if (stagingDir.empty()) {
      std::string message = "Could not create an add-on extraction directory.";
      removeTemporary(tmpPath, false, message);
      if (errorOut)
        *errorOut = message;
      return "";
    }
    auto failAddon = [&](std::string message) {
      removeTemporary(tmpPath, false, message);
      removeTemporary(stagingDir, true, message);
      std::cerr << "[DL] " << message << "\n";
      if (errorOut)
        *errorOut = message;
      return std::string();
    };
    const bool archive = ext == ".zip" || ext == ".7z" || ext == ".rar" ||
                         ext == ".gz" || ext == ".bz2" || ext == ".xz";
    if (archive) {
      if (progress)
        progress(-1, -1);
      if (!extractWholeArchive(tmpPath, stagingDir, progress))
        return failAddon("Could not extract Xbox 360 add-on archive.");
    } else {
      const std::string filename =
          urlDecode(fs::path(successfulUrlPath).filename().string());
      if (filename.empty() || filename == "." || filename == ".." ||
          filename.find_first_of("/\\") != std::string::npos)
        return failAddon("Invalid Xbox 360 add-on package filename.");
      std::error_code moveError;
      fs::rename(tmpPath, fs::path(stagingDir) / filename, moveError);
      if (moveError)
        return failAddon("Could not stage Xbox 360 add-on: " +
                         moveError.message());
    }
    std::vector<xbox360::Package> packages;
    std::string addonError;
    if (!xbox360::findAddons(stagingDir, packages, addonError))
      return failAddon(addonError);
    if (archive) {
      std::string warning;
      removeTemporary(tmpPath, false, warning);
      if (!warning.empty() && errorOut)
        *errorOut = warning;
    }
    {
      std::string spaceError;
      if (!ensureSpace(0, &spaceError))
        return failAddon(spaceError);
      std::lock_guard<std::recursive_mutex> lock(mutex_);
      const fs::path directory = fs::path(romsDir_) / ".omnicon_xbox360_addons";
      std::error_code ec;
      fs::create_directories(directory, ec);
      if (ec)
        return failAddon("Could not create Xbox 360 add-on cache: " +
                         ec.message());
      std::string name = urlDecode(fs::path(successfulUrlPath).stem().string());
      std::replace_if(
          name.begin(), name.end(),
          [](char c) { return c == '/' || c == '\\' || c == ':'; }, '_');
      const fs::path destination = uniqueDestinationPath(
          directory, "_omnicon_addon_" + (name.empty() ? "download" : name));
      fs::rename(stagingDir, destination, ec);
      if (ec)
        return failAddon("Could not publish Xbox 360 add-on: " + ec.message());
      finalPath = destination.string();
    }
  } else if (ext == ".cue" && usesDiscDescriptors(entrySystem)) {
    const std::string stagingDir =
        createTempDirectory(romsDir_, "extract", tempLabel);
    if (stagingDir.empty()) {
      unlink(tmpPath.c_str());
      if (errorOut)
        *errorOut = "Could not create a temporary disc directory.";
      return "";
    }
    auto failDisc = [&](const std::string &message) {
      std::cerr << "[DL] " << message << "\n";
      if (errorOut)
        *errorOut = message;
      std::error_code ec;
      fs::remove_all(stagingDir, ec);
      if (ec)
        std::cerr << "[DL] Could not clean temporary disc: " << ec.message()
                  << "\n";
      return std::string();
    };
    const std::string cueName =
        fs::path(urlDecode(fs::path(successfulUrlPath).filename().string()))
            .filename()
            .string();
    if (!isSafeArchiveMember(cueName)) {
      unlink(tmpPath.c_str());
      return failDisc("Invalid CUE filename.");
    }
    const fs::path cuePath = fs::path(stagingDir) / cueName;
    std::error_code ec;
    fs::rename(tmpPath, cuePath, ec);
    if (ec) {
      unlink(tmpPath.c_str());
      return failDisc("Could not stage CUE: " + ec.message());
    }
    std::vector<fs::path> tracks;
    std::string cueError;
    if (!disc::cueFiles(cuePath, tracks, cueError))
      return failDisc(cueError);
    const auto slash = successfulUrlPath.rfind('/');
    if (slash == std::string::npos ||
        (successfulUrlPath.rfind("https://", 0) != 0 &&
         successfulUrlPath.rfind("http://", 0) != 0 &&
         successfulUrlPath.rfind("file://", 0) != 0))
      return failDisc("Cannot resolve CUE tracks for this source URL.");
    const std::string baseUrl = successfulUrlPath.substr(0, slash + 1);
    std::string query;
    const auto suffix = downloadUrlUsed.find_first_of("?#");
    if (suffix != std::string::npos && downloadUrlUsed[suffix] == '?') {
      const auto fragment = downloadUrlUsed.find('#', suffix);
      query = downloadUrlUsed.substr(suffix, fragment - suffix);
    }
    for (const auto &track : tracks) {
      std::string encoded;
      for (const auto &part : track) {
        if (!encoded.empty())
          encoded += '/';
        encoded += urlEncode(part.string());
      }
      const fs::path target = fs::path(stagingDir) / track;
      if (target == cuePath || target == fs::path(stagingDir) / disc::kMarker)
        return failDisc("CUE track conflicts with disc metadata.");
      fs::create_directories(target.parent_path(), ec);
      if (ec)
        return failDisc("Could not create track directory: " + ec.message());
      if (progress)
        progress(0, 0);
      const std::string command =
          "curl --location --fail --silent --show-error"
          " --user-agent 'Mozilla/5.0' --connect-timeout 30"
          " --speed-limit 1024 --speed-time 90 --retry 3 --retry-delay 2" +
          cookieOption(cookieFile_, runtimeCookieFile_) + " --referer " +
          shellQuote(referer) + " -o " + shellQuote(target.string()) + " " +
          shellQuote(baseUrl + encoded + query) + " 2>/dev/null";
      if (runCurl(command, 0, target.string()) != 0)
        return failDisc("Could not download CUE track: " + track.string());
      {
        std::string spaceError;
        if (!ensureSpace(0, &spaceError))
          return failDisc(spaceError);
      }
    }
    if (!disc::completeCue(cuePath, cueError))
      return failDisc(cueError);
    std::ofstream marker(fs::path(stagingDir) / disc::kMarker);
    marker << cueName << "\n";
    marker.close();
    if (!marker)
      return failDisc("Could not write disc metadata.");
    {
      std::lock_guard<std::recursive_mutex> lock(mutex_);
      const fs::path directory =
          downloadDestinationDirectory(romsDir_, entry.system);
      if (directory.empty())
        return failDisc("Could not create the ROM system directory.");
      const fs::path destination = uniqueDestinationPath(
          directory, std::string(disc::kDirectoryPrefix) +
                         fs::path(cueName).stem().string());
      fs::rename(stagingDir, destination, ec);
      if (ec)
        return failDisc("Could not publish disc: " + ec.message());
      finalPath = (destination / cueName).string();
    }
  } else if (!isWiiUSystem(entry.system) &&
             !(ext == ".zip" && extraSystemKeepsArchive(entrySystem)) &&
             (ext == ".zip" || ext == ".7z" || ext == ".rar" || ext == ".gz" ||
              ext == ".bz2" || ext == ".xz")) {
    std::cout << "[DL] Extracting " << tmpPath << "...\n";
    const std::string stagingDir =
        createTempDirectory(romsDir_, "extract", tempLabel);
    if (stagingDir.empty()) {
      std::string message =
          "Could not create a temporary extraction directory in " + romsDir_;
      removeTemporary(tmpPath, false, message);
      std::cerr << "[DL] " << message << "\n";
      if (errorOut)
        *errorOut = message;
      return "";
    }
    std::string extractedPath;
    bool xboxFolder = false; // Xbox 360 game that spans several files
    bool discFolder = false;
    bool playstationFolder = false;
    bool playstationContainer = false;
    bool switch2Folder = false;
    std::string extractionError;
    auto failArchive = [&](std::string message) {
      removeTemporary(tmpPath, false, message);
      removeTemporary(stagingDir, true, message);
      std::cerr << "[DL] " << message << "\n";
      if (errorOut)
        *errorOut = message;
      return std::string();
    };
    auto extractArchive = [&]() {
      if (entrySystem == SystemType::NintendoSwitch2) {
        if (!extractInspectedArchive(tmpPath, stagingDir, "Switch 2",
                                     switch2::kManagedMarker, extractionError,
                                     progress))
          return std::string();
        fs::path target;
        if (!switch2::resolveGame(stagingDir, target, extractionError))
          return std::string();
        switch2Folder = true;
        return target.string();
      }
      if (entrySystem == SystemType::PS4) {
        if (!extractInspectedArchive(tmpPath, stagingDir, "PS4",
                                     ps4::kManagedMarker, extractionError,
                                     progress))
          return std::string();
        fs::path target;
        if (ps4::resolveGame(stagingDir, target, extractionError)) {
          playstationFolder = true;
          playstationContainer =
              ps4::lower(target.extension().string()) == ".zar";
          return target.string();
        }
        if (extractionError.rfind("PS4 PKG", 0) == 0 &&
            ps4::findContainer(stagingDir, target, extractionError)) {
          playstationFolder = true;
          playstationContainer = true;
          return target.string();
        }
        return std::string();
      }
      if (entrySystem == SystemType::PS5) {
        if (!extractInspectedArchive(tmpPath, stagingDir, "PS5",
                                     ps5::kManagedMarker, extractionError,
                                     progress))
          return std::string();
        fs::path target;
        if (!ps5::resolveGame(stagingDir, target, extractionError))
          return std::string();
        playstationFolder = true;
        playstationContainer = ps5::isContainer(target);
        return target.string();
      }
      if (entrySystem != SystemType::Xbox360) {
        if (usesDiscDescriptors(entrySystem)) {
          std::string cue;
          const int status =
              extractCueArchive(tmpPath, stagingDir, cue, extractionError,
                                isPcSystem(entry.system));
          if (status < 0)
            return std::string();
          if (status > 0) {
            discFolder = true;
            return cue;
          }
        }
        const std::string extracted =
            extractRom(tmpPath, stagingDir, entry.system == "GBA",
                       isPcSystem(entry.system), progress);
        return extracted;
      }
      std::cout << "[DL] Xbox 360: extracting the whole archive...\n";
      if (!extractWholeArchive(tmpPath, stagingDir, progress)) {
        std::cerr
            << "[DL] Xbox 360: could not extract the archive (is unzip, 7z or "
               "python3 installed?).\n";
        return std::string();
      }
      std::size_t fileCount = 0;
      std::vector<std::string> sample;
      std::error_code countError;
      for (fs::recursive_directory_iterator it(stagingDir, countError), end;
           !countError && it != end; it.increment(countError))
        if (it->is_regular_file(countError)) {
          if (sample.size() < 8)
            sample.push_back(fs::relative(it->path(), stagingDir).string());
          ++fileCount;
        }
      const std::string target = GameLibrary::findXbox360Target(stagingDir);
      if (target.empty()) {
        std::cerr << "[DL] Xbox 360: no launchable file (default.xex, .iso, "
                     ".xex, .zar, .god, .dcd, "
                     "or STFS package) among "
                  << fileCount << " extracted file(s):\n";
        for (const auto &name : sample)
          std::cerr << "[DL]   " << name << "\n";
      }
      xboxFolder = !target.empty() && fileCount > 1;
      return target;
    };
    if (progress)
      progress(-1, -1);
    extractedPath = extractArchive();
    if (extractedPath.empty()) {
      return failArchive(extractionError.empty()
                             ? "Downloaded archive could not be extracted or "
                               "contained no supported ROM."
                             : extractionError);
    }
    std::string cleanupWarning;
    removeTemporary(tmpPath, false, cleanupWarning);
    {
      std::unique_lock<std::recursive_mutex> lock(mutex_);
      const fs::path extracted(extractedPath);
      const fs::path destinationDirectory =
          downloadDestinationDirectory(romsDir_, entry.system);
      if (destinationDirectory.empty()) {
        return failArchive("Could not create the ROM system directory.");
      }
      // A multi-file Xbox 360 game keeps its folder layout: move the whole
      // staging directory to Roms/xbox360/<archive name>/.
      std::string folderName =
          urlDecode(fs::path(successfulUrlPath).stem().string());
      std::replace_if(
          folderName.begin(), folderName.end(),
          [](char c) { return c == '/' || c == '\\' || c == ':'; }, '_');
      if (folderName.empty() || folderName.front() == '.')
        folderName.insert(0, "xbox360_");
      if (discFolder) {
        const fs::path relativeTarget = fs::relative(extracted, stagingDir);
        std::ofstream marker(fs::path(stagingDir) / disc::kMarker);
        marker << relativeTarget.generic_string() << "\n";
        marker.close();
        std::string spaceError;
        lock.unlock();
        const bool fits = marker && ensureSpace(0, &spaceError);
        lock.lock();
        if (!fits) {
          return failArchive(
              spaceError.empty()
                  ? "Could not store complete disc within the ROM cache."
                  : spaceError);
        }
        folderName = std::string(disc::kDirectoryPrefix) + folderName;
      }
      if (playstationFolder) {
        const bool isPs5 = entrySystem == SystemType::PS5;
        std::ofstream marker(
            fs::path(stagingDir) /
            (isPs5 ? ps5::kManagedMarker : ps4::kManagedMarker));
        marker << (isPs5 ? "PS5 game\n" : "PS4 game\n");
        marker.close();
        std::string spaceError;
        lock.unlock();
        const bool fits = marker && ensureSpace(0, &spaceError);
        lock.lock();
        if (!fits) {
          return failArchive(
              spaceError.empty()
                  ? "Could not store PlayStation game within the ROM cache."
                  : spaceError);
        }
        folderName =
            std::string(isPs5 ? ps5::kManagedPrefix : ps4::kManagedPrefix) +
            folderName;
      }
      if (switch2Folder) {
        std::ofstream marker(fs::path(stagingDir) / switch2::kManagedMarker);
        marker << "Switch 2 game\n";
        marker.close();
        std::string spaceError;
        lock.unlock();
        const bool fits = marker && ensureSpace(0, &spaceError);
        lock.lock();
        if (!fits) {
          return failArchive(
              spaceError.empty()
                  ? "Could not store Switch 2 game within the ROM cache."
                  : spaceError);
        }
        folderName = std::string(switch2::kManagedPrefix) + folderName;
      }
      fs::path destination =
          (xboxFolder || discFolder || playstationFolder || switch2Folder)
              ? uniqueDestinationPath(destinationDirectory, folderName)
              : uniqueDestinationPath(destinationDirectory,
                                      extracted.filename());
      const fs::path relativeTarget = fs::relative(extracted, stagingDir);
      std::error_code moveError;
      fs::rename(
          (xboxFolder || discFolder || playstationFolder || switch2Folder)
              ? fs::path(stagingDir)
              : extracted,
          destination, moveError);
      if (moveError) {
        return failArchive("Failed to move extracted ROM: " +
                           moveError.message());
      }
      finalPath =
          playstationFolder && !playstationContainer ? destination.string()
          : (xboxFolder || discFolder || playstationContainer || switch2Folder)
              ? (destination / relativeTarget).string()
              : destination.string();
    }
    removeTemporary(stagingDir, true, cleanupWarning);
    if (!cleanupWarning.empty() && errorOut)
      *errorOut = cleanupWarning;
  } else {
    std::string safeName;
    std::string downloadedName =
        fs::path(successfulUrlPath).filename().string();
    if (isWiiUSystem(entry.system))
      downloadedName = urlDecode(downloadedName);
    for (char c : downloadedName) {
      safeName +=
          (std::isalnum(static_cast<unsigned char>(c)) || c == '.' ||
           c == '-' || c == '_' ||
           (isWiiUSystem(entry.system) && (c == ' ' || c == '[' || c == ']')))
              ? c
              : '_';
    }
    if (safeName.empty())
      safeName = "download";
    {
      std::lock_guard<std::recursive_mutex> lock(mutex_);
      const fs::path destinationDirectory =
          downloadDestinationDirectory(romsDir_, entry.system);
      if (destinationDirectory.empty()) {
        unlink(tmpPath.c_str());
        if (errorOut)
          *errorOut = "Could not create the ROM system directory.";
        return "";
      }
      const fs::path destination =
          uniqueDestinationPath(destinationDirectory, safeName);
      std::error_code moveError;
      fs::rename(tmpPath, destination, moveError);
      if (moveError) {
        unlink(tmpPath.c_str());
        const std::string message =
            "Failed to move downloaded file: " + moveError.message();
        std::cerr << "[DL] " << message << "\n";
        if (errorOut)
          *errorOut = message;
        return "";
      }
      finalPath = destination.string();
    }
  }

  if (isPcSystem(entry.system) && !ensurePcCue(finalPath)) {
    std::error_code cleanupError;
    fs::remove(finalPath, cleanupError);
    if (errorOut)
      *errorOut = "PC disc image downloaded, but its cue descriptor could not "
                  "be created.";
    return "";
  }

  // ── Locked: record result ────────────────────────────────────────────
  {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    urlToLocal_[entry.url] = finalPath;
    if (downloadUrlUsed != entry.url) {
      urlToLocal_[downloadUrlUsed] = finalPath;
      if (entry.xbox360Addon && !entry.parentUrl.empty())
        addonParents_[downloadUrlUsed].insert(entry.parentUrl);
    }
    queue_.erase(std::remove_if(queue_.begin(), queue_.end(),
                                [&](const QueuedDownload &q) {
                                  return q.url == entry.url;
                                }),
                 queue_.end());
    saveToDisk();
  }

  std::cout << "[DL] Saved: " << finalPath << "\n";
  return finalPath;
}

// ─── Batch download
// ──────────────────────────────────────────────────────────────────
std::map<std::string, std::string> DownloadManager::downloadBatch(
    const std::vector<QueuedDownload> &entries, int maxWorkers,
    std::function<void(const std::string &, long long, long long)> progress) {

  if (entries.empty())
    return {};

  int slots = (maxWorkers > 0) ? maxWorkers : static_cast<int>(entries.size());
  Semaphore sem(slots);

  std::vector<std::future<std::pair<std::string, std::string>>> futures;
  futures.reserve(entries.size());

  for (const auto &entry : entries) {
    sem.acquire(); // block until a worker slot is free
    futures.push_back(std::async(
        std::launch::async,
        [this, entry, &sem, progress]() -> std::pair<std::string, std::string> {
          std::function<void(long long, long long)> prog;
          if (progress) {
            prog = [&](long long r, long long t) { progress(entry.url, r, t); };
          }
          std::string path = downloadBlocking(entry, prog);
          sem.release();
          return {entry.url, path};
        }));
  }

  std::map<std::string, std::string> results;
  for (auto &f : futures) {
    auto kv = f.get();
    results[kv.first] = kv.second;
  }
  return results;
}

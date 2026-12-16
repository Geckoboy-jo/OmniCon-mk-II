#include "RetroArchConfig.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <set>
#include <string>
#include <unistd.h>
#include <vector>

namespace {
std::string credentialKey(const std::string &line) {
  const auto begin = line.find_first_not_of(" \t");
  if (begin == std::string::npos || line[begin] == '#')
    return {};
  const auto end = line.find_first_of(" \t=", begin);
  const std::string key = line.substr(begin, end - begin);
  if (key != "cheevos_username" && key != "cheevos_password" &&
      key != "cheevos_token")
    return {};
  const auto equals = line.find('=', end);
  if (equals == std::string::npos ||
      line.find_first_not_of(" \t", end) != equals)
    return {};
  return key;
}

bool readFile(const std::filesystem::path &path, std::string &contents) {
  std::ifstream input(path, std::ios::binary);
  if (!input)
    return false;
  std::ostringstream buffer;
  buffer << input.rdbuf();
  if (input.bad())
    return false;
  contents = buffer.str();
  return true;
}
} // namespace

bool syncRetroArchFrontendConfig(const std::filesystem::path &source,
                                 const std::filesystem::path &destination,
                                 std::string &error) {
  error.clear();
  std::string shared;
  if (!readFile(source, shared)) {
    error = "cannot read shared RetroArch configuration";
    return false;
  }

  std::map<std::string, std::string> credentials;
  std::error_code ec;
  const bool exists = std::filesystem::exists(destination, ec);
  if (ec) {
    error = "cannot inspect local RetroArch configuration: " + ec.message();
    return false;
  }
  if (exists) {
    std::string local;
    if (!readFile(destination, local)) {
      error = "cannot read local RetroArch configuration";
      return false;
    }
    std::istringstream lines(local);
    std::string line;
    while (std::getline(lines, line)) {
      const auto key = credentialKey(line);
      if (!key.empty())
        credentials[key] = line;
    }
  }

  std::istringstream lines(shared);
  std::ostringstream merged;
  std::set<std::string> replaced;
  std::string line;
  while (std::getline(lines, line)) {
    const auto key = credentialKey(line);
    const auto found = credentials.find(key);
    if (found != credentials.end()) {
      merged << found->second << '\n';
      replaced.insert(key);
    } else {
      merged << line << '\n';
    }
  }
  for (const auto &entry : credentials)
    if (replaced.count(entry.first) == 0)
      merged << entry.second << '\n';

  std::string temporary = destination.string() + ".tmp.XXXXXX";
  std::vector<char> name(temporary.begin(), temporary.end());
  name.push_back('\0');
  const int fd = mkstemp(name.data());
  if (fd < 0) {
    error = "cannot create private RetroArch configuration: " +
            std::string(std::strerror(errno));
    return false;
  }
  const std::string contents = merged.str();
  std::size_t written = 0;
  while (written < contents.size()) {
    const ssize_t count = write(fd, contents.data() + written,
                                contents.size() - written);
    if (count < 0 && errno == EINTR)
      continue;
    if (count <= 0) {
      error = "cannot write RetroArch configuration";
      break;
    }
    written += static_cast<std::size_t>(count);
  }
  if (close(fd) != 0 && error.empty())
    error = "cannot close RetroArch configuration";
  if (error.empty() && std::rename(name.data(), destination.c_str()) != 0)
    error = "cannot replace RetroArch configuration: " +
            std::string(std::strerror(errno));
  if (!error.empty()) {
    unlink(name.data());
    return false;
  }
  return true;
}

#pragma once

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

namespace external_launch {
namespace fs = std::filesystem;

inline std::string findExecutable(const std::string &name) {
  const auto executableFile = [](const fs::path &path) {
    std::error_code ec;
    return fs::is_regular_file(path, ec) && access(path.c_str(), X_OK) == 0;
  };
  if (name.find('/') != std::string::npos)
    return executableFile(name) ? name : "";
  const char *path = std::getenv("PATH");
  if (!path)
    return "";
  std::stringstream dirs(path);
  std::string dir;
  while (std::getline(dirs, dir, ':')) {
    const fs::path candidate = fs::path(dir.empty() ? "." : dir) / name;
    if (executableFile(candidate))
      return candidate.string();
  }
  return "";
}

inline bool convertWslPath(const fs::path &path, const char *format,
                           std::string &result, std::string &error) {
  int output[2];
  if (pipe(output) != 0) {
    error = std::string("Cannot create wslpath pipe: ") + std::strerror(errno);
    return false;
  }
  const pid_t pid = fork();
  if (pid < 0) {
    error = std::string("Cannot start wslpath: ") + std::strerror(errno);
    close(output[0]);
    close(output[1]);
    return false;
  }
  if (pid == 0) {
    close(output[0]);
    if (dup2(output[1], STDOUT_FILENO) < 0)
      _exit(127);
    close(output[1]);
    execlp("wslpath", "wslpath", format, path.c_str(), nullptr);
    _exit(127);
  }
  close(output[1]);
  result.clear();
  char buf[1024];
  ssize_t size;
  do {
    size = read(output[0], buf, sizeof(buf));
    if (size > 0)
      result.append(buf, static_cast<size_t>(size));
  } while (size > 0 || (size < 0 && errno == EINTR));
  const int readError = size < 0 ? errno : 0;
  close(output[0]);
  int status = 0;
  pid_t waited;
  do {
    waited = waitpid(pid, &status, 0);
  } while (waited < 0 && errno == EINTR);
  while (!result.empty() && (result.back() == '\n' || result.back() == '\r'))
    result.pop_back();
  if (readError || waited < 0 || !WIFEXITED(status) ||
      WEXITSTATUS(status) != 0 || result.empty()) {
    error = "Cannot convert path using wslpath.";
    return false;
  }
  return true;
}

inline bool windowsPath(const fs::path &path, std::string &result,
                        std::string &error) {
  return convertWslPath(path, "-w", result, error);
}

inline bool posixPath(const fs::path &path, std::string &result,
                      std::string &error) {
  return convertWslPath(path, "-u", result, error);
}
} // namespace external_launch

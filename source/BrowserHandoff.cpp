#include "BrowserHandoff.hpp"
#include "ExternalLaunchUtils.hpp"
#include "StoreCatalog.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstring>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace browser_handoff {
pid_t open(const std::string &url, std::string &error) {
  error.clear();
  const size_t scheme = url.rfind("https://", 0) == 0  ? 8
                        : url.rfind("http://", 0) == 0 ? 7
                                                       : 0;
  const size_t hostEnd = url.find_first_of("/?#", scheme);
  if (!scheme || hostEnd == scheme || url.size() == scheme ||
      url.find('"') != std::string::npos ||
      url.find('\\') != std::string::npos ||
      std::any_of(url.begin(), url.end(), [](unsigned char c) {
        return std::isspace(c) || std::iscntrl(c);
      })) {
    error = "Cannot open page: expected an HTTP(S) URL with a valid host "
            "and no whitespace or control characters.";
    return -1;
  }
  std::vector<std::string> args;
  if (store::runningInWSL()) {
    const std::string powershell =
        external_launch::findExecutable("powershell.exe");
    if (powershell.empty()) {
      error = "Cannot open Windows browser: powershell.exe is not on PATH. "
              "Enable Windows interoperability/PATH in WSL, then retry.";
      return -1;
    }
    std::string literal;
    for (char c : url)
      literal += c == '\'' ? "''" : std::string(1, c);
    // A literal PowerShell string preserves %, &, and fragments; cmd.exe
    // can expand percent-encoded URLs as environment variables.
    args = {powershell, "-NoProfile", "-NonInteractive", "-Command",
            "$ErrorActionPreference='Stop'; Start-Process -FilePath '" +
                literal + "'"};
  } else {
    const std::string opener = external_launch::findExecutable("xdg-open");
    if (opener.empty()) {
      error = "Cannot open browser: xdg-open is not on PATH. Install xdg-utils "
              "and configure a default browser, then retry.";
      return -1;
    }
    args = {opener, url};
  }
  std::vector<char *> argv;
  for (auto &arg : args)
    argv.push_back(arg.data());
  argv.push_back(nullptr);
  const pid_t pid = fork();
  if (pid < 0) {
    error =
        "Cannot start browser handoff: " + std::string(std::strerror(errno));
    return -1;
  }
  if (pid == 0) {
    execv(argv[0], argv.data());
    _exit(127);
  }
  return pid;
}

Status poll(pid_t pid, std::string &error) {
  error.clear();
  if (pid <= 0) {
    error = "Cannot read browser handoff: invalid process ID.";
    return Status::Failed;
  }
  int status = 0;
  pid_t result;
  do {
    result = waitpid(pid, &status, WNOHANG);
  } while (result < 0 && errno == EINTR);
  if (result == 0)
    return Status::Opening;
  if (result < 0) {
    error = "Cannot read browser handoff status: " +
            std::string(std::strerror(errno));
    return Status::Failed;
  }
  if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
    return Status::Accepted;
  error =
      WIFEXITED(status)
          ? "Browser handoff failed (exit " +
                std::to_string(WEXITSTATUS(status)) +
                "). Check the default browser and the terminal output."
          : "Browser handoff was interrupted. Select the page action to retry.";
  return Status::Failed;
}
} // namespace browser_handoff

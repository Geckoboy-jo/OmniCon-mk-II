#include "DolphinLauncher.hpp"
#include "ShellMessage.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <spawn.h>
#include <sys/wait.h>

extern char **environ;

bool useWindowsDolphin() {
  const char *legacy = std::getenv("OMNICON_DOLPHIN_LIBRETRO");
  if (legacy && std::string(legacy) == "1")
    return false;
  std::ifstream release("/proc/sys/kernel/osrelease");
  std::string version;
  std::getline(release, version);
  std::transform(version.begin(), version.end(), version.begin(),
                 [](unsigned char ch) { return std::tolower(ch); });
  return version.find("microsoft") != std::string::npos;
}

bool launchWindowsDolphin(const std::string &contentPath) {
  auto fail = [](const std::string &reason) {
    const std::string message =
        "Windows Dolphin: " + reason +
        " See the terminal for details. Run scripts/setup_dolphin_windows.ps1 "
        "from Windows PowerShell to set up the portable emulator.";
    std::cerr << message << '\n';
    postShellMessage(message);
    return false;
  };
  std::error_code error;
  if (!std::filesystem::is_regular_file(contentPath, error))
    return fail("Cannot open game: " + contentPath + ".");
  const std::string wrapper =
      std::filesystem::absolute("scripts/dolphin_windows.sh").string();
  if (!std::filesystem::is_regular_file(wrapper, error))
    return fail("The launch script is missing.");

  const std::string content = std::filesystem::absolute(contentPath).string();
  const char *args[] = {"bash", wrapper.c_str(), content.c_str(), nullptr};
  pid_t pid;
  const int result = posix_spawnp(&pid, args[0], nullptr, nullptr,
                                  const_cast<char **>(args), environ);
  if (result != 0)
    return fail(std::string("Could not start launcher: ") +
                std::strerror(result));

  int status = 0;
  pid_t waited;
  do {
    waited = waitpid(pid, &status, 0);
  } while (waited < 0 && errno == EINTR);
  if (waited < 0)
    return fail(std::string("Could not wait for launcher: ") +
                std::strerror(errno));
  if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
    return fail("Launch failed (process status " + std::to_string(status) +
                ").");
  return true;
}

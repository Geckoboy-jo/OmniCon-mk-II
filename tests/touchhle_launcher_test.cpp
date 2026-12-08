#include "../source/TouchHLE.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>

namespace fs = std::filesystem;
static std::string message;

void postShellMessage(const std::string &text) { message = text; }

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path home = fs::absolute(argv[1]);
  const fs::path root = home / ".local/share/omnicon/touchHLE";
  const fs::path executable = root / "target/release/touchHLE";
  const fs::path game = home / "game with spaces.ipa";
  fs::create_directories(executable.parent_path());
  std::ofstream(game) << "test";
  std::ofstream script(executable);
  script
      << "#!/bin/sh\nprintf '%s\\n%s\\n' \"$PWD\" \"$1\" > \"$HOME/result\"\n";
  script.close();
  assert(chmod(executable.c_str(), 0755) == 0);
  assert(setenv("HOME", home.c_str(), 1) == 0);
  assert(unsetenv("OMNICON_TOUCHHLE_LAUNCHER") == 0);
  TouchHLEConsoleLauncher launcher;
  assert(launcher.launch(game.string()));
  int status = 0;
  assert(waitpid(lastLaunchedGamePid(), &status, 0) > 0);
  assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
  std::ifstream result(home / "result");
  std::string cwd, argument;
  std::getline(result, cwd);
  std::getline(result, argument);
  assert(cwd == root.string());
  assert(argument == game.string());

  assert(!launcher.launch((home / "missing.ipa").string()));
  assert(message.find("not found") != std::string::npos);
  message.clear();
  assert(chmod(executable.c_str(), 0644) == 0);
  assert(!launcher.launch(game.string()));
  assert(message.find("unavailable") != std::string::npos);
  message.clear();
  assert(setenv("OMNICON_TOUCHHLE_LAUNCHER", "/usr/bin/true", 1) == 0);
  assert(launcher.launch(game.string()));
  assert(waitpid(lastLaunchedGamePid(), &status, 0) > 0);
  assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

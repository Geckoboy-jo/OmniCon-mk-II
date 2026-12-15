#include "../source/ConsoleLaunchers.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

static std::vector<std::string> arguments;

bool ConsoleLauncher::launchExternalApplication(
    const std::string &, const std::vector<std::string> &args,
    const std::string &) {
  arguments = args;
  return true;
}

int main() {
  const std::string content = std::filesystem::absolute("game.rpx").string();
  setenv("OMNICON_WIIU_LAUNCHER", "cemu", 1);
  setenv("OMNICON_XBOX_LAUNCHER", "xemu", 1);
  setenv("OMNICON_VITA_LAUNCHER", "Vita3K", 1);

  assert(WiiUConsoleLauncher().launch("game.rpx"));
  assert(arguments.front() == "-f");
  assert(arguments.back() == content);

  assert(XboxConsoleLauncher().launch("game.rpx"));
  assert(arguments == std::vector<std::string>({"-full-screen", "-dvd_path",
                                                content}));

  assert(PSVitaConsoleLauncher().launch("game.rpx"));
  assert(arguments == std::vector<std::string>({"--fullscreen", "-r",
                                                content}));
}

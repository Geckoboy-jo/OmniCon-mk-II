#include "ConsoleLaunchers.hpp"
#include "DolphinLauncher.hpp"

bool WiiConsoleLauncher::launch(const std::string &contentPath) const {
  if (useWindowsDolphin())
    return launchWindowsDolphin(contentPath);
  return launchRetroArch("Nintendo Wii", "OMNICON_WII_CORE",
                         "dolphin_libretro.so", contentPath);
}

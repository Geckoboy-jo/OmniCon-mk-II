#include "TouchHLE.hpp"
#include "ShellMessage.hpp"

#include <cstdlib>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

bool TouchHLEConsoleLauncher::launch(const std::string &contentPath) const {
  std::error_code ec;
  const fs::path content = fs::absolute(contentPath, ec);
  if (contentPath.empty() || ec || !fs::exists(content, ec) || ec) {
    std::cerr << "[iOS] Game file not found: " << contentPath << "\n";
    postShellMessage("iOS: game file not found.");
    return false;
  }

  const char *configured = std::getenv("OMNICON_TOUCHHLE_LAUNCHER");
  if (configured && *configured) {
    if (launchExternalApplication(configured, {content.string()}))
      return true;
  } else {
    const char *home = std::getenv("HOME");
    if (home && *home) {
      const fs::path root = fs::path(home) / ".local/share/omnicon/touchHLE";
      const fs::path executable = root / "target/release/touchHLE";
      if (fs::exists(executable, ec) && !ec &&
          launchExternalApplication(executable.string(), {content.string()},
                                    root.string()))
        return true;
    }
  }
  std::cerr << "[iOS] Could not launch touchHLE. Run "
               "scripts/install_deps.sh --touchhle or set "
               "OMNICON_TOUCHHLE_LAUNCHER.\n";
  postShellMessage("iOS: touchHLE unavailable; see the log for setup.");
  return false;
}

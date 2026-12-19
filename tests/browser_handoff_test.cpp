#include "BrowserHandoff.hpp"
#include "ExternalLaunchUtils.hpp"
#include "StoreCatalog.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root = fs::absolute(argv[1]);
  fs::current_path(root);
  setenv("HOME", root.c_str(), 1);
  const bool wsl = store::runningInWSL();
  const std::string powershell =
      external_launch::findExecutable("powershell.exe");
  if (wsl) {
    assert(!powershell.empty());
    setenv("OMNICON_TEST_POWERSHELL", powershell.c_str(), 1);
  } else
    unsetenv("OMNICON_TEST_POWERSHELL");
  fs::create_directory("bin");
  const std::string wrapper =
      "#!/bin/sh\n"
      "if [ \"${FAIL_BROWSER:-}\" = 1 ]; then exit 9; fi\n"
      "if [ -n \"${OMNICON_TEST_POWERSHELL:-}\" ]; then\n"
      " prefix='function Start-Process { param([string]$FilePath); "
      "[Console]::Write($FilePath) }; '\n"
      " exec \"$OMNICON_TEST_POWERSHELL\" \"$1\" \"$2\" \"$3\" \"$prefix$4\" "
      "> \"$HOME/captured-url.txt\"\n"
      "fi\n"
      "printf '%s' \"$1\" > \"$HOME/captured-url.txt\"\n";
  for (const char *name : {"powershell.exe", "xdg-open"}) {
    std::ofstream(fs::path("bin") / name) << wrapper;
    fs::permissions(fs::path("bin") / name, fs::perms::owner_all);
  }
  setenv("PATH", (root / "bin").c_str(), 1);
  const std::string url =
      "https://example.test/"
      "space%20here?first=a%2Fb&second=%25%2F#part'quoted^tail";
  std::string error;
  auto await = [&](pid_t pid) {
    for (int i = 0; i < 200; ++i) {
      const auto status = browser_handoff::poll(pid, error);
      if (status != browser_handoff::Status::Opening)
        return status;
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    assert(false && "Browser handoff did not finish");
    return browser_handoff::Status::Failed;
  };
  pid_t pid = browser_handoff::open(url, error);
  assert(pid > 0 && error.empty());
  assert(await(pid) == browser_handoff::Status::Accepted);
  std::ifstream file("captured-url.txt");
  const std::string actual((std::istreambuf_iterator<char>(file)), {});
  assert(actual == url);

  setenv("FAIL_BROWSER", "1", 1);
  pid = browser_handoff::open(url, error);
  assert(pid > 0);
  assert(await(pid) == browser_handoff::Status::Failed);
  assert(error.find("exit 9") != std::string::npos);
  unsetenv("FAIL_BROWSER");
  for (const char *invalid :
       {"https://", "file:///private", "https://?q=1",
        "https://example.test/\"&bad", "https://a/\nexit"}) {
    assert(browser_handoff::open(invalid, error) < 0);
    assert(!error.empty());
  }
  assert(browser_handoff::poll(-1, error) == browser_handoff::Status::Failed);
  setenv("PATH", "", 1);
  assert(browser_handoff::open(url, error) < 0 && !error.empty());
}

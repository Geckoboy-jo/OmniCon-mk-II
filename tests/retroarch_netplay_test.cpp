#include "RetroArchConsoleLauncher.hpp"
#include "RetroArchNetplay.hpp"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

class TestLauncher final : public RetroArchConsoleLauncher {
public:
  bool launch(const std::string &) const override { return true; }

  static bool launchRetroArchForTest(const std::string &coreVariable,
                                     const std::string &contentPath) {
    return launchRetroArch("Test", coreVariable.c_str(), "missing_core.so",
                           contentPath);
  }
};

void postShellMessage(const std::string &) {}

static std::vector<std::string>
readArguments(const std::filesystem::path &path) {
  std::ifstream input(path);
  std::vector<std::string> arguments;
  std::string line;
  while (std::getline(input, line))
    arguments.push_back(line);
  return arguments;
}

static bool containsSequence(const std::vector<std::string> &arguments,
                             const std::vector<std::string> &expected) {
  return std::search(arguments.begin(), arguments.end(), expected.begin(),
                     expected.end()) != arguments.end();
}

int main(int argc, char **argv) {
  assert(argc == 2);
  const std::filesystem::path tempDir = argv[1];
  std::string address = "unchanged";
  uint16_t port = 1234;
  assert(parseRetroArchNetplayAddress("192.0.2.10", address, port));
  assert(address == "192.0.2.10");
  assert(port == 55435);
  assert(parseRetroArchNetplayAddress("room.example:12345", address, port));
  assert(address == "room.example");
  assert(port == 12345);
  assert(parseRetroArchNetplayAddress("[2001:db8::1]:65535", address, port));
  assert(address == "2001:db8::1");
  assert(port == 65535);

  for (const char *invalid :
       {"", "host:", ":1234", "host:0", "host:65536", "bad host", "host/path",
        "2001:db8::1", "[::1]:"}) {
    assert(!parseRetroArchNetplayAddress(invalid, address, port));
    assert(address == "2001:db8::1");
    assert(port == 65535);
  }

  std::vector<std::string> arguments;
  appendRetroArchNetplayArguments(arguments,
                                  {RetroArchNetplayMode::Host, "", 55435});
  assert((arguments == std::vector<std::string>{"--host", "--port", "55435"}));

  arguments.clear();
  appendRetroArchNetplayArguments(
      arguments, {RetroArchNetplayMode::Join, "room.example", 12345});
  assert((arguments == std::vector<std::string>{"--connect", "room.example",
                                                "--port", "12345"}));

  assert(supportsRetroArchNetplay(SystemType::SNES));
  assert(supportsRetroArchNetplay(SystemType::PS1));
  assert(!supportsRetroArchNetplay(SystemType::GameCube));
  assert(!supportsRetroArchNetplay(SystemType::NintendoSwitch));
  assert(freeOnlineServiceGuide(SystemType::GameCube)->name ==
         std::string("Dolphin Netplay"));
  assert(freeOnlineServiceGuide(SystemType::ThreeDS)->name ==
         std::string("Pretendo Network"));
  assert(!freeOnlineServiceGuide(SystemType::NintendoSwitch));

  assert(RetroArchNetplaySessionScope::current() == nullptr);
  RetroArchNetplaySession host;
  {
    RetroArchNetplaySessionScope scope(&host);
    assert(RetroArchNetplaySessionScope::current() == &host);
    {
      RetroArchNetplaySession join;
      RetroArchNetplaySessionScope nested(&join);
      assert(RetroArchNetplaySessionScope::current() == &join);
    }
    assert(RetroArchNetplaySessionScope::current() == &host);
  }
  assert(RetroArchNetplaySessionScope::current() == nullptr);

  const auto core = tempDir / "core.so";
  const auto content = tempDir / "game.rom";
  const auto fakeRetroArch = tempDir / "retroarch-mock";
  const auto capturedArguments = tempDir / "arguments.txt";
  std::ofstream(core).put('c');
  std::ofstream(content).put('r');
  {
    std::ofstream script(fakeRetroArch);
    script << "#!/bin/sh\n"
              "printf '%s\\n' \"$@\" > \"$OMNICON_NETPLAY_ARGS_OUT\"\n";
  }
  assert(chmod(fakeRetroArch.c_str(), 0755) == 0);
  assert(setenv("OMNICON_TEST_CORE", core.c_str(), 1) == 0);
  assert(setenv("OMNICON_RETROARCH_LAUNCHER", fakeRetroArch.c_str(), 1) == 0);
  assert(setenv("OMNICON_NETPLAY_ARGS_OUT", capturedArguments.c_str(), 1) == 0);

  auto verifyLaunch = [&](const RetroArchNetplaySession &requested,
                          const std::vector<std::string> &expected) {
    {
      RetroArchNetplaySessionScope scope(&requested);
      assert(TestLauncher::launchRetroArchForTest("OMNICON_TEST_CORE",
                                                  content.string()));
    }
    const pid_t pid = lastLaunchedGamePid();
    assert(pid > 0);
    int status = 0;
    assert(waitpid(pid, &status, 0) == pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    assert(containsSequence(readArguments(capturedArguments), expected));
  };
  verifyLaunch({RetroArchNetplayMode::Host, "", 55435},
               {"--host", "--port", "55435"});
  verifyLaunch({RetroArchNetplayMode::Join, "room.example", 12345},
               {"--connect", "room.example", "--port", "12345"});

  return 0;
}

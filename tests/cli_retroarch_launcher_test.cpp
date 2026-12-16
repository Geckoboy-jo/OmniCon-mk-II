#include "CliRetroArchLauncher.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
static std::string message;

void postShellMessage(const std::string &text) { message = text; }

int main(int argc, char **argv) {
  assert(argc == 2);
  fs::current_path(fs::absolute(argv[1]));
  auto &saves = SaveManager::instance();
  assert(saves.init("saves/saves.db"));
  std::ofstream("mgba.so") << "core";
  std::ofstream("genesis.so") << "core";
  std::ofstream("game with spaces.rom") << "rom";
  std::ofstream("launcher") << "#!/bin/sh\nprintf '%s\\n' \"$@\" > capture\n";
  fs::permissions("launcher", fs::perms::owner_all);
  const std::string launcher = fs::absolute("launcher").string();
  const std::string mgbaCore = fs::absolute("mgba.so").string();
  const std::string genesisCore = fs::absolute("genesis.so").string();
  assert(setenv("OMNICON_RETROARCH_LAUNCHER", launcher.c_str(), 1) == 0);
  assert(setenv("OMNICON_MGBA_CORE", mgbaCore.c_str(), 1) == 0);
  assert(setenv("OMNICON_GENESIS_CORE", genesisCore.c_str(), 1) == 0);

  struct Case {
    const char *command;
    const char *extension;
    SystemType system;
  };
  const Case cases[] = {
      {"play-gb ", ".gb", SystemType::GameBoy},
      {"play-gbc ", ".gbc", SystemType::GameBoyColor},
      {"play-gbc ", ".sgb", SystemType::GameBoyColor},
      {"play-gba ", ".gba", SystemType::GBA},
      {"play-genesis ", ".md", SystemType::SegaGenesis},
      {"play-genesis ", ".gen", SystemType::SegaGenesis},
      {"play-genesis ", ".smd", SystemType::SegaGenesis},
      {"play-genesis ", ".68k", SystemType::SegaGenesis},
      {"play-genesis ", ".sgd", SystemType::SegaGenesis},
  };
  for (const auto &test : cases) {
    std::size_t prefixLength = 0;
    const std::string command = std::string(test.command) + "game with spaces.rom";
    assert(cliRetroArchSystemForCommand(command, prefixLength) == test.system);
    assert(command.substr(prefixLength) == "game with spaces.rom");
    assert(cliRetroArchSystemForExtension(test.extension) == test.system);
    for (SystemType system : {cliRetroArchSystemForCommand(command, prefixLength),
                              cliRetroArchSystemForExtension(test.extension)}) {
      fs::remove("capture");
      launchCliRetroArch(system, "game with spaces.rom");
      std::ifstream capture("capture");
      std::vector<std::string> arguments;
      std::string line;
      while (std::getline(capture, line))
        arguments.push_back(line);
      assert(arguments.size() >= 3);
      assert(arguments[arguments.size() - 3] == "-L");
      assert(arguments[arguments.size() - 2] ==
             (system == SystemType::SegaGenesis ? genesisCore : mgbaCore));
      assert(arguments.back() == fs::absolute("game with spaces.rom").string());
    }
  }
  std::size_t prefixLength = 1;
  assert(cliRetroArchSystemForCommand("play-gbcx game", prefixLength) ==
         SystemType::Unknown);
  assert(prefixLength == 0);
  assert(cliRetroArchSystemForExtension(".nes") == SystemType::Unknown);

  const std::vector<unsigned char> legacySave = {1, 2, 3};
  assert(saves.put("game with spaces.rom", legacySave));
  for (const auto &test : cases) {
    for (SystemType system : {
             cliRetroArchSystemForCommand(std::string(test.command) + "game",
                                           prefixLength),
             cliRetroArchSystemForExtension(test.extension)}) {
      std::ostringstream output;
      auto *previous = std::cerr.rdbuf(output.rdbuf());
      launchCliRetroArch(system, "game with spaces.rom");
      std::cerr.rdbuf(previous);
      assert(output.str().find("Legacy SaveManager data exists") !=
             std::string::npos);
      assert(output.str().find("not automatically loaded") != std::string::npos);
      assert(output.str().find("overwritten") != std::string::npos);
      assert(output.str().find("saves/saves.db") != std::string::npos);
    }
  }
  std::ostringstream output;
  auto *previous = std::cerr.rdbuf(output.rdbuf());
  launchCliRetroArch(SystemType::GameBoy, "other.rom");
  std::cerr.rdbuf(previous);
  assert(output.str().find("Legacy SaveManager data exists") ==
         std::string::npos);
  assert(saves.init("saves/saves.db"));
  std::vector<unsigned char> persisted;
  assert(saves.get("game with spaces.rom", persisted));
  assert(persisted == legacySave);

  assert(setenv("OMNICON_MGBA_CORE", "missing.so", 1) == 0);
  fs::remove("capture");
  launchCliRetroArch(SystemType::GameBoy, "game with spaces.rom");
  assert(!fs::exists("capture"));
  assert(message.find("core not found") != std::string::npos);
}

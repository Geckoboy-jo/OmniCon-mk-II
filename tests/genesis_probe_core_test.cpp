#include "SegaGenesis.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

int main(int argc, char **argv) {
  assert(argc == 3);
  const fs::path mock = fs::absolute(argv[2]);
  fs::current_path(fs::absolute(argv[1]));
  fs::create_directories("third_party/libretro");
  fs::copy_file(mock, "third_party/libretro/picodrive_libretro.so");
  std::ofstream("game.bin") << "test";
  assert(setenv("SDL_AUDIODRIVER", "dummy", 1) == 0);

  assert(unsetenv("OMNICON_GENESIS_CORE") == 0);
  {
    SegaGenesisEmulation genesis;
    assert(genesis.loadRom("game.bin"));
  }
  assert(setenv("OMNICON_GENESIS_CORE", "missing.so", 1) == 0);
  {
    SegaGenesisEmulation genesis;
    assert(!genesis.loadRom("game.bin"));
  }
  fs::remove("third_party/libretro/picodrive_libretro.so");
  fs::copy_file(mock, "override.so");
  assert(setenv("OMNICON_GENESIS_CORE", "override.so", 1) == 0);
  {
    SegaGenesisEmulation genesis;
    assert(genesis.loadRom("game.bin"));
  }
  assert(setenv("OMNICON_GENESIS_CORE", mock.c_str(), 1) == 0);
  {
    SegaGenesisEmulation genesis;
    assert(genesis.loadRom("game.bin"));
  }
}

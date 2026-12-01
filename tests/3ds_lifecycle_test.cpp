#include "../source/3DS.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

int main(int argc, char **argv) {
  assert(argc == 3);
  assert(setenv("OMNICON_3DS_CORE", argv[1], 1) == 0);
  assert(setenv("OMNICON_TEST_HW_RENDER", "1", 1) == 0);
  std::filesystem::current_path(argv[2]);
  std::ofstream("synthetic.3ds", std::ios::binary) << "Synthetic test content";
  {
    N3DSEmulation game;
    for (int i = 0; i < 3; ++i) {
      assert(game.loadRom("synthetic.3ds"));
      game.unloadRom();
      assert(!game.isLoaded());
    }
    assert(game.loadRom("synthetic.3ds"));
  }
  SDL_Quit();
  std::cout << "3DS hardware-context teardown tests passed\n";
}

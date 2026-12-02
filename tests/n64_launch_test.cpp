#include "../source/N64.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

int main(int argc, char **argv) {
  if (argc == 3 && std::string(argv[1]) == "--omnicon-n64-child") {
    if (std::string(argv[2]) != "test game.z64")
      return 2;
    return std::getenv("N64_TEST_CHILD_FAIL") ? 1 : 0;
  }
  assert(argc == 2);
  fs::current_path(argv[1]);
  {
    std::ofstream rom("test game.z64", std::ios::binary);
    const unsigned char header[] = {0x80, 0x37, 0x12, 0x40};
    rom.write(reinterpret_cast<const char *>(header), sizeof(header));
    std::string rest(1024 * 1024 - sizeof(header), '\0');
    rom.write(rest.data(), rest.size());
    assert(rom.good());
  }
  assert(setenv("SDL_VIDEODRIVER", "dummy", 1) == 0);
  assert(unsetenv("SDL_AUDIODRIVER") == 0);
  assert(setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1) == 0);
  assert(unsetenv("OMNICON_N64_AUDIO") == 0);
  assert(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) == 0);
  {
    N64Emulation game;
    assert(game.loadRom("test game.z64"));
    assert(!std::getenv("SDL_AUDIODRIVER"));
    assert(std::string(std::getenv("LIBGL_ALWAYS_SOFTWARE")) == "1");
    assert(game.runInteractive());
    assert(setenv("N64_TEST_CHILD_FAIL", "1", 1) == 0);
    assert(!game.runInteractive());
    assert(unsetenv("N64_TEST_CHILD_FAIL") == 0);
  }
  assert(!std::getenv("SDL_AUDIODRIVER"));
  assert(std::string(std::getenv("LIBGL_ALWAYS_SOFTWARE")) == "1");
  assert(setenv("SDL_AUDIODRIVER", "dummy", 1) == 0);
  assert(setenv("OMNICON_N64_AUDIO", "disk", 1) == 0);
  {
    N64Emulation game;
    assert(game.loadRom("test game.z64"));
    assert(std::string(std::getenv("SDL_AUDIODRIVER")) == "dummy");
    assert(game.runInteractive());
  }
  assert(std::string(std::getenv("SDL_AUDIODRIVER")) == "dummy");
  SDL_Quit();
  std::cout << "N64 isolated launch and environment tests passed\n";
}

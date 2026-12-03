#include "../source/GameCube.hpp"
#include <SDL2/SDL.h>
#include <cassert>
#include <cstdlib>
#include <dlfcn.h>
#include <iostream>

void postShellMessage(const std::string &text) { std::cerr << text << '\n'; }

extern "C" SDL_Window *__real_SDL_CreateWindow(const char *, int, int, int, int,
                                               Uint32);
extern "C" SDL_Window *__wrap_SDL_CreateWindow(const char *title, int x, int y,
                                               int w, int h, Uint32 flags) {
  flags &= ~(SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN_DESKTOP);
  return __real_SDL_CreateWindow(title, x, y, w, h, flags | SDL_WINDOW_HIDDEN);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  assert(setenv("OMNICON_GAMECUBE_CORE", argv[1], 1) == 0);
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  assert(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) ==
         0);
  const int index =
      SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 6, 15, 0);
  assert(index >= 0);
  SDL_Joystick *joystick = SDL_JoystickOpen(index);
  assert(joystick);
  assert(SDL_JoystickSetVirtualAxis(joystick, 0, -22000) == 0);
  assert(SDL_JoystickSetVirtualAxis(joystick, 1, 21000) == 0);
  assert(SDL_JoystickSetVirtualAxis(joystick, 2, 20000) == 0);
  assert(SDL_JoystickSetVirtualAxis(joystick, 3, -19000) == 0);
  assert(SDL_JoystickSetVirtualAxis(joystick, 4, 16384) == 0);
  assert(SDL_JoystickSetVirtualAxis(joystick, 5, 24576) == 0);
  SDL_JoystickUpdate();

  void *core = dlopen(argv[1], RTLD_NOW);
  assert(core);
  auto setJoystick = reinterpret_cast<void (*)(SDL_Joystick *)>(
      dlsym(core, "test_set_joystick"));
  auto connected =
      reinterpret_cast<bool (*)()>(dlsym(core, "test_connected_after_load"));
  auto sample =
      reinterpret_cast<int16_t (*)(int, int)>(dlsym(core, "test_sample"));
  assert(setJoystick && connected && sample);
  setJoystick(joystick);
  {
    GameCubeEmulation game;
    assert(game.loadRom("test.iso"));
    assert(connected());
    game.runInteractive();
    assert(sample(0, 0) == -22000 && sample(0, 1) == 21000);
    assert(sample(0, 2) == 20000 && sample(0, 3) == -19000);
    assert(sample(0, 4) > 0 && sample(0, 5) > sample(0, 4));
    assert(sample(0, 6) == 0 && sample(0, 7) == 0);
    assert(sample(1, 0) == 0 && sample(1, 1) == -32767);
    assert(sample(1, 2) == 32767 && sample(1, 3) == 0);
    assert(sample(1, 4) == 0 && sample(1, 5) == 0);
    assert(sample(1, 6) == 1);
    assert(sample(1, 8) == 1 && sample(1, 9) == 0);
    for (int i = 0; i < 10; ++i)
      assert(sample(2, i) == 0);
  }
  dlclose(core);
  SDL_JoystickClose(joystick);
  SDL_JoystickDetachVirtual(index);
  SDL_Quit();
  std::cout << "GameCube input integration test passed\n";
}

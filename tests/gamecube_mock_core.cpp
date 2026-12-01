#include "../third_party/SameBoy/libretro/libretro.h"
#include <SDL2/SDL.h>

namespace {
retro_input_state_t inputState = nullptr;
SDL_Joystick *joystick = nullptr;
int frame = 0;
bool loaded = false;
bool connectedAfterLoad = false;
int16_t samples[3][10]{};
} // namespace

extern "C" {
void test_set_joystick(SDL_Joystick *value) { joystick = value; }
bool test_connected_after_load() { return connectedAfterLoad; }
int16_t test_sample(int frameIndex, int index) {
  return samples[frameIndex][index];
}
void retro_init() {}
void retro_deinit() {}
void retro_set_environment(retro_environment_t) {}
void retro_set_video_refresh(retro_video_refresh_t) {}
void retro_set_audio_sample(retro_audio_sample_t) {}
void retro_set_audio_sample_batch(retro_audio_sample_batch_t) {}
void retro_set_input_poll(retro_input_poll_t) {}
void retro_set_input_state(retro_input_state_t callback) {
  inputState = callback;
}
void retro_set_controller_port_device(unsigned port, unsigned device) {
  connectedAfterLoad = loaded && port == 0 && device == RETRO_DEVICE_JOYPAD;
}
void retro_get_system_av_info(retro_system_av_info *info) {
  *info = {};
  info->geometry.base_width = 320;
  info->geometry.base_height = 240;
  info->timing.fps = 60;
  info->timing.sample_rate = 44100;
}
bool retro_load_game(const retro_game_info *) {
  loaded = true;
  return true;
}
void retro_unload_game() { loaded = false; }
void retro_run() {
  if (frame >= 3)
    return;
  samples[frame][0] = inputState(0, RETRO_DEVICE_ANALOG, 0, 0);
  samples[frame][1] = inputState(0, RETRO_DEVICE_ANALOG, 0, 1);
  samples[frame][2] = inputState(0, RETRO_DEVICE_ANALOG, 1, 0);
  samples[frame][3] = inputState(0, RETRO_DEVICE_ANALOG, 1, 1);
  samples[frame][4] =
      inputState(0, RETRO_DEVICE_ANALOG, 2, RETRO_DEVICE_ID_JOYPAD_L2);
  samples[frame][5] =
      inputState(0, RETRO_DEVICE_ANALOG, 2, RETRO_DEVICE_ID_JOYPAD_R2);
  samples[frame][6] =
      inputState(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B);
  samples[frame][7] = inputState(1, RETRO_DEVICE_ANALOG, 0, 0);
  samples[frame][8] =
      inputState(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L2);
  samples[frame][9] = inputState(0, RETRO_DEVICE_ANALOG, 3, 0);

  SDL_Event event{};
  if (frame == 0) {
    for (int axis = 0; axis < 4; ++axis)
      SDL_JoystickSetVirtualAxis(joystick, axis, 0);
    SDL_JoystickSetVirtualAxis(joystick, 4, -32768);
    SDL_JoystickSetVirtualAxis(joystick, 5, -32768);
    SDL_JoystickSetVirtualButton(joystick, 1, 1);
    event.type = SDL_KEYDOWN;
    event.key.keysym.sym = SDLK_UP;
    SDL_PushEvent(&event);
    event.key.keysym.sym = SDLK_KP_6;
    SDL_PushEvent(&event);
    event.key.keysym.sym = SDLK_q;
    SDL_PushEvent(&event);
  } else if (frame == 1) {
    SDL_JoystickSetVirtualButton(joystick, 1, 0);
    event.type = SDL_KEYUP;
    event.key.keysym.sym = SDLK_UP;
    SDL_PushEvent(&event);
    event.key.keysym.sym = SDLK_KP_6;
    SDL_PushEvent(&event);
    event.key.keysym.sym = SDLK_q;
    SDL_PushEvent(&event);
  } else {
    event.type = SDL_QUIT;
    SDL_PushEvent(&event);
  }
  ++frame;
}
}

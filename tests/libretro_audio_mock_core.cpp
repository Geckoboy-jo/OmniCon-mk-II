#include "../third_party/SameBoy/libretro/libretro.h"
#include <SDL2/SDL.h>
#include <cassert>
#include <cstdlib>
#include <cstring>

namespace {
retro_audio_sample_t audioSample = nullptr;
retro_audio_sample_batch_t audioBatch = nullptr;
unsigned frame = 0;
unsigned sampleRate = 44100;
retro_environment_t environment = nullptr;
bool loaded = false;
bool contextDestroyed = false;
bool hardwareTest = false;

void contextReset() {}
void contextDestroy() {
  assert(!loaded);
  assert(!contextDestroyed);
  assert(SDL_GL_GetCurrentContext());
  contextDestroyed = true;
}
} // namespace

extern "C" {
void retro_init() {}
void retro_deinit() { assert(!hardwareTest || contextDestroyed); }
void retro_set_environment(retro_environment_t callback) {
  environment = callback;
}
void retro_set_video_refresh(retro_video_refresh_t) {}
void retro_set_audio_sample(retro_audio_sample_t callback) {
  audioSample = callback;
}
void retro_set_audio_sample_batch(retro_audio_sample_batch_t callback) {
  audioBatch = callback;
}
void retro_set_input_poll(retro_input_poll_t) {}
void retro_set_input_state(retro_input_state_t) {}
void retro_set_controller_port_device(unsigned, unsigned) {}
void retro_get_system_av_info(retro_system_av_info *info) {
  *info = {};
  info->geometry.base_width = 256;
  info->geometry.base_height = 384;
  info->timing.fps = 60;
  info->timing.sample_rate = sampleRate;
}
void retro_get_system_info(retro_system_info *info) {
  *info = {};
  info->need_fullpath = false;
}
bool retro_load_game(const retro_game_info *info) {
  frame = 0;
  loaded = true;
  contextDestroyed = false;
  hardwareTest = std::getenv("OMNICON_TEST_HW_RENDER") != nullptr;
  sampleRate = std::strstr(info->path, ".3ds") ? 32768 : 44100;
  if (hardwareTest) {
    retro_hw_render_callback hardware{};
    hardware.context_type = RETRO_HW_CONTEXT_OPENGL_CORE;
    hardware.version_major = 3;
    hardware.version_minor = 3;
    hardware.context_reset = contextReset;
    hardware.context_destroy = contextDestroy;
    assert(environment(RETRO_ENVIRONMENT_SET_HW_RENDER, &hardware));
  }
  return true;
}
void retro_unload_game() { loaded = false; }
void retro_run() {
  audioSample(1234, -1234);
  int16_t samples[1470];
  for (unsigned i = 0; i < 1470; i += 2) {
    samples[i] = 1234;
    samples[i + 1] = -1234;
  }
  audioBatch(samples, sampleRate / 60);
  if (++frame >= 24) {
    SDL_Event event{};
    event.type = SDL_QUIT;
    SDL_PushEvent(&event);
  }
}
}

#include "../source/3DS.hpp"
#include "../source/Atari2600.hpp"
#include "../source/Atari5200.hpp"
#include "../source/NDS.hpp"
#include "../source/PS1.hpp"
#include "../source/PS2.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
std::atomic<unsigned> playedFrames{0};
int expectedSampleRate = 44100;
SDL_AudioCallback originalCallback = nullptr;
void *originalUserdata = nullptr;

void captureAudio(void *, Uint8 *stream, int length) {
  originalCallback(originalUserdata, stream, length);
  const auto *samples = reinterpret_cast<const int16_t *>(stream);
  for (int i = 0; i + 1 < length / int(sizeof(int16_t)); i += 2) {
    if (samples[i] == 0 && samples[i + 1] == 0)
      continue;
    assert(samples[i] == 1234 && samples[i + 1] == -1234);
    ++playedFrames;
  }
}
} // namespace

extern "C" SDL_Renderer *__real_SDL_CreateRenderer(SDL_Window *, int, Uint32);
extern "C" SDL_Renderer *__wrap_SDL_CreateRenderer(SDL_Window *window,
                                                   int index, Uint32) {
  // The headless dummy video driver only supports software rendering.
  return __real_SDL_CreateRenderer(window, index, SDL_RENDERER_SOFTWARE);
}

extern "C" SDL_AudioDeviceID __real_SDL_OpenAudioDevice(const char *, int,
                                                        const SDL_AudioSpec *,
                                                        SDL_AudioSpec *, int);
extern "C" SDL_AudioDeviceID
__wrap_SDL_OpenAudioDevice(const char *name, int capture,
                           const SDL_AudioSpec *desired,
                           SDL_AudioSpec *obtained, int changes) {
  assert(desired->freq == expectedSampleRate);
  assert(desired->format == AUDIO_S16SYS && desired->channels == 2);
  if (!desired->callback)
    return __real_SDL_OpenAudioDevice(name, capture, desired, obtained,
                                      changes);
  originalCallback = desired->callback;
  originalUserdata = desired->userdata;
  SDL_AudioSpec monitored = *desired;
  monitored.callback = captureAudio;
  monitored.userdata = nullptr;
  return __real_SDL_OpenAudioDevice(name, capture, &monitored, obtained,
                                    changes);
}

template <typename Emulator> void testAudio(const char *rom, int sampleRate) {
  expectedSampleRate = sampleRate;
  std::ofstream(rom, std::ios::binary) << "Synthetic test content";
  const Uint32 shellSubsystems = SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER;
  for (Uint32 initialized :
       {shellSubsystems, Uint32(0), shellSubsystems | SDL_INIT_AUDIO}) {
    SDL_Quit();
    assert(SDL_Init(initialized) == 0);
    playedFrames = 0;
    {
      Emulator game;
      assert(game.loadRom(rom));
      game.runInteractive();
      assert((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) != 0);
      assert(playedFrames.load() > 0);
    }
  }
  SDL_Quit();
}

int main(int argc, char **argv) {
  assert(argc == 3);
  assert(setenv("OMNICON_NDS_CORE", argv[1], 1) == 0);
  assert(setenv("OMNICON_3DS_CORE", argv[1], 1) == 0);
  assert(setenv("OMNICON_ATARI2600_CORE", argv[1], 1) == 0);
  assert(setenv("OMNICON_ATARI5200_CORE", argv[1], 1) == 0);
  assert(setenv("OMNICON_PS1_CORE", argv[1], 1) == 0);
  assert(setenv("OMNICON_PS2_CORE", argv[1], 1) == 0);
  assert(SDL_setenv("SDL_VIDEODRIVER", "dummy", 1) == 0);
  assert(SDL_setenv("SDL_AUDIODRIVER", "dummy", 0) == 0);
  std::filesystem::current_path(argv[2]);
  testAudio<NDSEmulation>("synthetic.nds", 44100);
  testAudio<N3DSEmulation>("synthetic.3ds", 32768);
  testAudio<Atari2600Emulation>("synthetic.a26", 44100);
  testAudio<Atari5200Emulation>("synthetic.a52", 44100);
  testAudio<PS1Emulation>("synthetic.iso", 44100);
  testAudio<PS2Emulation>("synthetic.iso", 44100);
  assert(unsetenv("OMNICON_ATARI2600_CORE") == 0);
  const std::filesystem::path cores = "third_party/libretro";
  std::filesystem::create_directories(cores);
  std::ofstream(cores / "stella2014_libretro.so") << "invalid core";
  std::ofstream(cores / "prosystem_libretro.so") << "not an Atari 2600 core";
  std::filesystem::create_symlink(argv[1], cores / "stella_libretro.so");
  testAudio<Atari2600Emulation>("synthetic.a26", 44100);
  std::cout << "Libretro audio initialization and output tests passed\n";
}

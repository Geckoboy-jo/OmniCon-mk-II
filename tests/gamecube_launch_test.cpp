#include "../source/GameCube.hpp"
#include "../source/SaveManager.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

void postShellMessage(const std::string &text) { std::cerr << text << '\n'; }

namespace {
bool child = false;
bool rendererCreated = false;
std::atomic<size_t> audioFrames{0};
SDL_AudioCallback originalCallback = nullptr;
void *originalUserdata = nullptr;

void captureAudio(void *, Uint8 *stream, int length) {
  originalCallback(originalUserdata, stream, length);
  const auto *samples = reinterpret_cast<const int16_t *>(stream);
  for (int i = 0; i + 1 < length / int(sizeof(int16_t)); i += 2) {
    if (samples[i] == 0 && samples[i + 1] == 0)
      continue;
    assert(samples[i] == 1234 && samples[i + 1] == -1234);
    ++audioFrames;
  }
}
} // namespace

extern "C" int __real_SDL_InitSubSystem(Uint32);
extern "C" int __wrap_SDL_InitSubSystem(Uint32 flags) {
  if (child && (flags & SDL_INIT_VIDEO)) {
    assert(!std::getenv("MESA_GL_VERSION_OVERRIDE"));
    assert(!std::getenv("MESA_GLSL_VERSION_OVERRIDE"));
    assert(!std::getenv("MESA_LOADER_DRIVER_OVERRIDE"));
    assert(!std::getenv("GALLIUM_DRIVER"));
    const char *software = std::getenv("LIBGL_ALWAYS_SOFTWARE");
    if (std::getenv("OMNICON_GAMECUBE_SOFTWARE_GL"))
      assert(software && std::string(software) == "1");
    else
      assert(!software);
  }
  return __real_SDL_InitSubSystem(flags);
}

extern "C" SDL_Window *__real_SDL_CreateWindow(const char *, int, int, int, int,
                                               Uint32);
extern "C" SDL_Window *__wrap_SDL_CreateWindow(const char *title, int x, int y,
                                               int w, int h, Uint32 flags) {
  flags &= ~(SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN_DESKTOP);
  return __real_SDL_CreateWindow(title, x, y, w, h, flags | SDL_WINDOW_HIDDEN);
}

extern "C" SDL_Renderer *__real_SDL_CreateRenderer(SDL_Window *, int, Uint32);
extern "C" SDL_Renderer *__wrap_SDL_CreateRenderer(SDL_Window *window,
                                                   int index, Uint32 flags) {
  assert(!(flags & SDL_RENDERER_PRESENTVSYNC));
  rendererCreated = true;
  return __real_SDL_CreateRenderer(window, index, flags);
}

extern "C" SDL_AudioDeviceID __real_SDL_OpenAudioDevice(const char *, int,
                                                        const SDL_AudioSpec *,
                                                        SDL_AudioSpec *, int);
extern "C" SDL_AudioDeviceID
__wrap_SDL_OpenAudioDevice(const char *name, int capture,
                           const SDL_AudioSpec *desired,
                           SDL_AudioSpec *obtained, int changes) {
  assert(desired->callback);
  assert(desired->freq == 44100);
  assert(desired->format == AUDIO_S16SYS && desired->channels == 2);
  if (std::getenv("GC_TEST_AUDIO_FAIL")) {
    SDL_SetError("Synthetic audio device failure");
    return 0;
  }
  originalCallback = desired->callback;
  originalUserdata = desired->userdata;
  SDL_AudioSpec monitored = *desired;
  monitored.callback = captureAudio;
  monitored.userdata = nullptr;
  return __real_SDL_OpenAudioDevice(name, capture, &monitored, obtained,
                                    changes);
}

int main(int argc, char **argv) {
  if (argc == 4 && std::string(argv[1]) == "--omnicon-gamecube-child") {
    if (std::getenv("GC_TEST_CHILD_FAIL"))
      return 1;
    child = true;
    const int result = GameCubeEmulation::runStandalone(argv[2], argv[3]);
    if (std::getenv("GC_TEST_AUDIO_FAIL"))
      return result;
    assert(result == 0);
    assert(rendererCreated);
    assert(audioFrames.load() >= 12 * 735);
    assert(GameCubeEmulation::globalInputMode ==
           GameCubeEmulation::InputMode::KeyboardOnly);
    const auto &keys = GameCubeEmulation::globalKeyBindings;
    assert(keys.up == SDLK_i && keys.cross == SDLK_c && keys.r2 == SDLK_F12);
    const auto &buttons = GameCubeEmulation::globalControllerBindings;
    assert(buttons.up == SDL_CONTROLLER_BUTTON_Y &&
           buttons.cross == SDL_CONTROLLER_BUTTON_BACK &&
           buttons.r1 == SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    SDL_Quit();
    return 0;
  }
  assert(argc == 3);
  assert(setenv("OMNICON_DOLPHIN_LIBRETRO", "1", 1) == 0);
  assert(setenv("OMNICON_GAMECUBE_CORE", argv[1], 1) == 0);
  assert(setenv("SDL_AUDIODRIVER", "dummy", 1) == 0);
  assert(unsetenv("OMNICON_GAMECUBE_SOFTWARE_GL") == 0);
  std::filesystem::current_path(argv[2]);
  std::ofstream("test game.rvz", std::ios::binary) << "Synthetic test content";
  assert(SaveManager::instance().init("saves/test.db"));
  SaveManager::instance().put("test game.rvz", {1, 2, 3});

  // Match the full program's 3DS startup hook and cached shell context.
  assert(setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1) == 0);
  assert(setenv("MESA_GL_VERSION_OVERRIDE", "4.5", 1) == 0);
  assert(setenv("MESA_GLSL_VERSION_OVERRIDE", "450", 1) == 0);
  assert(SDL_Init(SDL_INIT_VIDEO) == 0);
  SDL_Window *shell = SDL_CreateWindow("test shell", 0, 0, 320, 240,
                                       SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
  assert(shell);
  SDL_GLContext context = SDL_GL_CreateContext(shell);
  assert(context);

  GameCubeEmulation settings;
  GameCubeEmulation::globalInputMode =
      GameCubeEmulation::InputMode::KeyboardOnly;
  GameCubeEmulation::globalKeyBindings.up = SDLK_i;
  GameCubeEmulation::globalKeyBindings.cross = SDLK_c;
  GameCubeEmulation::globalKeyBindings.r2 = SDLK_F12;
  GameCubeEmulation::globalControllerBindings.up = SDL_CONTROLLER_BUTTON_Y;
  GameCubeEmulation::globalControllerBindings.cross =
      SDL_CONTROLLER_BUTTON_BACK;
  GameCubeEmulation::globalControllerBindings.r1 =
      SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
  assert(GameCubeEmulation::runStandalone("test game.rvz", "invalid") == 1);
  assert(!GameCubeEmulation::launchIsolated("missing.rvz"));
  assert(setenv("GC_TEST_CHILD_FAIL", "1", 1) == 0);
  assert(!GameCubeEmulation::launchIsolated("test game.rvz"));
  assert(unsetenv("GC_TEST_CHILD_FAIL") == 0);
  assert(setenv("GC_TEST_AUDIO_FAIL", "1", 1) == 0);
  assert(!GameCubeEmulation::launchIsolated("test game.rvz"));
  assert(unsetenv("GC_TEST_AUDIO_FAIL") == 0);
  std::vector<unsigned char> data;
  assert(SaveManager::instance().get("test game.rvz", data));
  assert(GameCubeEmulation::launchIsolated("test game.rvz"));
  assert(SaveManager::instance().get("test game.rvz", data));
  assert(data == std::vector<unsigned char>({1, 2, 3}));
  assert(setenv("OMNICON_GAMECUBE_SOFTWARE_GL", "1", 1) == 0);
  assert(GameCubeEmulation::launchIsolated("test game.rvz"));
  assert(std::string(std::getenv("LIBGL_ALWAYS_SOFTWARE")) == "1");
  assert(std::string(std::getenv("MESA_GL_VERSION_OVERRIDE")) == "4.5");
  assert(std::string(std::getenv("MESA_GLSL_VERSION_OVERRIDE")) == "450");
  SDL_GL_DeleteContext(context);
  SDL_DestroyWindow(shell);
  SDL_Quit();
  std::cout
      << "GameCube isolated launch, controls, pacing and audio tests passed\n";
}

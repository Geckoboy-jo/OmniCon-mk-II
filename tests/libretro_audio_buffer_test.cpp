#include "../source/LibretroAudioOutput.hpp"
#include <cassert>

namespace {
SDL_AudioSpec spec{};
bool paused = true;

std::vector<int16_t> signal(int first, int frames) {
  std::vector<int16_t> samples;
  for (int i = first; i < first + frames; ++i) {
    samples.push_back(static_cast<int16_t>(i));
    samples.push_back(static_cast<int16_t>(-i));
  }
  return samples;
}

std::vector<int16_t> pull(int frames) {
  std::vector<int16_t> samples(frames * 2, -1);
  spec.callback(spec.userdata, reinterpret_cast<Uint8 *>(samples.data()),
                static_cast<int>(samples.size() * sizeof(int16_t)));
  return samples;
}
} // namespace

extern "C" SDL_AudioDeviceID
__wrap_SDL_OpenAudioDevice(const char *, int, const SDL_AudioSpec *desired,
                           SDL_AudioSpec *obtained, int) {
  spec = *obtained = *desired;
  paused = true;
  return 2;
}
extern "C" void __wrap_SDL_CloseAudioDevice(SDL_AudioDeviceID) {}
extern "C" void __wrap_SDL_LockAudioDevice(SDL_AudioDeviceID) {}
extern "C" void __wrap_SDL_UnlockAudioDevice(SDL_AudioDeviceID) {}
extern "C" void __wrap_SDL_PauseAudioDevice(SDL_AudioDeviceID, int value) {
  paused = value != 0;
}

int main() {
  LibretroAudioOutput output;
  assert(output.open(1000, "[test]"));
  auto queue = [&](int first, int frames) {
    const auto samples = signal(first, frames);
    output.queueFrames(samples.data(), frames);
  };
  queue(1, 20);
  assert(paused);
  assert(pull(40) == std::vector<int16_t>(80, 0));
  queue(21, 60);
  assert(!paused);
  assert(pull(40) == signal(1, 40));
  assert(pull(40) == signal(41, 40));
  assert(pull(40) == std::vector<int16_t>(80, 0));

  queue(81, 20);
  assert(pull(40) == std::vector<int16_t>(80, 0));
  queue(101, 80);
  assert(pull(40) == signal(81, 40));
  auto partial = signal(121, 60);
  partial.resize(160, 0);
  assert(pull(80) == partial);

  queue(181, 120);
  assert(pull(100) == signal(181, 100));
  queue(301, 180);
  assert(pull(200) == signal(281, 200));
  output.close();
  std::cout
      << "Audio prebuffer, underrun recovery, and wraparound tests passed\n";
}

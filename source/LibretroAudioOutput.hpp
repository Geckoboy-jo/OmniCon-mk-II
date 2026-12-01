#pragma once

#include <SDL2/SDL.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

class LibretroAudioOutput {
public:
  LibretroAudioOutput() = default;
  LibretroAudioOutput(const LibretroAudioOutput &) = delete;
  LibretroAudioOutput &operator=(const LibretroAudioOutput &) = delete;
  ~LibretroAudioOutput() { close(); }

  bool open(int sampleRate, const char *label) {
    if (device_ != 0 && sampleRate_ == sampleRate)
      return true;
    close();
    SDL_AudioSpec desired{}, obtained{};
    desired.freq = sampleRate;
    desired.format = AUDIO_S16SYS;
    desired.channels = 2;
    desired.samples = 2048;
    // SDL 2.0's queued-audio thread has a fixed 64 KB stack, too small for
    // the thread-local storage of OmniCon's dependencies on some Linux builds.
    desired.callback = audioCallback;
    desired.userdata = this;
    device_ = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained, 0);
    if (device_ == 0) {
      std::cerr << label << " Audio open failed: " << SDL_GetError() << "\n";
      return false;
    }
    sampleRate_ = obtained.freq > 0 ? obtained.freq : sampleRate;
    buffer_.assign(static_cast<size_t>(sampleRate_) * obtained.channels / 5, 0);
    read_ = write_ = count_ = 0;
    // Prime playback before starting; after a stall, refill rather than
    // repeatedly alternating a short burst of samples with silence.
    prebufferFrames_ = static_cast<size_t>(sampleRate_) * 80 / 1000;
    started_ = primed_ = false;
    return true;
  }

  void close() {
    if (device_ != 0) {
      SDL_CloseAudioDevice(device_);
      device_ = 0;
    }
    buffer_.clear();
    read_ = write_ = count_ = 0;
    started_ = primed_ = false;
  }

  void queueFrames(const int16_t *data, size_t frames) {
    if (!data || frames == 0 || device_ == 0)
      return;
    bool startPlayback = false;
    SDL_LockAudioDevice(device_);
    const size_t samples = frames * 2;
    if (samples <= buffer_.size() - count_) {
      const size_t first = std::min(samples, buffer_.size() - write_);
      std::copy_n(data, first, buffer_.data() + write_);
      std::copy_n(data + first, samples - first, buffer_.data());
      write_ = (write_ + samples) % buffer_.size();
      count_ += samples;
    }
    if (!started_ && count_ >= prebufferFrames_ * 2) {
      started_ = primed_ = true;
      startPlayback = true;
    }
    SDL_UnlockAudioDevice(device_);
    if (startPlayback)
      SDL_PauseAudioDevice(device_, 0);
  }

private:
  static void audioCallback(void *userdata, Uint8 *stream, int length) {
    static_cast<LibretroAudioOutput *>(userdata)->pull(stream, length);
  }

  void pull(Uint8 *stream, int length) {
    std::memset(stream, 0, static_cast<size_t>(length));
    if (!primed_) {
      if (count_ < prebufferFrames_ * 2)
        return;
      primed_ = true;
    }
    const size_t requested = static_cast<size_t>(length) / sizeof(int16_t);
    const size_t samples = std::min(requested, count_);
    if (samples < requested) {
      primed_ = false;
      prebufferFrames_ =
          std::min(static_cast<size_t>(sampleRate_) * 160 / 1000,
                   prebufferFrames_ + static_cast<size_t>(sampleRate_) * 20 /
                                          1000);
    }
    if (samples == 0)
      return;
    auto *output = reinterpret_cast<int16_t *>(stream);
    const size_t first = std::min(samples, buffer_.size() - read_);
    std::copy_n(buffer_.data() + read_, first, output);
    std::copy_n(buffer_.data(), samples - first, output + first);
    read_ = (read_ + samples) % buffer_.size();
    count_ -= samples;
  }

  SDL_AudioDeviceID device_ = 0;
  int sampleRate_ = 0;
  std::vector<int16_t> buffer_;
  size_t read_ = 0;
  size_t write_ = 0;
  size_t count_ = 0;
  size_t prebufferFrames_ = 0;
  bool started_ = false;
  bool primed_ = false;
};

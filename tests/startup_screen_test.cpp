#include "StartupScreen.hpp"

#include <SDL2/SDL.h>
#include <atomic>
#include <cassert>
#include <chrono>
#include <thread>

using namespace std::chrono_literals;

int main() {
  SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
  assert(SDL_Init(SDL_INIT_VIDEO) == 0);
  SDL_Surface *surface =
      SDL_CreateRGBSurfaceWithFormat(0, 1280, 720, 32, SDL_PIXELFORMAT_RGBA32);
  assert(surface);
  SDL_Renderer *renderer = SDL_CreateSoftwareRenderer(surface);
  assert(renderer);
  SDL_Surface *titleSurface =
      SDL_CreateRGBSurfaceWithFormat(0, 500, 60, 32, SDL_PIXELFORMAT_RGBA32);
  assert(titleSurface);
  SDL_FillRect(titleSurface, nullptr,
               SDL_MapRGBA(titleSurface->format, 255, 255, 255, 255));
  SDL_Texture *title = SDL_CreateTextureFromSurface(renderer, titleSurface);
  assert(title);
  SDL_FreeSurface(titleSurface);

  auto pixel = [&](int x, int y) {
    return static_cast<Uint32 *>(surface->pixels)[y * surface->pitch / 4 + x];
  };
  StartupScreen::render(renderer, title, nullptr, 0.0f);
  const Uint32 earlyGem = pixel(640, 250);
  const Uint32 earlyTitle = pixel(640, 455);
  StartupScreen::render(renderer, title, nullptr, 3.0f);
  assert(pixel(640, 250) != earlyGem);
  assert(pixel(640, 455) != earlyTitle);
  const Uint32 beforeHint = pixel(640, 590);
  StartupScreen::render(renderer, title, title, 5.0f);
  assert(pixel(640, 590) != beforeHint);
  const Uint32 beforeConsole = pixel(50, 580);
  StartupScreen::render(renderer, title, nullptr, 5.0f, title);
  assert(pixel(50, 580) != beforeConsole);
  SDL_DestroyTexture(title);
  SDL_DestroyRenderer(renderer);
  SDL_FreeSurface(surface);
  SDL_Quit();

  const auto mainThread = std::this_thread::get_id();
  std::atomic<bool> workerRan{false};
  const auto start = std::chrono::steady_clock::now();
  assert(StartupScreen::run([&]() {
           workerRan = std::this_thread::get_id() != mainThread;
           std::this_thread::sleep_for(100ms);
           return 0;
         }) == 0);
  assert(workerRan);
  assert(std::chrono::steady_clock::now() - start >= 3s);

  const auto failureStart = std::chrono::steady_clock::now();
  assert(StartupScreen::run([] { return 7; }) == 7);
  assert(std::chrono::steady_clock::now() - failureStart < 3s);

  const auto closeStart = std::chrono::steady_clock::now();
  assert(StartupScreen::run([] {
           std::this_thread::sleep_for(100ms);
           SDL_Event event{};
           event.type = SDL_QUIT;
           SDL_PushEvent(&event);
           std::this_thread::sleep_for(100ms);
           return 0;
         }) == 1);
  assert(std::chrono::steady_clock::now() - closeStart < 3s);

  SDL_setenv("SDL_VIDEODRIVER", "invalid", 1);
  bool fallbackRan = false;
  assert(StartupScreen::run([&]() {
           fallbackRan = std::this_thread::get_id() == mainThread;
           return 9;
         }) == 9);
  assert(fallbackRan);
}

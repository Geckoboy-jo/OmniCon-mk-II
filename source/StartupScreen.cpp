#include "StartupScreen.hpp"

#include <SDL2/SDL_ttf.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <iostream>
#include <system_error>

namespace StartupScreen {
namespace {

constexpr int kWidth = 1280;
constexpr int kHeight = 720;
constexpr float kIntroDuration = 3.5f;

float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }

void color(SDL_Renderer *renderer, int r, int g, int b, int a = 255) {
  SDL_SetRenderDrawColor(renderer, r, g, b, a);
}

void triangle(SDL_Renderer *renderer, SDL_FPoint a, SDL_FPoint b, SDL_FPoint c,
              SDL_Color shade) {
  color(renderer, shade.r, shade.g, shade.b, shade.a);
  const int top = static_cast<int>(std::floor(std::min({a.y, b.y, c.y})));
  const int bottom = static_cast<int>(std::ceil(std::max({a.y, b.y, c.y})));
  for (int y = top; y <= bottom; ++y) {
    float intersections[3];
    int count = 0;
    const SDL_FPoint points[] = {a, b, c, a};
    for (int i = 0; i < 3; ++i) {
      const auto &p = points[i];
      const auto &q = points[i + 1];
      if ((y >= p.y && y < q.y) || (y >= q.y && y < p.y))
        intersections[count++] = p.x + (y - p.y) * (q.x - p.x) / (q.y - p.y);
    }
    if (count >= 2)
      SDL_RenderDrawLine(renderer, static_cast<int>(intersections[0]), y,
                         static_cast<int>(intersections[1]), y);
  }
}

SDL_Texture *makeText(SDL_Renderer *renderer, const char *text, int size) {
  const char *fonts[] = {
      "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
      "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
      "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
      "/usr/share/fonts/truetype/ubuntu/Ubuntu-B.ttf",
      "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
      "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
      "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf"};
  for (const char *path : fonts) {
    TTF_Font *font = TTF_OpenFont(path, size);
    if (!font)
      continue;
    SDL_Surface *surface =
        TTF_RenderUTF8_Blended(font, text, {218, 255, 239, 255});
    TTF_CloseFont(font);
    if (!surface)
      continue;
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    if (texture)
      return texture;
  }
  return nullptr;
}

} // namespace

void render(SDL_Renderer *renderer, SDL_Texture *title, SDL_Texture *hint,
            float seconds) {
  SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
  color(renderer, 2, 8, 13);
  SDL_RenderClear(renderer);

  const float reveal = clamp01(seconds / 1.2f);
  const float pulse = 0.75f + 0.25f * std::sin(seconds * 2.0f);
  for (int i = 12; i > 0; --i) {
    const int w = 100 + i * 36;
    const int h = 70 + i * 22;
    SDL_Rect glow = {kWidth / 2 - w / 2, 275 - h / 2, w, h};
    color(renderer, 0, 100, 65, static_cast<int>(3 * reveal * pulse));
    SDL_RenderFillRect(renderer, &glow);
  }

  for (int i = 0; i < 70; ++i) {
    const int x = (i * 197 + 37) % kWidth;
    const int y = (i * 113 + 59) % kHeight;
    const int alpha = static_cast<int>(
        (25 + 55 * (0.5f + 0.5f * std::sin(seconds * 1.3f + i))) * reveal);
    color(renderer, 83, 220, 167, alpha);
    SDL_RenderDrawPoint(renderer, x, y);
  }

  const float scale = 0.75f + 0.25f * reveal;
  const float sway = std::sin(seconds * 0.8f) * 25.0f;
  const float cy = 270.0f + std::sin(seconds * 1.3f) * 6.0f;
  const SDL_FPoint top = {640, cy - 125 * scale};
  const SDL_FPoint left = {640 - 105 * scale, cy - 35 * scale};
  const SDL_FPoint right = {640 + 105 * scale, cy - 35 * scale};
  const SDL_FPoint bottom = {640, cy + 125 * scale};
  const SDL_FPoint center = {640 + sway * scale, cy};
  const auto alpha = static_cast<Uint8>(255 * reveal);
  triangle(renderer, top, left, center, {23, 182, 111, alpha});
  triangle(renderer, top, center, right, {95, 255, 180, alpha});
  triangle(renderer, left, bottom, center, {0, 95, 66, alpha});
  triangle(renderer, center, bottom, right, {8, 146, 97, alpha});
  color(renderer, 176, 255, 213, static_cast<int>(210 * reveal));
  const SDL_Point outline[] = {
      {static_cast<int>(top.x), static_cast<int>(top.y)},
      {static_cast<int>(left.x), static_cast<int>(left.y)},
      {static_cast<int>(bottom.x), static_cast<int>(bottom.y)},
      {static_cast<int>(right.x), static_cast<int>(right.y)},
      {static_cast<int>(top.x), static_cast<int>(top.y)}};
  SDL_RenderDrawLines(renderer, outline, 5);
  SDL_RenderDrawLine(renderer, static_cast<int>(left.x),
                     static_cast<int>(left.y), static_cast<int>(right.x),
                     static_cast<int>(right.y));

  const float titleReveal = clamp01((seconds - 1.5f) / 1.25f);
  if (title && titleReveal > 0) {
    int w = 0, h = 0;
    SDL_QueryTexture(title, nullptr, nullptr, &w, &h);
    const float titleScale = 0.85f + 0.15f * titleReveal;
    w = static_cast<int>(std::min(w, 760) * titleScale);
    h = static_cast<int>(h * titleScale);
    SDL_Rect dst = {kWidth / 2 - w / 2, 455 - h / 2, w, h};
    SDL_SetTextureAlphaMod(title, static_cast<Uint8>(255 * titleReveal));
    SDL_RenderCopy(renderer, title, nullptr, &dst);
  }
  color(renderer, 80, 230, 165, static_cast<int>(160 * titleReveal));
  const int line = static_cast<int>(300 * titleReveal);
  SDL_RenderDrawLine(renderer, 640 - line, 510, 640 + line, 510);
  const int dot = static_cast<int>(seconds * 4) % 3;
  for (int i = 0; i < 3; ++i) {
    color(renderer, 80, 230, 165, i == dot ? 210 : 55);
    SDL_Rect point = {622 + i * 16, 548, 5, 5};
    SDL_RenderFillRect(renderer, &point);
  }
  if (hint && seconds > 4.0f) {
    int w = 0, h = 0;
    SDL_QueryTexture(hint, nullptr, nullptr, &w, &h);
    SDL_Rect dst = {kWidth / 2 - w / 2, 588, w, h};
    SDL_SetTextureAlphaMod(hint, 150);
    SDL_RenderCopy(renderer, hint, nullptr, &dst);
  }
  SDL_RenderPresent(renderer);
}

int run(const std::function<int()> &initialize) {
  if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0)
    return initialize();

  SDL_Rect bounds = {0, 0, kWidth, kHeight};
  SDL_GetDisplayBounds(0, &bounds);
  if (bounds.w <= 0 || bounds.h <= 0)
    bounds = {0, 0, kWidth, kHeight};
  SDL_Window *window =
      SDL_CreateWindow("OmniCon", bounds.x, bounds.y, bounds.w, bounds.h,
                       SDL_WINDOW_SHOWN | SDL_WINDOW_BORDERLESS);
  SDL_Renderer *renderer =
      window ? SDL_CreateRenderer(window, -1,
                                  SDL_RENDERER_ACCELERATED |
                                      SDL_RENDERER_PRESENTVSYNC)
             : nullptr;
  if (window && !renderer)
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
  if (!renderer) {
    if (window)
      SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return initialize();
  }
  SDL_RenderSetLogicalSize(renderer, kWidth, kHeight);
  const bool ttfReady = TTF_Init() == 0;
  SDL_Texture *title =
      ttfReady ? makeText(renderer, "O M N I C O N", 72) : nullptr;
  SDL_Texture *hint =
      ttfReady ? makeText(renderer, "CHECK TERMINAL FOR SETUP PROMPTS", 16)
               : nullptr;
  render(renderer, title, hint, 0);

  auto cleanup = [&]() {
    if (title)
      SDL_DestroyTexture(title);
    if (hint)
      SDL_DestroyTexture(hint);
    if (ttfReady)
      TTF_Quit();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
  };
  std::future<int> work;
  try {
    work = std::async(std::launch::async, initialize);
  } catch (const std::system_error &error) {
    std::cerr << "[Startup] " << error.what() << "\n";
    cleanup();
    return initialize();
  }

  int result = 1;
  try {
    const auto start = std::chrono::steady_clock::now();
    bool closed = false;
    bool finished = false;
    for (;;) {
      SDL_Event event;
      while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
          closed = true;
          SDL_HideWindow(window);
        }
      }
      const float seconds =
          std::chrono::duration<float>(std::chrono::steady_clock::now() - start)
              .count();
      if (!finished && work.wait_for(std::chrono::milliseconds(0)) ==
                           std::future_status::ready) {
        result = work.get();
        finished = true;
      }
      if (finished && (result != 0 || closed || seconds >= kIntroDuration)) {
        if (closed && result == 0)
          result = 1;
        break;
      }
      if (!closed)
        render(renderer, title, hint, seconds);
      SDL_Delay(16);
    }
  } catch (const std::exception &error) {
    std::cerr << "[Startup] " << error.what() << "\n";
  }
  cleanup();
  return result;
}

} // namespace StartupScreen

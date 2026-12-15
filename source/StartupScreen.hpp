#pragma once

#include <SDL2/SDL.h>
#include <functional>

namespace StartupScreen {

void render(SDL_Renderer *renderer, SDL_Texture *title, SDL_Texture *hint,
            float seconds, SDL_Texture *consoleText = nullptr);
int run(const std::function<int()> &initialize);

} // namespace StartupScreen

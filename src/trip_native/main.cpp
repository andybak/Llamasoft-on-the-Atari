#include "pattern.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace {
using trip_native::Effect;
using trip_native::Mark;
using trip_native::Patterns;

// Slot zero is the background. Rotate slots 1..15, as in the Colour Cooker.
constexpr std::array<SDL_Color, 16> kPalette = {{
    {0, 0, 0, 255}, {31, 18, 83, 255}, {63, 30, 143, 255}, {95, 46, 207, 255},
    {95, 92, 255, 255}, {45, 153, 246, 255}, {35, 202, 224, 255}, {85, 240, 198, 255},
    {178, 255, 183, 255}, {255, 246, 184, 255}, {255, 201, 120, 255}, {255, 139, 89, 255},
    {250, 80, 125, 255}, {212, 62, 172, 255}, {175, 93, 225, 255}, {255, 229, 255, 255},
}};

void DrawPatterns(SDL_Renderer* renderer, int width, int height, const std::vector<Mark>& marks,
                  int palette_offset, bool mirror) {
  const float unit = std::min(width / 320.0f, height / 200.0f);
  for (const Mark& mark : marks) {
    const int slot = mark.colour == 0 ? 0 : 1 + (mark.colour - 1 + palette_offset) % 15;
    const SDL_Color colour = kPalette[slot];
    SDL_SetRenderDrawColor(renderer, colour.r, colour.g, colour.b, 255);
    const SDL_FRect rect{mark.centre_x * width + (mark.dx - mark.width / 2) * unit,
                         mark.centre_y * height + (mark.dy - mark.height / 2) * unit,
                         mark.width * unit, mark.height * unit};
    SDL_RenderFillRect(renderer, &rect);
    if (mirror) {
      const float x = width - rect.x - rect.w;
      const float y = height - rect.y - rect.h;
      const SDL_FRect copies[] = {{x, rect.y, rect.w, rect.h}, {rect.x, y, rect.w, rect.h},
                                  {x, y, rect.w, rect.h}};
      SDL_RenderFillRects(renderer, copies, 3);
    }
  }
}

void DrawHelp(SDL_Renderer* renderer, int width, int height) {
  const float scale = std::max(1.0f, std::floor(std::min(width / 520.0f, height / 320.0f)));
  SDL_SetRenderScale(renderer, scale, scale);
  SDL_SetRenderDrawColor(renderer, 222, 222, 235, 255);
  SDL_RenderDebugText(renderer, 12, 12, "Hold left mouse to paint");
  SDL_RenderDebugText(renderer, 12, 28, "1 Decay    2 Expandor    M Mirror    C Cycle colours");
  SDL_RenderDebugText(renderer, 12, 44, "Space Clear    F1 Help    F11 Fullscreen    Esc Quit");
  SDL_SetRenderScale(renderer, 1, 1);
}

int Perform(SDL_Window* window, SDL_Renderer* renderer) {
  Patterns patterns;
  std::vector<Mark> marks;
  Effect effect = Effect::Decay;
  bool mirror = true, cycle = true, help = true, painting = false;
  constexpr double tick = 1.0 / 50.0;
  constexpr double smoothing_delay = 4 * tick;
  double next_emit = 0, previous = SDL_GetTicksNS() / 1e9, palette_phase = 0;
  SDL_FPoint last_pointer{};
  const bool vsync = SDL_SetRenderVSync(renderer, 1);
  for (;;) {
    const Uint64 frame_start = SDL_GetTicksNS();
    const double now = frame_start / 1e9;
    const double elapsed = now - previous;
    int window_w, window_h;
    if (!SDL_GetWindowSize(window, &window_w, &window_h)) return 1;
    auto pointer = [window_w, window_h](float x, float y) -> SDL_FPoint {
      return {x / std::max(1, window_w), y / std::max(1, window_h)};
    };

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      switch (event.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
          return 0;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
          if (event.button.button == SDL_BUTTON_LEFT) {
            painting = true;
            help = false;
            last_pointer = pointer(event.button.x, event.button.y);
            patterns.Start(effect, last_pointer.x, last_pointer.y, now, smoothing_delay);
            next_emit = now + tick;
          }
          break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
          if (event.button.button == SDL_BUTTON_LEFT) painting = false;
          break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
          painting = false;
          break;
        case SDL_EVENT_KEY_DOWN:
          if (event.key.repeat) break;
          switch (event.key.key) {
            case SDLK_ESCAPE: return 0;
            case SDLK_1: effect = Effect::Decay; break;
            case SDLK_2: effect = Effect::Expandor; break;
            case SDLK_M: mirror = !mirror; break;
            case SDLK_C: cycle = !cycle; break;
            case SDLK_SPACE: patterns.Clear(); break;
            case SDLK_F1: help = !help; break;
            case SDLK_F11:
              SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
              break;
          }
          break;
      }
    }

    float mouse_x, mouse_y;
    SDL_GetMouseState(&mouse_x, &mouse_y);
    const SDL_FPoint current = pointer(mouse_x, mouse_y);
    if (painting) {
      // After a window drag or suspension, resume at the cursor without filling in the gap.
      if (elapsed > 0.25) next_emit = now;
      while (next_emit <= now) {
        const float t = elapsed > 0 ? static_cast<float>((next_emit - previous) / elapsed) : 1;
        patterns.Start(effect, std::lerp(last_pointer.x, current.x, t),
                       std::lerp(last_pointer.y, current.y, t), next_emit, smoothing_delay);
        next_emit += tick;
      }
    }
    last_pointer = current;
    previous = now;
    if (cycle) palette_phase = std::fmod(palette_phase + 6 * elapsed, 15.0);
    patterns.Sample(now, marks);

    int width, height;
    if (!SDL_GetRenderOutputSize(renderer, &width, &height)) return 1;
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    DrawPatterns(renderer, width, height, marks, static_cast<int>(palette_phase), mirror);
    if (help) DrawHelp(renderer, width, height);
    if (!SDL_RenderPresent(renderer)) return 1;
    constexpr Uint64 fallback_period = SDL_NS_PER_SECOND / 120;
    const Uint64 frame_time = SDL_GetTicksNS() - frame_start;
    if (!vsync && frame_time < fallback_period) SDL_DelayPrecise(fallback_period - frame_time);
  }
}
}  // namespace

int main(int, char**) {
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    SDL_Log("Trip-A-Tron video: %s", SDL_GetError());
    return 1;
  }
  SDL_Window* window = nullptr;
  SDL_Renderer* renderer = nullptr;
  int result = 1;
  if (SDL_CreateWindowAndRenderer("Trip-A-Tron | Native", 960, 600,
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &window, &renderer)) {
    result = Perform(window, renderer);
  }
  if (result) SDL_Log("Trip-A-Tron renderer: %s", SDL_GetError());
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return result;
}

#include "controls.h"
#include "atari_patterns.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace {
using trip_native::Effect;
using trip_native::Mark;
using trip_native::Patterns;

void DrawPatterns(SDL_Renderer* renderer, int width, int height, const std::vector<Mark>& marks,
                  const trip_native::PaletteColours& shown, int symmetry_mask,
                  const trip_native::InstrumentSettings& settings) {
  const float unit = std::min(width / 320.0f, height / 200.0f);
  std::array<SDL_FRect, 8> copies;
  for (const Mark& mark : marks) {
    const SDL_Color colour = shown[mark.colour];
    SDL_SetRenderDrawColor(renderer, colour.r, colour.g, colour.b, 255);
    auto sized = mark;
    sized.width *= settings.dot_sizes[int(mark.effect)];
    sized.height *= settings.dot_sizes[int(mark.effect)];
    auto rect = trip_native::MarkRect(sized, width, height, unit);
    int count = trip_native::SymmetryCopies(rect, width, height, symmetry_mask, copies);
    for (int i = 0; i < count; ++i)
      trip_native::DrawDot(renderer, copies[i], colour, settings.dot_shapes[int(mark.effect)],
                           settings.dot_softness[int(mark.effect)]);
  }
}

int Perform(SDL_Window* window, SDL_Renderer* renderer) {
  trip_native::Controls controls(renderer);
  trip_native::Gesture gesture;
  Patterns patterns;
  if (const char* base = SDL_GetBasePath()) {
    controls.scripts.directory = std::filesystem::path(std::u8string(base, base + SDL_strlen(base)));
    trip_native::LoadStartupPatterns(controls.scripts.directory, patterns);
  }
  double script_clock = 0;
  SDL_Point script_pointer{160, 100};
  std::vector<Mark> marks;
  constexpr double tick = trip_native::Gesture::tick;
  double next_emit = 0, previous = SDL_GetTicksNS() / 1e9;
  trip_native::PalettePhases phases{};
  SDL_FPoint last_pointer{};
  double pointer_time = previous;
#ifdef __APPLE__
  constexpr auto editModifiers = SDL_KMOD_CTRL | SDL_KMOD_GUI;
#else
  constexpr auto editModifiers = SDL_KMOD_CTRL;
#endif
  const bool vsync = SDL_SetRenderVSync(renderer, 1);
  auto emit = [&](std::size_t index, double when) {
    // Keep the whole cursor path for replay and Line trailback, including the rest ticks.
    if (!controls.timing.Emits(index)) return;
    const auto& point = gesture.At(index);
    float end_x = .5f, end_y = .5f;
    if (controls.effect == Effect::Line && patterns.line.trailback) {
      const auto lag = static_cast<std::size_t>(patterns.line.trailback);
      const auto& tail = gesture.At(index - std::min(lag, index));
      end_x = tail.x;
      end_y = tail.y;
    }
    if (!controls.scripts.name.empty()) {
      controls.scripts.Stroke(patterns, controls.effect, point.x, point.y, when, controls.delay_ticks * tick);
      return;
    }
    patterns.Start(controls.effect, point.x, point.y, when, controls.delay_ticks * tick, end_x, end_y);
  };
  auto record = [&](float x, float y, double when) { emit(gesture.Record(x, y, when), when); };
  auto advance = [&](float x, float y, double when) {
    if (!gesture.Recording()) return;
    const auto canvas = controls.Canvas();
    const float nx = std::clamp(x / canvas.w, 0.f, 1.f);
    const float ny = std::clamp(y / canvas.h, 0.f, 1.f);
    if (when - pointer_time > .25) next_emit = when;
    while (next_emit <= when) {
      const float t = when > pointer_time ? float((next_emit - pointer_time) / (when - pointer_time)) : 1;
      record(std::lerp(last_pointer.x, nx, t), std::lerp(last_pointer.y, ny, t), next_emit);
      next_emit += tick;
    }
    last_pointer = {nx, ny};
    pointer_time = when;
    if (x < 0 || y < 0 || x >= canvas.w || y >= canvas.h) gesture.Finish(when);
  };

  for (;;) {
    const Uint64 frame_start = SDL_GetTicksNS();
    const double now = frame_start / 1e9;
    int window_w, window_h;
    if (!SDL_GetWindowSize(window, &window_w, &window_h)) return 1;
    controls.Resize(window_w, window_h);
    controls.FinishPatch(patterns, phases);
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      const double when = std::clamp(event.common.timestamp / 1e9, previous, now);
      switch (event.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
          return 0;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
          if (event.button.button == SDL_BUTTON_RIGHT)
            controls.PickDecayMark(event.button.x, event.button.y, patterns.decay_radius);
          if (event.button.button == SDL_BUTTON_LEFT &&
              !controls.Press(event.button.x, event.button.y, patterns, gesture, when, window)) {
            auto canvas = controls.Canvas();
            last_pointer = {event.button.x / canvas.w, event.button.y / canvas.h};
            pointer_time = when;
            controls.help = false;
            gesture.Begin(when);
            record(last_pointer.x, last_pointer.y, when);
            next_emit = when + tick;
          }
          break;
        case SDL_EVENT_MOUSE_MOTION:
          controls.Move(event.motion.x, event.motion.y, patterns);
          advance(event.motion.x, event.motion.y, when);
          break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
          if (event.button.button == SDL_BUTTON_LEFT) {
            advance(event.button.x, event.button.y, when);
            gesture.Finish(when);
            controls.EndEdit(patterns);
          }
          break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
          controls.EndEdit(patterns);
          gesture.Finish(when);
          break;
        case SDL_EVENT_KEY_DOWN:
          if (event.key.repeat) break;
          if ((event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) && event.key.key == SDLK_RETURN &&
              controls.CaptureVideo())
            break;
          if ((event.key.mod & editModifiers) && (event.key.key == SDLK_Z || event.key.key == SDLK_Y)) {
            controls.UndoRedo(patterns, event.key.key == SDLK_Y || (event.key.mod & SDL_KMOD_SHIFT));
            break;
          }
          if ((event.key.mod & editModifiers) && (event.key.key == SDLK_O || event.key.key == SDLK_S)) {
            gesture.Finish(when);
            controls.BrowsePatch(window, event.key.key == SDLK_S);
            break;
          }
          if (controls.scripts.Trigger(event.key.scancode)) break;
          controls.BeginEdit(patterns);
          switch (event.key.key) {
            case SDLK_ESCAPE:
              return 0;
            case SDLK_1:
              controls.Select(Effect::Decay);
              break;
            case SDLK_2:
              controls.Select(Effect::Expandor);
              break;
            case SDLK_3:
              controls.Select(Effect::Line);
              break;
            case SDLK_LEFTBRACKET:
            case SDLK_RIGHTBRACKET:
              controls.StepSlot(patterns, event.key.key == SDLK_RIGHTBRACKET ? 1 : -1);
              break;
            case SDLK_M:
              controls.ToggleSymmetry();
              break;
            case SDLK_C:
              controls.cycle = !controls.cycle;
              break;
            case SDLK_B:
              controls.timing.enabled = !controls.timing.enabled;
              break;
            case SDLK_L:
              gesture.Toggle(when);
              break;
            case SDLK_T:
              gesture.Finish(when);
              controls.ToggleTiming();
              break;
            case SDLK_TAB:
              gesture.Finish(when);
              controls.ToggleUI();
              break;
            case SDLK_SPACE:
              patterns.Clear();
              gesture.Clear();
              break;
            case SDLK_F1:
              controls.help = !controls.help;
              break;
            case SDLK_F11:
              SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
              break;
          }
          controls.EndEdit(patterns);
          break;
      }
    }

    if (gesture.Recording()) {
      auto canvas = controls.Canvas();
      advance(last_pointer.x * canvas.w, last_pointer.y * canvas.h, now);
    }
    gesture.Play(now, emit);
    controls.palette.Advance(phases, controls.cycle ? now - previous : 0);
    const double elapsed = now - previous;
    previous = now;

    float pointerX, pointerY;
    SDL_GetMouseState(&pointerX, &pointerY);
    const auto view = controls.Canvas();
    bool show = controls.EditingStars() || controls.scripts.name.empty() ||
                controls.scripts.CursorVisible() || pointerX >= view.w || pointerY >= view.h;
    if (show != SDL_CursorVisible()) {
      if (show)
        SDL_ShowCursor();
      else
        SDL_HideCursor();
    }
    int width, height;
    if (!SDL_GetRenderOutputSize(renderer, &width, &height)) return 1;
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    const auto canvas = controls.Canvas();
    const float sx = float(width) / std::max(1, window_w), sy = float(height) / std::max(1, window_h);
    const int canvas_w = int(std::round(canvas.w * sx)), canvas_h = int(std::round(canvas.h * sy));
    auto& scripts = controls.scripts;
    if (!scripts.name.empty()) {
      scripts.canvas.Resize(canvas_w, canvas_h);
      float mx, my;
      auto mouse = SDL_GetMouseState(&mx, &my);
      int buttons = ((mouse & SDL_BUTTON_LMASK) ? 2 : 0) | ((mouse & SDL_BUTTON_RMASK) ? 1 : 0);
      // Operating a live editor should leave the script pointer on the canvas.
      bool editor_input = controls.EditorConsumesPointer(mx, my);
      if (!editor_input &&
          (!controls.EditingStars() || (mx >= 0 && my >= 0 && mx < canvas.w && my < canvas.h)))
        script_pointer = {std::clamp(int(mx * 320 / canvas.w), 0, 319),
                          std::clamp(int(my * 200 / canvas.h), 0, 199)};
      if (controls.EditingStars()) buttons &= ~2;
      if (editor_input) buttons = 0;
      script_clock += std::min(elapsed, 0.2);
      while (script_clock >= .02) {
        script_clock -= .02;
        scripts.Tick(controls, patterns, now - script_clock, script_pointer.x, script_pointer.y, buttons);
      }
    } else
      script_clock = 0;
    const auto shown = scripts.name.empty() ? controls.palette.Displayed(phases)
                                            : scripts.Displayed(controls.palette.colours);
    patterns.Sample(now, marks, canvas_w, canvas_h);
    if (!scripts.name.empty()) {
      scripts.canvas.BeginEffects();
      scripts.DrawEffects(canvas_w, canvas_h, controls.ActiveSymmetry());
      scripts.DrawMarks(canvas_w, canvas_h, marks, controls.ActiveSymmetry());
      scripts.canvas.Present(renderer, shown);
    } else
      DrawPatterns(renderer, canvas_w, canvas_h, marks, shown, controls.ActiveSymmetry(), controls);
    controls.CompositeVideo(canvas_w, canvas_h, now);
    SDL_SetRenderScale(renderer, sx, sy);
    if (!scripts.name.empty() && scripts.CursorVisible() && SDL_GetMouseFocus() == window &&
        !controls.EditingStars() && !controls.EditorConsumesPointer(pointerX, pointerY) &&
        pointerX >= 0 && pointerY >= 0 && pointerX < canvas.w && pointerY < canvas.h) {
      if (auto brush = scripts.ModulatedPointer(pointerX / canvas.w, pointerY / canvas.h)) {
        float x = brush->x * (canvas.w - 1), y = brush->y * (canvas.h - 1);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        const SDL_FRect backing[] = {{x - 5, y - 1, 11, 3}, {x - 1, y - 5, 3, 11}};
        SDL_RenderFillRects(renderer, backing, 2);
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        SDL_RenderLine(renderer, x - 4, y, x + 4, y);
        SDL_RenderLine(renderer, x, y - 4, x, y + 4);
      }
    }
    controls.Draw(patterns, gesture, shown, SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN);
    SDL_SetRenderScale(renderer, 1, 1);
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
    SDL_SetWindowMinimumSize(window, 760, 440);
    result = Perform(window, renderer);
  }
  if (result) SDL_Log("Trip-A-Tron renderer: %s", SDL_GetError());
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return result;
}

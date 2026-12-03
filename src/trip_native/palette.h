#pragma once
#include <SDL3/SDL.h>
#include <array>

namespace trip_native {
using PaletteColours = std::array<SDL_Color, 16>;
using PalettePhases = std::array<double, 4>;
struct PaletteRange {
  int first = 1, last = 15, speed = 6, direction = 1;
  bool running = false;
  bool operator==(const PaletteRange&) const = default;
  int Length() const { return last - first + 1; }
  double Wrap(double phase) const;
};
struct PaletteSettings {
  PaletteColours colours = {{
      {0, 0, 0, 255},
      {31, 18, 83, 255},
      {63, 30, 143, 255},
      {95, 46, 207, 255},
      {95, 92, 255, 255},
      {45, 153, 246, 255},
      {35, 202, 224, 255},
      {85, 240, 198, 255},
      {178, 255, 183, 255},
      {255, 246, 184, 255},
      {255, 201, 120, 255},
      {255, 139, 89, 255},
      {250, 80, 125, 255},
      {212, 62, 172, 255},
      {175, 93, 225, 255},
      {255, 229, 255, 255},
  }};

  std::array<PaletteRange, 4> ranges{{{1, 15, 6, 1, true}, {}, {}, {}}};
  void FillGradient(int start, int end);
  bool operator==(const PaletteSettings& other) const;
  void Advance(PalettePhases& phases, double elapsed) const;
  PaletteColours Displayed(const PalettePhases& phases) const;
};
}  // namespace trip_native
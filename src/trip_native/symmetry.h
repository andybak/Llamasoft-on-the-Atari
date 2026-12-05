#pragma once

#include <SDL3/SDL.h>
#include "pattern.h"

namespace trip_native {
constexpr int kFourWay = 0x0f;

struct SymmetryStage {
  int mask = 1;
  bool enabled = false;
  bool operator==(const SymmetryStage&) const = default;
};

// Atari orders the lower quadrants clockwise. The dock uses independent X/Y reflection bits.
constexpr int SwapSymmetryOrder(int mask) {
  return (mask & 0x33) | ((mask & 0x44) << 1) | ((mask & 0x88) >> 1);
}

inline SDL_FRect MarkRect(const Mark& mark, float width, float height, float unit) {
  return {mark.centre_x * width + (mark.dx - mark.width / 2) * unit,
          mark.centre_y * height + (mark.dy - mark.height / 2) * unit, mark.width * unit, mark.height * unit};
}

// The low two bits reflect across the canvas axes. The third exchanges the axes first.
inline SDL_FRect SymmetryCopy(SDL_FRect rect, float width, float height, int index) {
  if (index & 4) {
    const float offset = (width - height) * .5f;
    rect = {rect.y + offset, rect.x - offset, rect.h, rect.w};
  }
  if (index & 1) rect.x = width - rect.x - rect.w;
  if (index & 2) rect.y = height - rect.y - rect.h;
  return rect;
}

inline int SymmetryCopies(SDL_FRect rect, float width, float height, int mask, std::array<SDL_FRect, 8>& copies) {
  if (mask == 1) {
    copies[0] = rect;
    return 1;
  }
  int count = 0;
  for (int i = 0; i < 8; ++i)
    if (mask & (1 << i)) copies[count++] = SymmetryCopy(rect, width, height, i);
  return count;
}
}  // namespace trip_native

#pragma once

#include <SDL3/SDL.h>

namespace trip_native {
constexpr int kFourWay = 0x0f;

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
}  // namespace trip_native

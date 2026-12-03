#include "palette.h"
#include <algorithm>
#include <cmath>

namespace trip_native {
double PaletteRange::Wrap(double phase) const {
  double offset = std::fmod(phase, Length());
  if (offset < 0) offset += Length();
  return offset < Length() ? offset : 0;
}

void PaletteSettings::Advance(PalettePhases& phases, double elapsed) const {
  for (std::size_t i = 0; i < ranges.size(); ++i) {
    const auto& r = ranges[i];
    phases[i] = r.Wrap(phases[i] + (r.running ? r.direction * r.speed * elapsed : 0));
  }
}

PaletteColours PaletteSettings::Displayed(const PalettePhases& phases) const {
  auto shown = colours;
  for (std::size_t i = 0; i < ranges.size(); ++i) {
    const auto& r = ranges[i];
    const int offset = static_cast<int>(phases[i]) % r.Length();
    if (offset)
      std::rotate(shown.begin() + r.first, shown.begin() + r.first + offset, shown.begin() + r.last + 1);
  }
  return shown;
}
void PaletteSettings::FillGradient(int start, int end) {
  if (start > end) std::swap(start, end);
  const auto first_colour = colours[start], last_colour = colours[end];
  for (int slot = start + 1; slot < end; ++slot) {
    const float t = float(slot - start) / (end - start);
    auto channel = [t](Uint8 a, Uint8 b) { return Uint8(std::lround(std::lerp(float(a), float(b), t))); };
    colours[slot] = {channel(first_colour.r, last_colour.r), channel(first_colour.g, last_colour.g),
                     channel(first_colour.b, last_colour.b), 255};
  }
}
bool PaletteSettings::operator==(const PaletteSettings& other) const {
  return ranges == other.ranges &&
         std::equal(colours.begin(), colours.end(), other.colours.begin(), [](SDL_Color a, SDL_Color b) {
           return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
         });
}

}  // namespace trip_native
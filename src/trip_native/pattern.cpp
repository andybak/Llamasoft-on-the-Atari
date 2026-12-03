#include "pattern.h"

#include <algorithm>

namespace trip_native {
namespace {

constexpr int kExpandorLifetime = 10;  // velocity steps after the initial plot

}  // namespace

void Patterns::Start(Effect effect, float x, float y, double now, double smoothing_delay) {
  active_.push_back({effect, x, y, now, smoothing_delay});
}

void Patterns::Sample(double now, std::vector<Mark>& marks) {
  marks.clear();
  std::erase_if(active_, [now](const Trace& trace) {
    const int stages = trace.effect == Effect::Decay ? kDecayLevels : kExpandorLifetime + 1;
    return now >= trace.start + stages * trace.delay;
  });
  for (const Trace& trace : active_) {
    const double age = (now - trace.start) / trace.delay;
    const int stage = static_cast<int>(age);
    if (trace.effect == Effect::Decay) {
      for (const auto& point : decay) {
        if (point.level > stage) continue;
        marks.push_back({trace.x, trace.y, point.dx, point.dy, point.width, point.height,
                         (point.colour - (stage - point.level)) & 15});
      }
    } else {
      // Colour steps on the original clock. Interpolate motion between velocity steps
      // at the display rate and hold the last position for its full smoothing delay.
      const float step = std::min(static_cast<float>(age), static_cast<float>(kExpandorLifetime));
      for (const auto& point : expandor) {
        marks.push_back({trace.x, trace.y, point.dx + point.vx * step, point.dy + point.vy * step, 2, 2,
                         (point.colour - stage) & 15});
      }
    }
  }
}

}  // namespace trip_native

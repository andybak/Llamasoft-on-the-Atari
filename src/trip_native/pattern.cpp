#include "pattern.h"

#include <algorithm>
#include <iterator>

namespace trip_native {
namespace {

// New example patterns. The update rules follow the manual's Pattern Edit section.
struct DecayPoint {
  int level;
  float dx, dy, width, height;
  int colour;
};
constexpr DecayPoint kDecay[] = {
    {0, 0, 0, 2, 2, 15},
    {1, -2, 0, 2, 1, 14}, {1, 2, 0, 2, 1, 14},
    {2, 0, -3, 1, 3, 13}, {2, 0, 3, 1, 3, 13},
    {3, -4, -4, 2, 2, 12}, {3, 4, 4, 2, 2, 12},
    {4, 4, -4, 2, 2, 11}, {4, -4, 4, 2, 2, 11},
    {5, -8, 0, 3, 1, 10}, {5, 8, 0, 3, 1, 10},
};
constexpr int kDecayLevels = kDecay[std::size(kDecay) - 1].level + 1;

struct MovingPoint {
  float dx, dy, vx, vy;
  int colour;
};
constexpr MovingPoint kExpandor[] = {
    {0, -2, 0.75f, -2.5f, 15}, {2, 0, 2.5f, 0.75f, 14},
    {0, 2, -0.75f, 2.5f, 13}, {-2, 0, -2.5f, -0.75f, 12},
};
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
      for (const auto& point : kDecay) {
        if (point.level > stage) break;
        marks.push_back({trace.x, trace.y, point.dx, point.dy, point.width, point.height,
                         (point.colour - (stage - point.level)) & 15});
      }
    } else {
      // Colour steps on the original clock. Interpolate motion between velocity steps
      // at the display rate and hold the last position for its full smoothing delay.
      const float step = std::min(static_cast<float>(age), static_cast<float>(kExpandorLifetime));
      for (const auto& point : kExpandor) {
        marks.push_back({trace.x, trace.y, point.dx + point.vx * step, point.dy + point.vy * step,
                         2, 2, (point.colour - stage) & 15});
      }
    }
  }
}

}  // namespace trip_native

#include "pattern.h"

#include <algorithm>

namespace trip_native {
bool PatternDefinitions::InsertDecayLevel(int after, bool duplicate) {
  if (decay_levels >= kMaxDecayLevels || after < 0 || after >= decay_levels) return false;
  std::vector<DecayPoint> copies;
  auto insertion = decay.end();
  for (auto it = decay.begin(); it != decay.end(); ++it) {
    if (it->level > after)
      ++it->level;
    else if (duplicate && it->level == after) {
      copies.push_back(*it);
      ++copies.back().level;
      insertion = it + 1;
    }
  }
  decay.insert(insertion, copies.begin(), copies.end());
  ++decay_levels;
  return true;
}

bool PatternDefinitions::RemoveDecayLevel(int level) {
  if (decay_levels <= 1 || level < 0 || level >= decay_levels) return false;
  std::erase_if(decay, [level](const DecayPoint& p) { return p.level == level; });
  for (auto& p : decay)
    if (p.level > level) --p.level;
  --decay_levels;
  return true;
}

void Patterns::Start(Effect effect, float x, float y, double now, double smoothing_delay) {
  active_.push_back({effect, x, y, now, smoothing_delay});
}

void Patterns::Sample(double now, std::vector<Mark>& marks) {
  marks.clear();
  std::erase_if(active_, [this, now](const Trace& trace) {
    const int stages = trace.effect == Effect::Decay ? decay_levels : expandor_lifetime + 1;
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
      const float step = std::min(static_cast<float>(age), static_cast<float>(expandor_lifetime));
      for (const auto& point : expandor) {
        marks.push_back({trace.x, trace.y, point.dx + point.vx * step, point.dy + point.vy * step, 2, 2,
                         (point.colour - stage) & 15});
      }
    }
  }
}

}  // namespace trip_native

#include "pattern.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace trip_native {
namespace {
struct Rotation {
  double c, s;
  explicit Rotation(int sixteenths) {
    const double angle = sixteenths * (std::numbers::pi / 8);
    c = std::cos(angle);
    s = std::sin(angle);
    // Use exact quarter turns so points on the grid boundary stay reversible.
    if (sixteenths % 4 == 0) {
      c = std::round(c);
      s = std::round(s);
    }
  }
  bool Apply(float& x, float& y, int cx, int cy, float limit) const {
    const double dx = double(x) - cx, dy = double(y) - cy;
    const float rx = static_cast<float>(cx + c * dx - s * dy);
    const float ry = static_cast<float>(cy + s * dx + c * dy);
    if (std::abs(rx) > limit || std::abs(ry) > limit) return false;
    x = rx;
    y = ry;
    return true;
  }
};
}  // namespace

int DecayCell(float coordinate) { return static_cast<int>(std::floor(double(coordinate) + .5)); }

RotationResult DecayPattern::RotateDecay(int sixteenths, int pivot_x, int pivot_y, std::optional<int> level) {
  Rotation rotation(sixteenths);
  auto rotated = decay;
  const int span = decay_radius * 2 + 1;
  std::vector<bool> occupied(decay_levels * span * span);
  for (auto& mark : rotated) {
    if (level && mark.level != *level) continue;
    if (!rotation.Apply(mark.dx, mark.dy, pivot_x, pivot_y, decay_radius)) return RotationResult::OutsideGrid;
    const int cell =
        (mark.level * span + DecayCell(mark.dy) + decay_radius) * span + DecayCell(mark.dx) + decay_radius;
    if (occupied[cell]) return RotationResult::SharedCell;
    occupied[cell] = true;
  }
  decay.swap(rotated);
  return RotationResult::Applied;
}

bool ExpandorPattern::RotateExpandor(int sixteenths, RotationTarget target, int pivot_x, int pivot_y) {
  Rotation rotation(sixteenths);
  auto rotated = expandor;
  for (auto& point : rotated) {
    if (target != RotationTarget::Velocities &&
        !rotation.Apply(point.dx, point.dy, pivot_x, pivot_y, expandor_radius))
      return false;
    if (target != RotationTarget::Positions && !rotation.Apply(point.vx, point.vy, 0, 0, 13)) return false;
  }
  expandor.swap(rotated);
  return true;
}

bool DecayPattern::InsertDecayLevel(int after, bool duplicate) {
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

bool DecayPattern::RemoveDecayLevel(int level) {
  if (decay_levels <= 1 || level < 0 || level >= decay_levels) return false;
  std::erase_if(decay, [level](const DecayPoint& p) { return p.level == level; });
  for (auto& p : decay)
    if (p.level > level) --p.level;
  --decay_levels;
  return true;
}

void Patterns::Start(Effect effect, float x, float y, double now, double smoothing_delay, float end_x,
                     float end_y, StrokeSource source) {
  active_.push_back({effect, x, y, now, smoothing_delay, end_x, end_y, source});
}

void Patterns::Sample(double now, std::vector<Mark>& marks, float canvas_width, float canvas_height) {
  marks.clear();
  const float unit = std::min(canvas_width / 320, canvas_height / 200);
  std::erase_if(active_, [this, now](const Trace& trace) {
    const int stages = trace.effect == Effect::Decay  ? decay_levels
                       : trace.effect == Effect::Line ? 1
                                                      : expandor_lifetime + 1;
    return now >= trace.start + stages * trace.delay;
  });
  for (const Trace& trace : active_) {
    const double age = (now - trace.start) / trace.delay;
    const int stage = static_cast<int>(age);
    if (trace.effect == Effect::Decay) {
      for (const auto& point : decay) {
        if (point.level > stage) continue;
        marks.push_back({trace.x, trace.y, point.dx, point.dy, point.width, point.height,
                         (point.colour - (stage - point.level)) & 15, trace.source, trace.effect});
      }
    } else if (trace.effect == Effect::Line) {
      if (unit <= 0) continue;
      const float dx = (trace.end_x - trace.x) * canvas_width / unit,
                  dy = (trace.end_y - trace.y) * canvas_height / unit;
      // One mask slot per pixel along the longer axis, as on a raster line.
      // The native canvas retains the fractional position on the other axis.
      const int steps = int(std::ceil(std::max(std::abs(dx), std::abs(dy))));
      const int count = std::min(line.length, steps + 1);
      for (int i = 0; i < count; ++i) {
        const int colour = line.mask[i % line.mask.size()];
        if (colour < 0) continue;
        const float t = steps ? float(i) / steps : 0;
        marks.push_back({trace.x, trace.y, t * dx, t * dy, 1, 1, colour, trace.source, trace.effect});
      }
    } else {
      // Colour steps on the original clock. Interpolate motion between velocity steps
      // at the display rate and hold the last position for its full smoothing delay.
      const float step = std::min(static_cast<float>(age), static_cast<float>(expandor_lifetime));
      for (const auto& point : expandor) {
        marks.push_back({trace.x, trace.y, point.dx + point.vx * step, point.dy + point.vy * step,
                         point.width, point.height, (point.colour - stage) & 15, trace.source, trace.effect});
      }
    }
  }
}

}  // namespace trip_native

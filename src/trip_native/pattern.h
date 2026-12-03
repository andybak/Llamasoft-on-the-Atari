#pragma once

#include <array>
#include <optional>
#include <vector>

namespace trip_native {

enum class Effect { Decay, Expandor, Line };

struct LinePattern {
  bool operator==(const LinePattern&) const = default;
  // -1 leaves the canvas visible through this step of the repeating mask.
  std::array<int, 16> mask = {15, 14, 13, 12, -1, -1, 8, 8, 7, 6, -1, -1, 3, 3, 2, -1};
  static constexpr int kMaxLength = 512;
  int length = 320;
  static constexpr int kMaxTrailback = 32;
  int trailback = 0;  // Zero connects to the centre. Otherwise count back through this gesture.
};

struct DecayPoint {
  bool operator==(const DecayPoint&) const = default;
  int level;
  float dx, dy, width, height;
  int colour;
};

struct MovingPoint {
  bool operator==(const MovingPoint&) const = default;
  float dx, dy, vx, vy;
  int colour;
};

enum class RotationTarget { Positions, Velocities, Both };
enum class RotationResult { Applied, OutsideGrid, SharedCell };

// Decay's editor grid has cell boundaries at half-integer pattern coordinates.
int DecayCell(float coordinate);

// Centres are fractions of the canvas, offsets and sizes are in original pattern units.
struct Mark {
  float centre_x, centre_y;
  float dx, dy, width, height;
  int colour;
};

struct PatternDefinitions {
  bool operator==(const PatternDefinitions&) const = default;
  std::vector<DecayPoint> decay = {
      {0, 0, 0, 2, 2, 15},  {1, -2, 0, 2, 1, 14},  {1, 2, 0, 2, 1, 14}, {2, 0, -3, 1, 3, 13},
      {2, 0, 3, 1, 3, 13},  {3, -4, -4, 2, 2, 12}, {3, 4, 4, 2, 2, 12}, {4, 4, -4, 2, 2, 11},
      {4, -4, 4, 2, 2, 11}, {5, -8, 0, 3, 1, 10},  {5, 8, 0, 3, 1, 10},
  };
  static constexpr int kMaxDecayLevels = 16;
  int decay_levels = 6;
  bool InsertDecayLevel(int after, bool duplicate);
  bool RemoveDecayLevel(int level);
  RotationResult RotateDecay(int sixteenths, int pivot_x, int pivot_y, std::optional<int> level);
  static constexpr int kMaxExpandorLifetime = 32;
  int expandor_lifetime = 10;  // Velocity steps after the initial plot.
  LinePattern line;
  static constexpr int kMaxExpandorPoints = 16;
  bool RotateExpandor(int sixteenths, RotationTarget target, int pivot_x, int pivot_y);
  std::vector<MovingPoint> expandor = {
      {0, -2, 0.75f, -2.5f, 15},
      {2, 0, 2.5f, 0.75f, 14},
      {0, 2, -0.75f, 2.5f, 13},
      {-2, 0, -2.5f, -0.75f, 12},
  };
};

class Patterns : public PatternDefinitions {
 public:
  void Start(Effect effect, float x, float y, double now, double smoothing_delay, float end_x = .5f,
             float end_y = .5f);
  void Sample(double now, std::vector<Mark>& marks, float canvas_width = 320, float canvas_height = 200);
  void Clear() { active_.clear(); }

 private:
  struct Trace {
    Effect effect;
    float x, y;
    double start, delay;
    float end_x, end_y;
  };
  std::vector<Trace> active_;
};

}  // namespace trip_native

#pragma once

#include <vector>

namespace trip_native {

enum class Effect { Decay, Expandor };

// Centres are fractions of the canvas, offsets and sizes are in original pattern units.
struct Mark {
  float centre_x, centre_y;
  float dx, dy, width, height;
  int colour;
};

class Patterns {
 public:
  void Start(Effect effect, float x, float y, double now, double smoothing_delay);
  void Sample(double now, std::vector<Mark>& marks);
  void Clear() { active_.clear(); }

 private:
  struct Trace {
    Effect effect;
    float x, y;
    double start, delay;
  };
  std::vector<Trace> active_;
};

}  // namespace trip_native

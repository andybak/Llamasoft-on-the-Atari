#pragma once

#include "dot_stamp.h"
#include <array>
#include <memory>
#include <optional>
#include <type_traits>
#include <vector>

namespace trip_native {

enum class Effect { Decay, Expandor, Line };
enum class StrokeSource { Brush, Kml };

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
  float width = 2, height = 2;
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
  StrokeSource source = StrokeSource::Brush;
  Effect effect = Effect::Decay;
};

constexpr int kMaxPatternRadius = 128;

struct DecayPattern {
  int decay_radius = 9;
  bool operator==(const DecayPattern&) const = default;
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
  void ClearMarks() {
    decay.clear();
    decay_levels = 1;
  }
};

struct ExpandorPattern {
  int expandor_radius = 6;
  bool operator==(const ExpandorPattern&) const = default;
  static constexpr int kMaxExpandorLifetime = 32;
  int expandor_lifetime = 10;  // Velocity steps after the initial plot.
  static constexpr int kMaxExpandorPoints = 16;
  bool RotateExpandor(int sixteenths, RotationTarget target, int pivot_x, int pivot_y);
  std::vector<MovingPoint> expandor = {
      {0, -2, 0.75f, -2.5f, 15},
      {2, 0, 2.5f, 0.75f, 14},
      {0, 2, -0.75f, 2.5f, 13},
      {-2, 0, -2.5f, -0.75f, 12},
  };
  void ClearMarks() { expandor.clear(); }
};

struct LineDefinition {
  bool operator==(const LineDefinition&) const = default;
  LinePattern line;
  void ClearMarks() { line.mask.fill(-1); }
};

constexpr int kPatternSlots = 64;

// The editor works directly on the active definition. Inactive versions are immutable
// so undo entries can share them, including large multi-level Decay patterns.
template <class T>
struct PatternBank : T {
  int selected = 0;
  std::vector<std::shared_ptr<const T>> slots{nullptr};
  int Count() const { return static_cast<int>(slots.size()); }
  const T& At(int index) const { return index == selected ? static_cast<const T&>(*this) : *slots[index]; }
  bool operator==(const PatternBank& other) const {
    if (static_cast<const T&>(*this) != static_cast<const T&>(other) || selected != other.selected ||
        Count() != other.Count())
      return false;
    for (int i = 0; i < Count(); ++i)
      if (slots[i] != other.slots[i] && *slots[i] != *other.slots[i]) return false;
    return true;
  }
  void SelectSlot(int index) {
    if (index == selected || index < 0 || index >= Count()) return;
    slots[selected] = std::make_shared<const T>(static_cast<const T&>(*this));
    static_cast<T&>(*this) = *slots[index];
    slots[index].reset();
    selected = index;
  }
  void Append(bool duplicate) {
    if (Count() == kPatternSlots) return;
    slots[selected] = std::make_shared<const T>(static_cast<const T&>(*this));
    selected = Count();
    slots.emplace_back();
    if (!duplicate) {
      static_cast<T&>(*this) = T{};
      this->ClearMarks();
    }
  }
  void RemoveSelected() {
    if (Count() == 1) return;
    slots.erase(slots.begin() + selected);
    if (selected == Count()) --selected;
    static_cast<T&>(*this) = *slots[selected];
    slots[selected].reset();
  }
};

using DecayBank = PatternBank<DecayPattern>;
using ExpandorBank = PatternBank<ExpandorPattern>;
using LineBank = PatternBank<LineDefinition>;
struct PatternDefinitions : DecayBank, ExpandorBank, LineBank {
  bool operator==(const PatternDefinitions&) const = default;
  template <class Bank, class Self>
  using BankReference = std::conditional_t<std::is_const_v<Self>, const Bank&, Bank&>;
  template <class Self, class Action>
  static decltype(auto) Visit(Self& self, Effect mode, Action action) {
    if (mode == Effect::Decay) return action(static_cast<BankReference<DecayBank, Self>>(self));
    if (mode == Effect::Expandor) return action(static_cast<BankReference<ExpandorBank, Self>>(self));
    return action(static_cast<BankReference<LineBank, Self>>(self));
  }
};

class Patterns : public PatternDefinitions {
 public:
  void Start(Effect effect, float x, float y, double now, double smoothing_delay, float end_x = .5f,
             float end_y = .5f, StrokeSource source = StrokeSource::Brush);
  void Sample(double now, std::vector<Mark>& marks, float canvas_width = 320, float canvas_height = 200);
  void Clear() { active_.clear(); }

 private:
  struct Trace {
    Effect effect;
    float x, y;
    double start, delay;
    float end_x, end_y;
    StrokeSource source;
  };
  std::vector<Trace> active_;
};

}  // namespace trip_native

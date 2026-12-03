#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

namespace trip_native {

struct StrokeTiming {
  static constexpr int kMaxTicks = 50;
  int on_ticks = 1, off_ticks = 1;
  bool enabled = false;
  bool operator==(const StrokeTiming&) const = default;

  bool Emits(std::size_t tick) const {
    if (!enabled || off_ticks == 0) return true;
    return tick % (on_ticks + off_ticks) < static_cast<std::size_t>(on_ticks);
  }
};

// Store the source gesture before symmetry or the pattern transform. Replaying it
// through the current instrument preserves its timing across edits.
class Gesture {
 public:
  static constexpr double tick = 1.0 / 50;
  struct Sample {
    float x, y;
    double time;
  };

  void Begin(double now) {
    samples_.clear();
    start_ = now;
    recording_ = true;
  }
  std::size_t Record(float x, float y, double now) {
    samples_.push_back({x, y, now - start_});
    return samples_.size() - 1;
  }
  const Sample& At(std::size_t index) const { return samples_[index]; }
  void Finish(double now) {
    if (!recording_) return;
    recording_ = false;
    length_ = std::max(tick, std::max(now - start_, samples_.back().time + tick));
    Restart(now);
  }
  void Toggle(double now) {
    if (samples_.empty()) return;
    looping_ = !looping_;
    Restart(now);
  }
  void Clear() { *this = Gesture{}; }
  bool Recording() const { return recording_; }
  bool Looping() const { return looping_; }
  bool Empty() const { return samples_.empty(); }
  std::optional<std::size_t> CurrentSample() const {
    if (Empty() || (!recording_ && !looping_)) return std::nullopt;
    return recording_ || next_ == 0 ? samples_.size() - 1 : next_ - 1;
  }

  template <class Emit>
  void Play(double now, Emit emit) {
    if (!looping_ || recording_ || samples_.empty()) return;
    // Skip missed cycles after a suspend or a window drag.
    if (now - cycle_ >= length_ + 0.25) {
      cycle_ += std::floor((now - cycle_) / length_) * length_;
      next_ = 0;
    }
    while (cycle_ + samples_[next_].time <= now) {
      emit(next_, cycle_ + samples_[next_].time);
      ++next_;
      if (next_ == samples_.size()) Restart(cycle_ + length_);
    }
  }

 private:
  void Restart(double now) {
    cycle_ = now;
    next_ = 0;
  }
  std::vector<Sample> samples_;
  std::size_t next_ = 0;
  double start_ = 0, cycle_ = 0, length_ = tick;
  bool recording_ = false, looping_ = false;
};
}  // namespace trip_native

#pragma once
#include "kml_canvas.h"
#include "kml_media.h"
#include "kml_midi.h"
#include <optional>
#include <cstdint>
#include "pattern.h"
#include "symmetry.h"
#include <deque>
#include <filesystem>
#include <future>
#include <stop_token>

namespace trip_native {
class Controls;
struct ScopeOscillator {
  int wave = -1, phase = 0, speed = 0, amplitude = 0;
  int sampled = 0;
  int phase_offset = 0; // Fixed degrees, independent of the moving readhead.
  bool shared_clock = false; // Original KML oscillators retain independent readheads.
  bool colour_across_scan = true; // Original colour advances at each of the 32 points.
  int speed_fraction = 0, subphase = 0; // Hundredths, exact at integer KML rates.
  double precise_sampled = 0;
  bool Fractional() const { return speed_fraction != 0 || subphase != 0; }
  int SpeedHundredths() const { return speed * 100 + speed_fraction; }
  void SetSpeedHundredths(int value) { speed = value / 100; speed_fraction = value % 100; }
  void SetPositionHundredths(int64_t value) {
    const int position = int((value % 25600 + 25600) % 25600);
    phase = position / 100;
    subphase = position % 100;
  }
  void Advance(int steps = 1) {
    SetPositionHundredths(int64_t(phase) * 100 + subphase + int64_t(SpeedHundredths()) * steps);
  }
  void SyncClock(unsigned tick, int steps = 1) {
    SetPositionHundredths(int64_t(tick) * SpeedHundredths() * steps);
  }
  int SampleIndex() const { return (phase + (phase_offset * 256 + 180) / 360) & 255; }
};
enum class ScopeField { Enabled, Laser, XWave, YWave, XSweep, YSweep, XPhase, YPhase, Trail, Colour, XAmplitude, YAmplitude, XCentre, YCentre, Count };
// Indices of the original KML star registers in KmlMachine::system.
enum class StarParam {
  VelocityX = 3,
  VelocityY,
  VelocityZ,
  Spin,
  Trail = 9,
  FirstColour,
  LastColour,
  OriginX = 14,
  OriginY,
  Interval = 18,
  Width = 22,
  Height
};
enum class PreviewKind { Scene, Brush, Palette, Strobe, Control };
enum class StarSpread { Random, Sweep, Orbit };
struct StarEmitter {
  SDL_Point center{160, 100};
  int width = 0, height = 0;
  bool follow_mouse = false;
  StarSpread spread = StarSpread::Random;
  SDL_Rect Bounds() const;
};
struct StarSpin {
  static constexpr int max_speed = 9000;
  int degrees_per_second = 0;
  bool reverse = false;
};
struct KmlBinding {
  SDL_Scancode scan;
  int program, channel;
  std::string label;
  std::string title;
  PreviewKind kind = PreviewKind::Scene;
  int symmetry = 0;
};
struct KmlThumbnail {
  static constexpr int width = 104, height = 65;
  std::vector<SDL_Color> pixels;
};
class KmlPlayer final : public KmlHost {
 public:
  KmlMachine machine;
  KmlCanvas canvas;
  std::filesystem::path directory;
  std::vector<KmlBinding> bindings;
  std::string name;
  void Edit(SDL_Window* owner, const KmlBinding* binding = nullptr);
  std::future<KmlThumbnail> Preview(const KmlBinding& binding, std::stop_token stop = {}) const;
  unsigned BankRevision() const { return bank_revision_; }
  static std::vector<KmlBinding> Keyboard();
  static int KeySlot(SDL_Scancode scan);
  bool LoadFile(const std::filesystem::path& path);
  bool LoadExample(int index);
  bool OpenScope(SymmetryStage live = {});
  bool UsingScopeSymmetry() const { return scope_symmetry_in_use_; }
  SymmetryStage PlotSymmetry(bool post) const;
  void SetPlotSymmetry(bool post, SymmetryStage stage);
  bool OpenWaveforms();
  bool LoadWaveFile(const std::filesystem::path& path);
  bool SaveWaveFile(const std::filesystem::path& path) const;
  bool OpenStarfield();
  static constexpr int max_star_trail = 127;
  int StarValue(StarParam param) const;
  void SetStarValue(StarParam param, int value);
  bool StarEdited(StarParam param) const {
    return star_edits_[int(param)].has_value() || (param == StarParam::Spin && live_spin_.has_value());
  }
  bool StarEmitting() const { return emission_edit_.value_or(starfield_); }
  void SetStarEmission(bool on) { emission_edit_ = on; }
  void ClearStars() { stars_.clear(); }
  StarEmitter Emitter() const;
  bool EmitterEdited() const { return emitter_.has_value(); }
  bool EmitterFollowsMouse() const { return emitter_ && emitter_->follow_mouse; }
  void SetEmitter(StarEmitter emitter);
  StarSpin Spin() const;
  void SetSpin(StarSpin spin);
  bool HasStarEdits() const;
  void FollowStarfield();
  static constexpr std::array<ScopeField, 10> scope_parameters{
      ScopeField::XSweep, ScopeField::YSweep, ScopeField::XPhase, ScopeField::YPhase,
      ScopeField::XAmplitude, ScopeField::YAmplitude, ScopeField::XCentre, ScopeField::YCentre,
      ScopeField::Trail, ScopeField::Colour};
  ScopeOscillator ScopeModulation(int trace, int parameter) const;
  void SetScopeModulation(int trace, int parameter, ScopeOscillator oscillator);
  void UseScopeModulationWave(int trace, int parameter, int wave = 0);
  void FollowScopeParameter(int trace, int parameter);
  int ScopeValue(int trace, ScopeField field) const;
  double ScopePreciseValue(int trace, ScopeField field) const;
  bool ScopeEdited(int trace, ScopeField field) const;
  void SetScopeValue(int trace, ScopeField field, int value);
  void FollowScope(int trace);
  const std::array<int8_t, 256>& ScopeWave(int wave) const { return waves_[(wave - 1) & 7]; }
  void SetWaveSample(int wave, int index, int value);
  enum class Shape { Sine, Triangle, Rising, Falling, Square, Pulse, Rectified, Harmonic };
  void SetWaveShape(int wave, Shape shape);
  struct WaveClock {
    static constexpr int max_multiplier = 32;
    static constexpr int max_phase = 359;
    int mode = 0, period = 1, count = 1, start = 0, end = 255, index = 0, direction = 1, value = 0;
    int multiplier = 1, phase = 0;
    bool gated = false;
    int SampleIndex() const { return (index + (phase * 256 + 180) / 360) & 255; }
  };
  const WaveClock& Clock(int wave) const { return clocks_[(wave - 1) & 7]; }
  void SetClockMode(int wave, int mode);
  void SetClockPeriod(int wave, int period);
  void SetClockMultiplier(int wave, int multiplier);
  void SetClockPhase(int wave, int degrees);
  void SetClockRange(int wave, int start, int end);
  void TriggerClock(int wave);
  struct Route {
    int base = 0, constant = 0, wave = 0, logic = 0, scale = 0;
    bool muted = false;
    int SignedScale() const { return scale ? scale : 256; }  // An Atari scale word of zero means unity.
  };
  Route& OscRoute(int destination) { return routes_.at(destination); }
  const Route& OscRoute(int destination) const { return routes_.at(destination); }
  int RouteOutput(int destination) const { return routed_.at(destination); }
  static constexpr const char* examples[]{"KMLDEMO", "DEMO1", "DEMO2", "FOR1024K"};
  bool Trigger(SDL_Scancode scan);
  void Trigger(const KmlBinding& binding);
  void Stop();
  void Unload();
  void Tick(Controls& ui, Patterns& patterns, double time, int x, int y, int buttons);
  void DrawEffects(int w, int h, int star_symmetry);
  bool CursorVisible() const { return cursors_[0][0] && cursors_[0][1]; }
  std::optional<SDL_FPoint> ModulatedPointer(float x, float y) const;
  void Stroke(Patterns& patterns, Effect effect, float x, float y, double time, double delay);
  void DrawMarks(int width, int height, const std::vector<Mark>& marks, int brush_symmetry);
  PaletteColours Displayed(const PaletteColours& palette) const;
  int Command(KmlOp op, KmlArgs& args, int channel) override;

 private:
  void ApplyEditor(KmlBank bank, int program, int input, int output, bool play);
  bool LoadEmptyBank(const KmlBank& bank = {});
  enum class BankOrigin { File, Macro, New };
  bool Load(std::span<const uint8_t> bytes, std::string title, const std::filesystem::path& dir,
            KmlMedia media, BankOrigin origin = BankOrigin::File, std::span<const uint8_t> macro = {});
  bool LoadMacro(const std::filesystem::path& dir, std::span<const uint8_t> bytes);
  int last_program_ = 0;
  unsigned bank_revision_ = 0;
  bool preview_ = false, boot_ = false;
  std::vector<uint8_t> macro_records_;
  void RefreshBindings();
  static void Describe(KmlBinding& binding, const KmlBank& bank, uint32_t signature);
  void Plot(int x, int y, int colour);
  void StartPattern(Patterns& patterns, Effect effect, float x, float y, double time, double delay,
                    StrokeSource source);
  template <class Coordinate, class Draw>
  void Transform(Coordinate x, Coordinate y, Draw draw) const;
  void Oscillators(int x, int y);
  int EvaluateRoute(int destination, int x, int y) const;
  std::array<WaveClock, 8> clocks_{};
  bool pending_demo_clock_defaults_ = false;
  std::array<Route, 16> routes_{};
  using WaveImage = std::array<uint8_t, 2400>;
  WaveImage wave_image_{};
  void ReadWaves(std::span<const uint8_t> image);
  std::array<int, 16> routed_{};
  std::deque<SDL_Point> pointer_trail_;
  SDL_Point secondary_point_{160, 100};
  struct ColourWave {
    int rate = 0, wave = -1, index = 0;
  };
  struct Cycle {
    int first = 0, last = 0, speed = 0, count = 1;
    std::array<ColourWave, 3> rgb{};
  };
  std::array<std::array<Cycle, 4>, 200> cycles_{};
  using Osc = ScopeOscillator;
  int SampleOsc(const Osc& oscillator) const;
  double SampleOscPrecise(const Osc& oscillator, bool circular = false) const;
  double SampleWavePrecise(int wave, double phase) const;
  struct Trace {
    int on = 0, laser = 0, xwave = 1, ywave = 1;
    unsigned modulation_tick = 0; // Pauses with this trace, wraps after a full cycle at speed 0.01.
    std::array<Osc, 10> osc{};
    std::array<std::optional<Osc>, 10> modulation_edits{};
    std::array<std::optional<int>, int(ScopeField::Count)> edits{};
    struct Point {
      SDL_FPoint position;
      int colour;
      bool smooth = false;
    };
    std::deque<std::array<Point, 32>> frames;
  };
  struct Star {
    int x, y, z;
    double angle;
    int width, height, colour, low, high, rate, trailLength, age = 0;
    bool bounce = false, expired = false;
    std::deque<SDL_Point> trail;
    std::optional<SDL_Point> screen_origin;
    SDL_Point screen_offset{};
  };
  void AddStar();
  SDL_Point NextEmission();
  void Effects();
  Controls* ui_ = nullptr;
  Patterns* patterns_ = nullptr;
  double now_ = 0;
  std::array<Trace, 2> traces_{};
  std::deque<Star> stars_;
  std::array<std::optional<int>, int(StarParam::Height) + 1> star_edits_{};
  std::optional<bool> emission_edit_;
  std::optional<StarEmitter> emitter_;
  std::optional<StarSpin> live_spin_;
  unsigned emission_step_ = 0;
  std::mt19937 random_{std::random_device{}()};
  bool macro_pending_ = false;
  bool starfield_ = false, locked_ = false;
  unsigned ticks_ = 0;
  std::array<std::array<int8_t, 256>, 8> waves_{};
  std::array<PaletteColours, 200> palettes_{};
  std::array<PaletteColours, 9> colour_channels_{};
  std::array<bool, 9> channel_on_{};
  bool seed_scope_symmetry_ = false, scope_symmetry_in_use_ = false;
  bool pending_scope_start_ = false;
  int current_palette_ = 0, sym_[2]{1, 1}, fx_ = 0, cube_ = 7;
  int cursors_[2][3]{{1, 1, 0}, {0, 0, 0}};

  int global_ = 0, map_ = 0;
  std::array<std::map<int, SDL_Point>, 16> maps_;
  std::array<int, 8> force_{};
  std::array<bool, 256> allocated_{};
  KmlMedia media_;
  KmlMidi midi_;
  std::optional<PatternDefinitions> imported_patterns_;
  bool media_pending_ = false, sequence_running_ = false;
  uint32_t sequence_time_ = 0;
  size_t sequence_event_ = 0;
  std::filesystem::path asset_dir_;
};
}  // namespace trip_native

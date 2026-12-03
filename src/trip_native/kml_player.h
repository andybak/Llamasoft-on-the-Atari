#pragma once
#include "kml_canvas.h"
#include "kml_media.h"
#include "kml_midi.h"
#include <optional>
#include "pattern.h"
#include <deque>
#include <filesystem>

namespace trip_native {
class Controls;
struct KmlBinding {
  SDL_Scancode scan;
  int program, channel;
  std::string label;
};
class KmlPlayer final : public KmlHost {
 public:
  KmlMachine machine;
  KmlCanvas canvas;
  std::filesystem::path directory;
  std::vector<KmlBinding> bindings;
  std::string name;
  void Edit(SDL_Window* owner);
  static std::vector<KmlBinding> Keyboard();
  static int KeySlot(SDL_Scancode scan);
  bool LoadFile(const std::filesystem::path& path);
  bool LoadExample(int index);
  static constexpr const char* examples[]{"KMLDEMO", "DEMO1", "DEMO2", "FOR1024K"};
  bool Trigger(SDL_Scancode scan);
  void Trigger(const KmlBinding& binding);
  void Stop();
  void Unload();
  void Tick(Controls& ui, Patterns& patterns, double time, int x, int y, int buttons);
  void DrawEffects(SDL_Renderer* renderer, int w, int h, const PaletteColours& palette);
  bool CursorEnabled() const { return name.empty() || cursors_[0][0]; }
  int Command(KmlOp op, KmlArgs& args, int channel) override;

 private:
  bool Load(std::span<const uint8_t> bytes, std::string title, const std::filesystem::path& dir,
            KmlMedia media);
  bool LoadMacro(const std::filesystem::path& dir, std::span<const uint8_t> bytes);
  int last_program_ = 0;
  void RefreshBindings();
  void Plot(int x, int y, int colour);
  struct Osc {
    int wave = -1, phase = 0, speed = 0, amplitude = 0;
  };
  struct Trace {
    int on = 0, laser = 0, xwave = 1, ywave = 1, x = 0, y = 0;
    std::array<Osc, 10> osc{};
    std::deque<SDL_Point> points;
    int colour = 15;
  };
  struct Star {
    int x, y, z, age;
    std::deque<SDL_Point> trail;
  };
  void AddStar();
  void Effects();
  Controls* ui_ = nullptr;
  Patterns* patterns_ = nullptr;
  double now_ = 0;
  std::array<Trace, 2> traces_{};
  std::deque<Star> stars_;
  std::mt19937 random_{std::random_device{}()};
  bool macro_pending_ = false;
  bool starfield_ = false, locked_ = false;
  unsigned ticks_ = 0;
  std::array<std::array<int8_t, 256>, 8> waves_{};
  std::array<PaletteColours, 200> palettes_{};
  std::array<PaletteColours, 9> colour_channels_{};
  std::array<bool, 9> channel_on_{};
  int current_palette_ = 0, sym_[2]{1, 1}, fx_ = 0, cube_ = 7;
  int cursors_[2][3]{{1, 1, 0}, {0, 0, 0}};
  int secondary_[3]{};
  int global_ = 0, map_ = 0;
  std::array<std::map<int, SDL_Point>, 16> maps_;
  std::array<int, 8> force_{};
  KmlMedia media_;
  KmlMidi midi_;
  std::optional<PatternDefinitions> imported_patterns_;
  bool media_pending_ = false, sequence_running_ = false;
  uint32_t sequence_time_ = 0;
  size_t sequence_event_ = 0;
  std::filesystem::path asset_dir_;
};
}  // namespace trip_native

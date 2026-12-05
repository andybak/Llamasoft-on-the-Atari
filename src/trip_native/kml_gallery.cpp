#include "controls.h"
#include "atari_patterns.h"
#include <algorithm>
#include <cmath>

namespace trip_native {
using enum KmlOp;
using enum PreviewKind;

namespace {
constexpr uint32_t kmlDemo = 0x7ec33cbc, demo1 = 0x7b74a475, demo2 = 0x682cdff2, for1024k = 0xef948512;
struct GalleryTitle {
  uint32_t bank;
  int program;  // One-based number shown in the KML editor.
  const char* title;
};
constexpr GalleryTitle scenes[]{
    {kmlDemo, 1, "Spinning line fan"},
    {kmlDemo, 3, "Colour blocks"},
    {kmlDemo, 4, "Mouse rectangles"},
    {kmlDemo, 5, "Pulsing ellipses"},
    {kmlDemo, 7, "Scattered points"},
    {kmlDemo, 10, "Mirrored projection"},
    {kmlDemo, 11, "Orbiting triangles"},
    {kmlDemo, 12, "Sine-wave dots"},
    {kmlDemo, 13, "Pointer pinwheel"},
    {kmlDemo, 14, "Eight-way projection"},
    {kmlDemo, 16, "Pointer line weave"},
    {kmlDemo, 18, "Random curve fans"},
    {kmlDemo, 20, "Projected curves"},
    {kmlDemo, 21, "Spinning outlines"},
    {kmlDemo, 22, "Geometry medley"},
    {for1024k, 22, "Orbiting line frames"},
    {for1024k, 23, "Spinning line weave"},
    {for1024k, 26, "Triangle animation"},
    {for1024k, 27, "Sine-wave triangles"},
    {for1024k, 28, "Mirrored point cloud"},
    {for1024k, 29, "Waveform montage"},
    {for1024k, 31, "Projected orbits"},
    {for1024k, 32, "Sliced video frames"},
    {demo2, 1, "Streaming stars"},
    {demo2, 2, "Sine-wave star trail"},
    {demo2, 3, "Sine-wave star emitter"},
    {demo2, 4, "Orbiting star emitter"},
    {demo2, 5, "Rippling star cloud"},
    {demo2, 7, "Orbiting star trail"},
    {demo2, 8, "Scattered star bursts"},
    {demo2, 26, "Cross-swept laser"},
    {demo2, 27, "Paired scope sweeps"},
    {demo2, 30, "Fast horizontal laser"},
    {demo2, 31, "Rising star arcs"},
    {demo2, 32, "Wave-table star stream"},
    {demo2, 37, "Circular scope trace"},
    {demo2, 38, "Double-speed laser"},
    {demo2, 39, "Mixed-wave laser"},
    {demo2, 41, "Pointer star stream"},
    {demo2, 42, "Reversing star trail"},
    {demo2, 44, "Cross-wave laser"},
    {demo2, 46, "Radial star spray"},
    {demo2, 47, "Scattered orbital stars"},
    {demo2, 48, "Random star cascade"},
    {demo2, 49, "Wave-table star spiral"},
    {demo2, 50, "Rippling star rings"},
    {demo2, 51, "Rotating star fountain"},
    {demo2, 52, "Modulated laser trace"},
};
}  // namespace

void KmlPlayer::Describe(KmlBinding& binding, const KmlBank& bank, uint32_t signature) {
  const auto& code = bank.programs[binding.program];
  auto find = [&](KmlOp op) {
    return std::find_if(code.begin(), code.end(), [op](const auto& i) { return i.op == op; });
  };
  auto has = [&](KmlOp op) { return find(op) != code.end(); };
  const int n = binding.program + 1;
  auto set = [&](PreviewKind kind, std::string title) {
    binding.kind = kind;
    binding.title = std::move(title);
  };
  // Names for the original repertoire. KML stores no titles. Match the compiled
  // programs independently of filenames, key assignments and unused disk padding.
  for (const auto& scene : scenes)
    if (signature == scene.bank && n == scene.program) return set(Scene, scene.title);
  if (signature == demo1 || signature == demo2) {
    bool first = signature == demo1;
    if ((first && n >= 14 && n <= 21 && has(SYM)) ||
        (!first && !code.empty() && ((n >= 9 && n <= 15) || n == 35))) {
      int mask = (first ? find(SYM)->args[1] : code[0].args[0]) & 255;
      binding.symmetry = mask;
      switch (mask) {
        case 1:
          return set(Brush, "Single image");
        case 3:
          return set(Brush, "Left/right symmetry");
        case 5:
          return set(Brush, "Top/bottom symmetry");
        case 9:
          return set(Brush, "Half-turn symmetry");
        case 15:
          return set(Brush, "Four-way symmetry");
        case 255:
          return set(Brush, "Eight-way symmetry");
        case 85:
          return set(Brush, "Diagonal reflections");
        default:
          return set(Brush, "Crossed reflections");
      }
    }
    if (first && n >= 23 && n <= 28) {
      constexpr const char* toggles[]{"Primary symmetry", "Coordinate map", "Cube projection",
                                      "Shear effect",     "Resize windows", "Secondary symmetry"};
      return set(Brush, toggles[n - 23]);
    }
    if (first && n == 29) return set(Brush, "Secondary symmetry only");
    if ((first && n == 30) || (!first && n == 36)) return set(Control, "Select second symmetry");
    if (first && n >= 55 && n <= 62) {
      constexpr const char* colours[]{"Amber", "Violet", "Yellow-green", "Azure",
                                      "Red",   "Green",  "Blue",         "White"};
      return set(Strobe, std::string(colours[n - 55]) + " pulse");
    }
    if (first && n == 66) return set(Strobe, "Yellow pulse");
    if (first && n >= 63 && n <= 69) {
      constexpr const char* pulses[]{"Red / green crossfade", "White blink",        "Violet / blue pulse", "",
                                     "Red / yellow flash",    "Blue / green flash", "White to blue pulse"};
      return set(Strobe, pulses[n - 63]);
    }
    if (!first && n >= 62 && n <= 65) {
      constexpr const char* pulses[]{"Magenta fade", "Green fade", "Blue fade", "White fade"};
      return set(Strobe, pulses[n - 62]);
    }
    if (!first && n == 6) return set(Control, "Reset starfield");
    if (!first && n == 40) return set(Control, "Stop stars and scopes");
    if (!first && n == 34) return set(Scene, "Custom-wave laser");
    if (!first && n == 45) return set(Scene, "Twin scope traces");
  }
  if (has(MACRO_LOAD)) return set(Control, "Load next bank");
  if (has(KILLALL) && has(CLS)) return set(Control, "Stop and clear");
  if (code.size() == 1 && has(CLS)) return set(Control, "Clear screen");
  if (has(STARFIELD)) return set(Scene, "Starfield " + std::to_string(n));
  if (auto scope = find(SCOPE); scope != code.end()) {
    if (code.size() == 1)
      return set(Control, scope->args[0] == 0 ? "Switch off scope 1" : "Switch off scope 2");
    return set(Scene, std::string(has(LASER) && find(LASER)->args[1] == 1 ? "Laser trace " : "Scope trace ") +
                          std::to_string(n));
  }
  if (auto type = find(ATYPE); type != code.end() && type->args[0] < 3) {
    constexpr const char* types[]{"Decay", "Line", "Expandor"};
    std::string label = types[type->args[0]];
    if (std::count_if(code.begin(), code.end(), [](auto& i) { return i.op == ATYPE; }) > 1)
      return set(Brush, "Mixed pattern cycle " + std::to_string(n));
    if (code.size() == 2 && code[1].op == SET && code[1].args[1] == 0x8015)
      return set(Brush, label + " brush " + std::to_string(code[1].args[0]));
    return set(Brush, label + (has(LOOP) ? " cycle " : " brush ") + std::to_string(n));
  }
  if (code.size() == 1 && has(CURSOR)) return set(Brush, "Enable second cursor");
  if (has(CURSOR) && has(CLS)) return set(Control, "Clear second cursor");
  if (auto pal = find(PALETTE); pal != code.end() && (code.size() == 1 || has(RND))) {
    return set(Palette, has(RND) ? "Random palette" : "Palette " + std::to_string(pal->args[0]));
  }
  if (has(STROBE)) return set(Strobe, "Colour pulse " + std::to_string(n));
  if (has(DISPLAY_FRAME)) return set(Scene, "Video sequence " + std::to_string(n));
  if (has(PATTERN)) return set(Scene, "Pattern drawing " + std::to_string(n));
  for (auto [op, title] : {std::pair{ELLIPSE, "Ellipses"},
                           {TRIANGLE, "Triangles"},
                           {ALINE, "Line drawing"},
                           {BOX, "Rectangles"},
                           {BLOCK, "Colour blocks"},
                           {PLOT, "Point drawing"}})
    if (has(op)) return set(Scene, std::string(title) + " " + std::to_string(n));
  set(Scene, "Program " + std::to_string(n));
}

std::future<KmlThumbnail> KmlPlayer::Preview(const KmlBinding& binding, std::stop_token stop) const {
  std::vector<uint8_t> bytes;
  std::string error;
  machine.bank.Encode(bytes, error);
  return std::async(std::launch::async, [bytes = std::move(bytes), macro = macro_records_, dir = asset_dir_,
                                         startup = directory, boot = boot_, binding, stop] {
    KmlThumbnail result;
    // The worker owns all playback state. Only CPU pixels cross to the SDL renderer.
    auto ui = std::make_unique<Controls>(nullptr);
    auto& player = ui->scripts;
    player.preview_ = true;
    KmlMedia media;
    if (!macro.empty() && !media.ReadMacro(dir, macro, player.machine.error)) return result;
    if (!player.Load(bytes, "Preview", dir, std::move(media))) return result;
    Patterns patterns;
    if (!player.imported_patterns_ && binding.kind == Brush) LoadStartupPatterns(startup, patterns);
    constexpr int w = KmlThumbnail::width, h = KmlThumbnail::height;
    player.canvas.Resize(w, h);
    if (boot) player.machine.Start(126);
    player.Tick(*ui, patterns, 0, 160, 100, 0);
    player.Trigger(binding);
    std::vector<Mark> marks;
    std::vector<SDL_Color> pixels(w * h), strobe, exposure;
    const auto& code = player.machine.bank.programs[binding.program];
    bool scope = std::any_of(code.begin(), code.end(), [](auto& i) { return i.op == SCOPE; });
    if (scope) exposure.resize(w * h, {0, 0, 0, 255});
    int best = -1;
    for (int t = 1; t <= 156; ++t) {
      if (stop.stop_requested()) return KmlThumbnail{};
      const double time = t * .02;
      const int x = 160 + int(92 * std::sin(time * 2.5)), y = 100 + int(55 * std::sin(time * 4));
      const bool down = t % 70 < 52;
      player.Tick(*ui, patterns, time, x, y, down ? 2 : 0);
      auto palette = player.Displayed(ui->palette.colours);
      if (binding.kind == Strobe) {
        strobe.push_back(palette[0]);
        continue;
      }
      if (binding.kind == Palette) {
        result.pixels.resize(w * h);
        for (int py = 0; py < h; ++py)
          for (int px = 0; px < w; ++px) result.pixels[py * w + px] = palette[8 * (2 * py / h) + 8 * px / w];
        break;
      }
      if (binding.kind == Brush && down && t % 3 == 0)
        player.Stroke(patterns, ui->effect, x / 319.f, y / 199.f, time, ui->delay_ticks * .02);
      patterns.Sample(time, marks, w, h);
      player.canvas.BeginEffects();
      player.DrawEffects(w, h, 1);
      player.DrawMarks(w, h, marks, 1);
      if (!scope && t % 12 != 0) continue;
      player.canvas.WritePixels(pixels.data(), w * sizeof(SDL_Color), palette);
      if (scope) {
        // Accumulate the short-lived trace so its motion reads at thumbnail size.
        for (size_t i = 0; i < pixels.size(); ++i) {
          auto p = pixels[i];
          if (p.r || p.g || p.b) exposure[i] = p;
        }
        continue;
      }
      int detail = 0;
      for (int i = 1; i < w * h; ++i) {
        auto a = pixels[i - 1], b = pixels[i];
        detail += std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
      }
      if (detail > best) {
        best = detail;
        result.pixels = pixels;
      }
    }
    if (scope) result.pixels = std::move(exposure);
    if (!strobe.empty()) {
      result.pixels.resize(w * h);
      for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) result.pixels[y * w + x] = strobe[x * strobe.size() / w];
    }
    return result;
  });
}
}  // namespace trip_native

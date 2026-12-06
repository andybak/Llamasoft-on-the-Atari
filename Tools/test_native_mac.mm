#import <AppKit/AppKit.h>
#include <CoreMIDI/CoreMIDI.h>
#include "../src/trip_native/kml_player.h"
#include "../src/trip_native/controls.h"
#include "../src/trip_native/atari_patterns.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>

using namespace trip_native;
namespace {
void Check(bool ok, const char* description) {
  if (!ok) {
    std::fprintf(stderr, "Failed: %s\n", description);
    std::exit(1);
  }
}
void CheckEditor(SDL_Window* owner) {
  auto player = std::make_unique<KmlPlayer>();
  KmlBinding key{SDL_SCANCODE_A, 17, 0, "A"};
  // Drive the real AppKit modal loop, including a failed compile and a change of binding.
  auto edit = [&](bool cancel) {
    NSTimer* timer = [NSTimer
        timerWithTimeInterval:0.1
                      repeats:NO
                        block:^(NSTimer*) {
                          NSWindow* window = NSApp.modalWindow;
                          NSTextView* text = nil;
                          NSButton* done = nil;
                          NSPopUpButton *programs = nil, *assign = nil, *channel = nil;
                          for (NSView* view in window.contentView.subviews) {
                            if ([view isKindOfClass:NSScrollView.class])
                              text = (NSTextView*)((NSScrollView*)view).documentView;
                            if ([view isKindOfClass:NSPopUpButton.class]) {
                              NSPopUpButton* popup = (NSPopUpButton*)view;
                              if (popup.numberOfItems == 128) programs = popup;
                              if (popup.numberOfItems == 129) assign = popup;
                              if (popup.action == @selector(assignKey:) && popup.numberOfItems == 9)
                                channel = popup;
                            } else if ([view isKindOfClass:NSButton.class]) {
                              NSButton* button = (NSButton*)view;
                              if ([button.title isEqualToString:cancel ? @"Cancel" : @"Apply and run"])
                                done = button;
                            }
                          }
                          Check(text && done && programs && assign && channel, "editor controls");
                          Check(programs.indexOfSelectedItem == 17, "selected binding program");
                          if (!cancel) {
                            text.string = @"BOGUS";
                            [programs selectItemAtIndex:18];
                            [programs sendAction:programs.action to:programs.target];
                            Check(
                                programs.indexOfSelectedItem == 17 && [text.string isEqualToString:@"BOGUS"],
                                "invalid source retained");
                            [assign selectItemAtIndex:18];
                            [channel selectItemAtIndex:4];
                            [channel sendAction:channel.action to:channel.target];
                          }
                          text.string = cancel ? @"SET 4, GA" : @"SET 73, GA";
                          [done performClick:nil];
                        }];
    [[NSRunLoop currentRunLoop] addTimer:timer forMode:NSModalPanelRunLoopMode];
    player->Edit(owner, cancel ? nullptr : &key);
  };
  edit(false);
  auto slot = KmlPlayer::KeySlot(key.scan);
  Check(player->machine.Active(0) && player->machine.bank.keys[slot] == 17 &&
            player->machine.bank.channels[slot] == 3,
        "apply and run with binding");
  auto saved = player->machine.bank.Source(17);
  Check(saved.find("73") != std::string::npos, "edited source");
  edit(true);
  Check(player->machine.bank.Source(17) == saved && player->machine.Active(0), "cancel keeps running bank");
}

void CheckWaveRouting() {
  Controls ui(nullptr);
  Patterns patterns;
  Gesture gesture;
  ui.Resize(960, 600);
  auto click = [&](float x, float y) {
    Check(ui.Press(x, y, patterns, gesture, 0, nullptr), "routing panel click");
    ui.EndEdit(patterns);
  };
  auto wave = [&](int slot) { click(693 + (slot - 1) * 33, 94); };
  auto destination = [&](int i) { click(650 + (i % 2) * 158, 158 + (i / 2) * 31); };
  auto choose = [&] { click(765, 125); };
  auto& player = ui.scripts;
  click(595, 560);  // Tools
  click(815, 199);  // Oscillator FX
  constexpr int sample_indices[] = {0, 32, 64, 192};
  constexpr int expected_samples[8][4] = {
      {0, 89, 127, -127}, {-127, -63, 0, 0}, {-128, -96, -64, 64}, {127, 95, 63, -65},
      {127, 127, 127, -127}, {127, 127, -127, -127}, {-127, 52, 127, 127}, {0, 89, 54, -54}};
  for (int i = 1; i <= 8; ++i) {
    const auto& c = player.Clock(i);
    const auto& samples = player.ScopeWave(i);
    Check(c.mode == 0 && !c.gated && c.multiplier == 10 && c.period == 1 && c.phase == 0 &&
              c.start == 0 && c.end == 255, "fresh wave clock defaults");
    for (int j = 0; j < 4; ++j)
      Check(samples[sample_indices[j]] == expected_samples[i - 1][j], "fresh slots contain the varied waveform set");
  }
  for (int i = 0; i < 16; ++i)
    Check(!player.OscRoute(i).base && player.OscRoute(i).scale == 26 && !player.OscRoute(i).muted,
          "fresh destinations start at ten percent");
  wave(1);
  choose();
  destination(0);  // KML cursor X
  auto& x = player.OscRoute(0);
  auto swing = [&] {
    int low = 0, high = 0;
    for (int t = 0; t < 256; ++t) {
      player.Tick(ui, patterns, t * .02, 160, 100, 0);
      int delta = player.machine.system[0] - 160;
      low = std::min(low, delta);
      high = std::max(high, delta);
      auto point = player.ModulatedPointer(.502f, .501f);
      Check(point && std::abs(point->x - (.502f + delta / 320.f)) < .000001f && point->y == .501f,
            "mouse-relative brush displacement");
    }
    return std::pair{low, high};
  };
  Check(swing() == std::pair{-13, 12}, "default sine modulates the mouse at ten percent");
  x.scale = 0;
  Check(swing() == std::pair{-127, 127}, "original Atari zero scale plays at full amplitude");
  click(743, 285);  // Left edge, 0%
  Check(x.muted && x.base == 1 && swing() == std::pair{0, 0}, "minimum holds the mouse across the cycle");
  auto bank = std::filesystem::temp_directory_path() / NSUUID.UUID.UUIDString.UTF8String;
  player.SetClockMultiplier(2, 4);
  Check(player.SaveWaveFile(bank), "save muted route");
  x.muted = false;
  Check(player.LoadWaveFile(bank) && x.muted && x.base == 1 && player.Clock(2).multiplier == 4 &&
            swing() == std::pair{0, 0}, "zero amplitude and clock multiplier survive reload");
  click(900, 285);  // One + step, 1%
  Check(!x.muted && swing() == std::pair{-1, 1}, "first amplitude step moves one Atari pixel each way");
  click(632 + 111 + 142 * .125f, 285);  // 25%, Atari scale 64
  click(890, 353);  // Reverse
  Check(x.scale == -64, "reversing polarity keeps the amplitude");
  click(890, 353);
  wave(2);
  choose();
  destination(0);  // Occupied by Wave 1. The picker stays open.
  destination(1);  // KML cursor Y
  auto& y = player.OscRoute(1);
  Check(x.wave == 0 && x.base == 1 && x.scale == 64 && y.wave == 1 && y.base == 2,
        "independent cursor destinations");
  player.SetWaveShape(2, KmlPlayer::Shape::Sine); // Isolate clock phase from the slot's triangle default.
  click(770, 59);  // Clock, still on Wave 2
  click(632 + 111 + 142 * 7.f / 31, 247);
  Check(player.Clock(1).multiplier == 10 && player.Clock(2).multiplier == 8, "clock edits stay on selected wave");
  click(632 + 111 + 142 * 90.f / 359, 275);  // Phase (deg), quarter cycle on Wave 2
  Check(player.Clock(1).phase == 0 && player.Clock(2).phase == 90 && player.Clock(2).value == 127,
        "quarter-cycle edit takes effect on the selected sine");
  player.Tick(ui, patterns, 0, 160, 100, 0);
  Check(player.Clock(2).SampleIndex() == 72 && player.machine.system[1] == 112, "phase drives the Y cursor");
  player.SetClockPhase(8, 270);
  x.muted = true;
  Check(player.SaveWaveFile(bank) && player.LoadWaveFile(bank) && x.muted && x.scale == 64 &&
            player.Clock(2).phase == 90 && player.Clock(2).value == 127 && player.Clock(2).multiplier == 8 &&
            player.Clock(8).phase == 270 && player.Clock(8).value == player.ScopeWave(8)[192],
        "saved phases, clocks and routes");
  std::filesystem::remove(bank);
  x.muted = false;
  click(877, 59);  // FX routing
  wave(1);
  click(913, 124);  // Add route
  destination(8);   // Drawing X offset
  Check(player.OscRoute(8).wave == 0 && player.OscRoute(8).base == 4 && x.base == 1, "one wave drives two routes");
  wave(2);
  wave(1);
  choose();
  destination(9);  // Move the last selected route to Drawing Y offset
  Check(!player.OscRoute(8).base && player.OscRoute(9).wave == 0 && player.OscRoute(9).base == 4 &&
            x.base == 1 && y.wave == 1 && y.base == 2, "moving a route preserves other assignments");
  choose();
  destination(0);    // Edit the other existing route on Wave 1
  click(698, 158);   // Off
  wave(2);
  choose();
  destination(0);
  Check(x.wave == 1 && x.base == 2 && !y.base && player.OscRoute(9).base == 4,
        "released destination can be reassigned");
}

void CheckOscillatorSymmetry() {
  Controls ui(nullptr);
  Patterns patterns;
  Gesture gesture;
  ui.Resize(960, 600);
  ui.effect = Effect::Decay;
  patterns.decay = {{0, 0, 0, 4, 2, 15}};
  auto& player = ui.scripts;
  auto click = [&](float x, float y) {
    Check(ui.Press(x, y, patterns, gesture, 0, nullptr), "oscillator and symmetry controls");
    ui.EndEdit(patterns);
  };
  std::vector<Mark> marks;
  auto render = [&] {
    patterns.Sample(0, marks);
    player.canvas.BeginEffects();
    player.DrawMarks(320, 200, marks, ui.ActiveSymmetry());
  };
  auto lit = [&](int x, int y) { return player.canvas.Peek(x, y) == 15; };
  patterns.Start(ui.effect, .25f, .2f, 0, 1);
  click(595, 560);  // Tools
  click(815, 199);  // Oscillator FX
  player.canvas.Resize(320, 200);
  render();
  Check(lit(80, 40) && lit(240, 40) && lit(80, 160) && lit(240, 160),
        "opening Oscillator FX keeps existing four-way strokes");

  click(765, 125);  // Destination
  click(650, 158);  // KML cursor X
  player.SetClockPhase(1, 90);
  patterns.Clear();
  player.Stroke(patterns, ui.effect, .25f, .2f, 0, 1);
  render();
  Check(!lit(80, 40) && lit(92, 40) && lit(228, 40) && lit(92, 160) && lit(228, 160),
        "all four copies follow the modulated stroke");
  click(310, 575);  // Bypass the dock symmetry on the live stroke
  render();
  Check(lit(92, 40) && !lit(228, 40) && !lit(92, 160) && !lit(228, 160),
        "bypassing symmetry keeps oscillator displacement");
  click(310, 575);
  ui.symmetry_mask = 1 << 4;
  render();
  Check(!lit(92, 40) && lit(100, 30) && lit(100, 33) && !lit(101, 32),
        "a custom diagonal copy exchanges the mark dimensions");
  ui.symmetry_mask = 0;
  render();
  Check(!lit(92, 40) && !lit(100, 32), "empty symmetry mask draws no brush copies");

  ui.symmetry_mask = kFourWay;
  player.Tick(ui, patterns, 0, 80, 40, 0);
  KmlArgs enable{1}, sym{0, 3}, position{30, 70};
  player.Command(KmlOp::FXENABLE, enable, 0);
  player.Command(KmlOp::SYM, sym, 0);
  player.Command(KmlOp::PATTERN, position, 0);
  render();
  Check(lit(30, 70) && lit(289, 70) && !lit(30, 130) && !lit(289, 130),
        "a script-emitted pattern keeps its own symmetry alongside the live brush");
}

void CheckDemoClockDefaults() {
  Controls ui(nullptr);
  auto& player = ui.scripts;
  auto dir = std::filesystem::temp_directory_path() / NSUUID.UUID.UUIDString.UTF8String;
  std::filesystem::create_directory(dir);
  std::vector<uint8_t> kml;
  std::string error;
  Check(KmlBank{}.Encode(kml, error) && WriteBankFile(dir / "scene.kml", kml), "create script fixture");
  Check(player.OpenWaveforms(), "open wave bank");
  for (int i = 1; i <= 8; ++i) {
    player.SetClockMultiplier(i, 1);
    player.SetClockMode(i, 2);
  }
  player.OscRoute(1) = {2, 0, 1};
  player.SetWaveSample(2, 0, 42);
  Check(player.SaveWaveFile(dir / "demo.wav") && player.LoadFile(dir / "scene.kml"), "load demo wave defaults");
  Check(player.ScopeWave(2)[0] == 42, "imported waveform samples take priority over fresh defaults");
  Check(player.Clock(1).gated && player.OpenWaveforms() && player.Clock(1).mode == 0 &&
            !player.Clock(1).gated && player.Clock(2).gated, "live editor loops only unused demo clocks");
  player.OscRoute(0) = {1, 0, 0};
  Patterns patterns;
  for (int i = 0; i < 300; ++i) player.Tick(ui, patterns, i * .02, 160, 100, 0);
  Check(player.Clock(1).index == 44 && player.machine.system[0] > 160, "new route loops without a trigger");
  player.SetClockMode(1, 2);
  Check(player.OpenWaveforms() && player.Clock(1).gated, "manual one-shot survives reopening the editor");
  Check(player.LoadWaveFile(dir / "demo.wav") && player.OpenWaveforms() && player.Clock(1).gated,
        "explicit wave banks keep their saved modes");
  std::filesystem::remove_all(dir);
}

void CheckWaveMultiplier() {
  Controls ui(nullptr);
  auto& player = ui.scripts;
  Patterns patterns;
  Check(player.OpenWaveforms(), "open wave clocks");
  for (int mode : {0, 1, 2}) {
    player.SetClockMode(1, mode);
    player.SetClockPeriod(1, 3);
    player.SetClockRange(1, 10, 14);
    player.SetClockMultiplier(1, 8);
    player.SetClockPhase(1, 270);
    if (mode == 2) Check(player.Clock(1).gated && player.Clock(1).value == 0, "phase edit keeps one-shot gated");
    player.TriggerClock(1);
    Check(player.Clock(1).value == player.ScopeWave(1)[202], "trigger applies phase at the range start");
    for (int tick = 1; tick <= 8; ++tick) {
      player.Tick(ui, patterns, tick * .02, 160, 100, 0);
      const auto& c = player.Clock(1);
      int steps = tick * 8 / 3;
      bool finished = mode == 2 && steps >= 5;
      int index = mode == 1 ? 14 - std::abs(4 - steps % 8) : 10 + steps % 5;
      Check(c.index == (finished ? 10 : index) && c.gated == finished, "multiplied wave phase and gate");
      Check(c.value == (finished ? 0 : player.ScopeWave(1)[index + 192]), "phase-shifted wave output");
    }
  }
  Check(player.Clock(2).multiplier == 10 && player.Clock(2).phase == 0, "independent wave clocks");
}

void CheckCanvasPresentation(SDL_Window* window) {
  auto renderer = SDL_CreateRenderer(window, nullptr);
  Check(renderer != nullptr, SDL_GetError());
  {
    auto target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, 128, 128);
    Check(target != nullptr && SDL_SetRenderTarget(renderer, target), "GPU dot target");
    KmlCanvas canvas;
    canvas.Resize(128, 128);
    PaletteColours palette{};
    palette[1] = {240, 20, 40, 255};
    palette[2] = {20, 40, 240, 255};
    palette[3] = {20, 240, 20, 255};
    canvas.EffectDot({16, 16, 80, 80}, 1, DotShape::SoftCircle, 1, 70);
    canvas.EffectDot({50, 50, 60, 60}, 2, DotShape::SoftCircle);
    canvas.EffectRect(65, 65, 10, 10, 3);
    canvas.EffectLine(15, 25, 35, 25, 3);
    std::array<SDL_Color, 128 * 128> reference;
    auto compare = [&] {
      canvas.WritePixels(reference.data(), 128 * sizeof(SDL_Color), palette);
      canvas.Present(renderer, palette);
      auto capture = SDL_RenderReadPixels(renderer, nullptr);
      Check(capture != nullptr, "GPU dot capture");
      auto rgba = SDL_ConvertSurface(capture, SDL_PIXELFORMAT_RGBA32);
      Check(rgba != nullptr, "GPU dot capture format");
      for (SDL_Point point : {SDL_Point{0, 0}, {20, 25}, {56, 56}, {32, 56}, {64, 60}, {70, 70}, {100, 80}}) {
        auto row = reinterpret_cast<SDL_Color*>(static_cast<Uint8*>(rgba->pixels) + point.y * rgba->pitch);
        const auto expected = reference[point.y * 128 + point.x], actual = row[point.x];
        Check(std::abs(int(expected.r) - actual.r) <= 5 && std::abs(int(expected.g) - actual.g) <= 5 &&
                  std::abs(int(expected.b) - actual.b) <= 5,
              "GPU soft dots preserve CPU overlap, opacity and draw order");
      }
      SDL_DestroySurface(rgba);
      SDL_DestroySurface(capture);
    };
    compare();
    palette[1] = {40, 240, 20, 255};
    compare();
    canvas.BeginEffects();
    canvas.EffectRect(65, 65, 10, 10, 3);
    compare();
    // Commands on an undisplayed page must not leak into the displayed page.
    canvas.Select(0);
    canvas.EffectDot({0, 0, 40, 40}, 2, DotShape::SoftCircle);
    compare();
    SDL_Rect clip{4, 4, 120, 120}, restored;
    SDL_SetRenderClipRect(renderer, &clip);
    canvas.Present(renderer, palette);
    SDL_GetRenderClipRect(renderer, &restored);
    Check(restored.x == clip.x && restored.y == clip.y && restored.w == clip.w && restored.h == clip.h,
          "effect rendering restores the caller's clip rectangle");
    SDL_SetRenderClipRect(renderer, nullptr);
    SDL_SetRenderTarget(renderer, nullptr);
    SDL_DestroyTexture(target);
  }
  SDL_DestroyRenderer(renderer);
}

void CheckDotShapes() {
  KmlCanvas canvas;
  canvas.Resize(20, 20);
  PaletteColours palette{};
  palette[0] = {10, 20, 30, 255};
  palette[1] = {210, 40, 50, 255};
  palette[2] = {20, 200, 240, 255};
  std::array<SDL_Color, 400> pixels;
  auto render = [&] { canvas.WritePixels(pixels.data(), 20 * sizeof(SDL_Color), palette); };
  canvas.EffectDot({4, 4, 12, 12}, 1, DotShape::Square);
  render();
  Check(pixels[4 * 20 + 4].r == 210, "square stamp includes its corners");
  canvas.BeginEffects();
  canvas.EffectDot({4, 4, 12, 12}, 1, DotShape::Circle);
  render();
  Check(pixels[4 * 20 + 4].r == 10 && pixels[9 * 20 + 9].r == 210,
        "circle stamp excludes corners and fills its centre");
  canvas.BeginEffects();
  canvas.EffectDot({4, 4, 12, 12}, 1, DotShape::SoftCircle);
  render();
  Check(pixels[9 * 20 + 9].r > pixels[9 * 20 + 5].r && pixels[9 * 20 + 5].r > 10 &&
            pixels[4 * 20 + 4].r == 10,
        "soft circle fades in opacity toward its edge");
  const auto faded_edge = pixels[9 * 20 + 5].r;
  canvas.BeginEffects();
  canvas.EffectDot({4, 4, 12, 12}, 1, DotShape::SoftCircle, 1, 0);
  render();
  Check(pixels[9 * 20 + 5].r > faded_edge, "softness zero restores a hard circular edge");
  canvas.BeginEffects();
  canvas.EffectDot({4, 4, 12, 12}, 1, DotShape::SoftCircle, 1, 100);
  render();
  auto red = pixels[9 * 20 + 9].r;
  canvas.EffectDot({4, 4, 12, 12}, 2, DotShape::SoftCircle);
  render();
  Check(pixels[9 * 20 + 9].r < red && pixels[9 * 20 + 9].b > 200,
        "overlapping soft stamps blend their selected colours");
  palette[2] = {200, 200, 20, 255};
  render();
  Check(pixels[9 * 20 + 9].b < 50, "soft dots follow live palette changes");
  canvas.EffectRect(9, 9, 1, 1, 1);
  render();
  Check(pixels[9 * 20 + 9].r == 210 && pixels[9 * 20 + 9].b == 50,
        "opaque drawing replaces earlier soft coverage");
  canvas.BeginEffects();
  render();
  Check(pixels[9 * 20 + 9].r == 10, "clearing effects removes soft coverage");

  Controls ui(nullptr), loaded(nullptr);
  ui.Resize(960, 600);
  Gesture gesture;
  Patterns ui_patterns;
  auto click = [&](float x, float y) {
    Check(ui.Press(x, y, ui_patterns, gesture, 0, nullptr), "dot shape panel control");
    ui.EndEdit(ui_patterns);
  };
  click(595, 560); // Tools
  click(815, 110); // Starfield
  click(890, 99);  // Colour & trail
  click(880, 420); // Starfield dot settings
  click(880, 105); // Soft circle
  click(800, 149); // Size scale
  click(745, 190); // Hard edge
  Check(ui.dot_shapes[5] == DotShape::SoftCircle && ui.dot_shapes[3] == DotShape::Square,
        "GUI changes the chosen tool independently");
  Check(ui.dot_sizes[5] > 1 && ui.dot_softness[5] < 5 && ui.dot_sizes[3] == 1,
        "size and softness controls remain independent between tools");
  click(595, 560); // Tools
  click(815, 66);  // Sillyscope
  ui.scripts.SetScopeValue(0, ScopeField::Laser, 1);
  click(900, 65);  // Switch to Dots
  click(880, 405); // Trace 1 dot settings
  click(880, 105); // Soft circle for trace 1
  click(900, 149); // Increase dot size
  Check(ui.dot_shapes[3] == DotShape::SoftCircle && ui.dot_shapes[4] == DotShape::Square,
        "Sillyscope shape choice belongs to its selected trace");
  Patterns patterns, restored;
  PalettePhases phases{}, restored_phases{};
  ui.dot_shapes = {DotShape::Circle, DotShape::SoftCircle, DotShape::Square,
                   DotShape::SoftCircle, DotShape::Circle, DotShape::SoftCircle};
  auto path = std::filesystem::temp_directory_path() /
              ("trip-dot-shapes-" + std::to_string(SDL_GetPerformanceCounter()) + ".tripatch");
  Check(SavePatch(path, ui, patterns, phases), "save independent dot shapes");
  Check(LoadPatch(path, loaded, restored, restored_phases) && loaded.dot_shapes == ui.dot_shapes &&
            loaded.dot_sizes == ui.dot_sizes && loaded.dot_softness == ui.dot_softness,
        "patch restores independent shapes, sizes and softness");
  std::ifstream file(path);
  std::string contents((std::istreambuf_iterator<char>(file)), {});
  file.close();
  contents.replace(0, std::string("Trip-A-Tron 12").size(), "Trip-A-Tron 11");
  for (int i = 0; i < 2; ++i) contents.resize(contents.find_last_of('\n', contents.size() - 2) + 1);
  { std::ofstream old(path); old << contents; }
  Check(LoadPatch(path, loaded, restored, restored_phases) && loaded.dot_shapes == ui.dot_shapes &&
            loaded.dot_sizes == std::array<int, 6>{1, 1, 1, 1, 1, 1} &&
            loaded.dot_softness == std::array<int, 6>{100, 100, 100, 100, 100, 100},
        "shape-only patches retain default size and softness");
  contents.replace(0, std::string("Trip-A-Tron 11").size(), "Trip-A-Tron 10");
  contents.resize(contents.find_last_of('\n', contents.size() - 2) + 1);
  { std::ofstream old(path); old << contents; }
  Check(LoadPatch(path, loaded, restored, restored_phases) &&
            loaded.dot_shapes == std::array<DotShape, 6>{}, "old patches retain square stamps");
  std::filesystem::remove(path);
}

void CheckScopeScan() {
  using enum KmlOp;
  Controls ui(nullptr);
  Patterns patterns;
  auto& player = ui.scripts;
  Check(player.OpenScope({false, 1}), "open scan fixture");
  player.canvas.Resize(320, 200);
  auto command = [&](KmlOp op, KmlArgs args) { player.Command(op, args, 0); };
  command(SYM, {0, 1});
  command(FXENABLE, {0});
  command(LASER, {1, 0});
  command(XWAVE, {1, 1});
  command(YWAVE, {1, 1});
  command(XSWEEP, {1, -1, 8});
  command(YSWEEP, {1, -1, 0});
  command(XPHASE, {1, -1, 0});
  command(YPHASE, {1, -1, 0});
  command(XAMPLITUDE, {1, -1, 128});
  command(YAMPLITUDE, {1, -1, 0});
  command(XCENTRE, {1, -1, 0});
  command(YCENTRE, {1, -1, 0});
  command(SCTRAIL, {1, -1, 0});
  command(COLOUR, {1, -1, 15});
  for (int i = 0; i < 256; ++i) player.SetWaveSample(1, i, i - 128);
  auto tick = [&] {
    player.Tick(ui, patterns, 0, 160, 100, 0);
    player.canvas.BeginEffects();
    player.DrawEffects(320, 200, 1);
  };
  auto lit = [&](int x, int y) { return player.canvas.Peek(x, y) == 15; };
  tick();
  for (int x = 0; x < 320; ++x)
    Check(lit(x, 100) == (x >= 32 && x <= 280 && (x - 32) % 8 == 0),
          "one frame scans all 32 waveform points");
  tick();
  Check(lit(32, 100) && !lit(40, 101), "constant phase does not drift between frames");
  command(LASER, {1, 1});
  command(SCTRAIL, {1, -1, 2});
  command(YCENTRE, {1, -1, 10});
  tick();
  Check(lit(100, 100) && lit(100, 110) && !lit(100, 105),
        "trail retains complete scans without connecting separate frames");
  command(YCENTRE, {1, -1, 20});
  tick();
  Check(!lit(100, 100) && lit(100, 110) && lit(100, 120), "trail erases the oldest scan");
  command(SCTRAIL, {1, -1, 0});
  command(XSWEEP, {1, -1, 0});
  command(XPHASE, {1, -1, 192}); // Base wave is constant 64 throughout the scan.
  for (int i = 0; i < 256; ++i) player.SetWaveSample(2, i, std::min(127, i * 4 - 64));
  command(XAMPLITUDE, {1, 2, 0, 1, 128});
  tick();
  Check(lit(128, 120) && lit(190, 120), "amplitude modulation advances across a single scan");
  tick();
  Check(!lit(128, 120) && lit(130, 120), "amplitude scan starts one sample later each frame");
  command(XAMPLITUDE, {1, -1, 0});
  command(COLOUR, {1, 2, 0, 1, 8});
  tick();
  Check(player.canvas.Peek(160, 120) == 11, "colour oscillator advances once per scan point");
  command(LASER, {1, 0});
  command(COLOUR, {1, -1, 15});
  command(YCENTRE, {1, -1, 0});
  tick();
  player.canvas.Resize(960, 600);
  player.canvas.BeginEffects();
  player.DrawEffects(960, 600, 1);
  Check(player.canvas.Peek(160, 100) == 15 && player.canvas.Peek(159, 100) == 0 &&
            player.canvas.Peek(161, 100) == 0 && player.canvas.Peek(160, 101) == 0,
        "scope dots cover their original ST pixel on a larger canvas");
  ui.dot_sizes[3] = 5;
  player.canvas.BeginEffects();
  player.DrawEffects(960, 600, 1);
  Check(player.canvas.Peek(158, 100) == 15 && player.canvas.Peek(162, 100) == 15 &&
            player.canvas.Peek(163, 100) == 0, "scope dot size grows around its original centre");
}

void CheckScopeDefaults() {
  Controls ui(nullptr);
  Patterns patterns;
  auto& player = ui.scripts;
  Check(player.OpenScope(), "open fresh scope defaults");
  auto phase = player.ScopeModulation(0, 2);
  Check(player.ScopeValue(0, ScopeField::Enabled) && player.ScopeValue(0, ScopeField::Laser) &&
            phase.wave == 1 && phase.speed == 1 && phase.amplitude == 128,
        "fresh scope draws an animated sine-modulated trace");
  player.Tick(ui, patterns, 0, 160, 100, 0);
  player.Tick(ui, patterns, .02, 160, 100, 0);
  Check(player.ScopeValue(0, ScopeField::XPhase) != 0, "fresh scope phase moves without additional clicks");
  const auto colour = player.ScopeModulation(0, 9);
  Check(colour.wave == 1 && colour.speed == 8 && colour.amplitude == 7,
        "fresh scope scans visible palette slots across each trace");
  player.canvas.Resize(320, 200);
  player.canvas.BeginEffects();
  player.DrawEffects(320, 200, 1);
  std::array<bool, 16> used{};
  for (int y = 0; y < 200; ++y)
    for (int x = 0; x < 320; ++x) used[player.canvas.Peek(x, y)] = true;
  Check(std::count(used.begin() + 1, used.begin() + 15, true) >= 8 && !used[15],
        "fresh scope renders several colours immediately");
  player.SetScopeModulation(0, 2, {-1, 166});
  player.SetScopeValue(0, ScopeField::Enabled, 0);
  Check(player.OpenScope() && player.ScopeModulation(0, 2).wave < 1 &&
            player.ScopeModulation(0, 2).phase == 166 && !player.ScopeValue(0, ScopeField::Enabled),
        "reopening respects a manually chosen constant and off state");
  player.Unload();
  Check(player.OpenWaveforms() && !player.ScopeValue(0, ScopeField::Enabled), "wave editing does not start scope output");
  Check(player.OpenScope() && player.ScopeValue(0, ScopeField::Enabled) &&
            player.ScopeModulation(0, 2).wave == 1, "scope starts animated after visiting another fresh tool");
  player.Unload();
  Check(player.OpenWaveforms(), "create fresh command fixture");
  KmlArgs off{0, 0};
  player.Command(KmlOp::SCOPE, off, 0);
  Check(player.OpenScope() && !player.ScopeValue(0, ScopeField::Enabled), "KML's explicit scope state takes priority");
  const auto path = std::filesystem::temp_directory_path() /
                    ("trip-scope-defaults-" + std::to_string(SDL_GetPerformanceCounter()) + ".kml");
  std::vector<uint8_t> bank;
  std::string error;
  Check(KmlBank{}.Encode(bank, error) && WriteBankFile(path, bank) && player.LoadFile(path), "load imported scope fixture");
  Check(player.OpenScope() && player.ScopeModulation(0, 2).wave < 1 &&
            !player.ScopeValue(0, ScopeField::Enabled) && player.ScopeModulation(0, 9).wave < 1 &&
            player.ScopeValue(0, ScopeField::Colour) == 15, "imported KML avoids fresh-instrument defaults");
  std::filesystem::remove(path);
}

void CheckScopeModulation() {
  Controls ui(nullptr);
  Patterns patterns;
  Gesture gesture;
  ui.Resize(960, 600);
  auto& player = ui.scripts;
  auto click = [&](float x, float y) {
    Check(ui.Press(x, y, patterns, gesture, 0, nullptr), "scope parameter controls");
    ui.EndEdit(patterns);
  };
  click(595, 560); // Tools
  click(815, 66);  // Sillyscope
  click(880, 100); // Modulation
  click(650, 190); // Wave 1 for X phase, initially constant.
  Check(player.ScopeModulation(0, 2).wave == 1 && player.ScopeValue(0, ScopeField::Enabled),
        "choosing a modulation wave enables the selected trace");
  Check(player.ScopeModulation(1, 2).wave < 1, "trace modulation is independent");
  player.SetScopeValue(0, ScopeField::Colour, 15);
  player.canvas.Resize(320, 200);
  player.SetScopeValue(0, ScopeField::Trail, 0);
  auto frame = [&] {
    player.Tick(ui, patterns, 0, 160, 100, 0);
    player.canvas.BeginEffects();
    player.DrawEffects(320, 200, 1);
    std::vector<SDL_Color> pixels(320 * 200);
    PaletteColours palette{};
    palette[15] = {255, 255, 255, 255};
    player.canvas.WritePixels(pixels.data(), 320 * sizeof(SDL_Color), palette);
    return pixels;
  };
  const auto first = frame();
  frame();
  const auto moved = frame();
  Check(player.ScopeValue(0, ScopeField::XPhase) != 0 &&
            std::memcmp(first.data(), moved.data(), first.size() * sizeof(SDL_Color)) != 0,
        "live phase modulation animates complete traces across frames");
  KmlArgs native_phase{1, -1, 77};
  player.Command(KmlOp::XPHASE, native_phase, 0);
  frame();
  Check(player.ScopeModulation(0, 2).wave == 1, "KML writes preserve the live modulation override");
  click(795, 100); // Geometry
  click(800, 140); // X amplitude
  Check(player.ScopeEdited(0, ScopeField::XAmplitude), "geometry exposes live amplitude editing");
  player.SetScopeValue(0, ScopeField::XAmplitude, 0);
  const auto collapsed = frame();
  for (int y = 0; y < 200; ++y)
    for (int x = 0; x < 320; ++x)
      if (collapsed[y * 320 + x].r) Check(x == 159 || x == 160, "live amplitude controls the trace and its mirrored copy");
  player.FollowScope(0);
  Check(player.ScopeModulation(0, 2).wave < 1 && player.ScopeValue(0, ScopeField::XPhase) == 77 &&
            !player.ScopeEdited(0, ScopeField::XAmplitude), "Follow KML releases modulation and geometry edits");
  player.SetScopeModulation(0, 2, {1, 0, 2, 128});
  player.SetScopeValue(0, ScopeField::Enabled, 0);
  const auto phase = player.ScopeModulation(0, 2).phase;
  frame();
  Check(player.ScopeModulation(0, 2).phase == phase, "disabled traces pause their own modulation");
  player.SetScopeValue(0, ScopeField::Enabled, 1);
  ScopeOscillator offset{1, 0, 1, 128};
  offset.phase_offset = 90;
  player.SetScopeModulation(0, 2, offset);
  Check(player.ScopeModulation(0, 2).sampled == player.ScopeWave(1)[64],
        "quarter-cycle modulator offset samples the correct wave position");
  for (int tick = 0; tick < 20; ++tick) frame();
  Check(player.ScopeModulation(0, 2).phase_offset == 90 && player.ScopeModulation(0, 2).phase != 0,
        "phase offset stays fixed while the oscillator advances");
  const auto running = player.ScopeModulation(0, 2);
  player.SetScopeValue(0, ScopeField::XPhase, 23);
  Check(player.ScopeModulation(0, 2).wave < 1, "fixed value masks waveform modulation");
  player.UseScopeModulationWave(0, 2, 3);
  const auto restored = player.ScopeModulation(0, 2);
  Check(restored.wave == 3 && restored.phase_offset == 90 && restored.speed == running.speed &&
            restored.amplitude == running.amplitude && restored.phase == running.phase,
        "switching waveform restores amount speed offset and playhead");
  player.UseScopeModulationWave(0, 3, 2);
  player.FollowScopeParameter(0, 3);
  Check(!player.ScopeEdited(0, ScopeField::YPhase) && player.ScopeModulation(0, 2).wave == 3,
        "reset target preserves other target assignments");
  click(880, 100); // Modulation
  click(800, 144); // Parameter overview
  click(840, 214); // Y phase
  click(685, 198); // Wave 2
  Check(player.ScopeModulation(0, 3).wave == 2 && player.ScopeModulation(0, 2).wave == 3,
        "parameter overview assigns different source waves independently");
  click(680, 246); // Fixed value
  click(790, 246); // Waveform
  Check(player.ScopeModulation(0, 3).wave == 2, "GUI restores a target's waveform after fixed value");
  click(900, 246); // Reset target
  Check(!player.ScopeEdited(0, ScopeField::YPhase) && player.ScopeModulation(0, 2).wave == 3,
        "GUI resets only the selected target");
  player.SetScopeValue(0, ScopeField::Colour, 15);
  player.SetScopeValue(0, ScopeField::XSweep, 0);
  player.SetScopeValue(0, ScopeField::YSweep, 0);
  player.SetScopeValue(0, ScopeField::XAmplitude, 80);
  player.SetScopeValue(0, ScopeField::YAmplitude, 80);
  player.SetScopeValue(0, ScopeField::XCentre, 0);
  player.SetScopeValue(0, ScopeField::YCentre, 0);
  player.SetScopeValue(0, ScopeField::XWave, 1);
  player.SetScopeValue(0, ScopeField::YWave, 1);
  player.FollowScopeParameter(0, 2);
  player.UseScopeModulationWave(0, 2, 3);
  auto x_clock = player.ScopeModulation(0, 2);
  x_clock.speed = 1;
  x_clock.amplitude = 128;
  x_clock.phase_offset = 0;
  player.SetScopeModulation(0, 2, x_clock);
  for (int tick = 0; tick < 17; ++tick) frame();
  player.UseScopeModulationWave(0, 3, 3);
  auto y_clock = player.ScopeModulation(0, 3);
  y_clock.speed = 1;
  y_clock.amplitude = 128;
  y_clock.phase_offset = 90;
  player.SetScopeModulation(0, 3, y_clock);
  Check(x_clock.shared_clock && y_clock.shared_clock, "GUI-created modulation defaults to a shared trace clock");
  int quadrants = 0;
  for (int tick = 0; tick < 256; ++tick) {
    frame();
    const int xp = player.ScopeValue(0, ScopeField::XPhase);
    const int yp = player.ScopeValue(0, ScopeField::YPhase);
    Check(((yp - xp) & 255) == 64, "staggered oscillator setup keeps exact quadrature for a full revolution");
    const int x = (player.ScopeWave(1)[xp] * 80) >> 7;
    const int y = (player.ScopeWave(1)[yp] * 80) >> 7;
    Check(std::abs(x * x + y * y - 80 * 80) < 400, "beam follows a circular path within integer raster precision");
    Check(player.canvas.Peek(160 + x, 100 + y) == 15, "circle beam is actually rendered at its calculated position");
    quadrants |= 1 << ((x >= 0 ? 1 : 0) | (y >= 0 ? 2 : 0));
  }
  Check(quadrants == 15, "circle beam visits all four quadrants");
  player.SetScopeValue(0, ScopeField::Enabled, 0);
  const int paused_phase = player.ScopeModulation(0, 2).phase;
  for (int tick = 0; tick < 5; ++tick) frame();
  Check(player.ScopeModulation(0, 2).phase == paused_phase, "shared clock pauses with its trace");
  player.SetScopeValue(0, ScopeField::Enabled, 1);
  frame();
  Check(((player.ScopeValue(0, ScopeField::YPhase) - player.ScopeValue(0, ScopeField::XPhase)) & 255) == 64,
        "resuming a trace preserves its shared phase relationship");
  click(850, 282); // Independent for Y phase
  Check(!player.ScopeModulation(0, 3).shared_clock && player.ScopeModulation(0, 2).shared_clock,
        "GUI can release one target from the shared clock");
  click(680, 282); // Shared clock
  Check(player.ScopeModulation(0, 3).shared_clock, "GUI can relink a target to the shared clock");
  player.UseScopeModulationWave(0, 9, 1);
  auto colour = player.ScopeModulation(0, 9);
  Check(!colour.colour_across_scan, "new live colour assignments use temporal sampling");
  colour.speed = 1;
  colour.amplitude = 7;
  colour.phase_offset = 0;
  for (bool shared : {false, true}) {
    colour.shared_clock = shared;
    player.SetScopeModulation(0, 9, colour);
    int visited = 0;
    for (int tick = 0; tick < 256; ++tick) {
      frame();
      const int xp = player.ScopeValue(0, ScopeField::XPhase);
      const int yp = player.ScopeValue(0, ScopeField::YPhase);
      const int x = 160 + ((player.ScopeWave(1)[xp] * 80) >> 7);
      const int y = 100 + ((player.ScopeWave(1)[yp] * 80) >> 7);
      const int value = player.ScopeValue(0, ScopeField::Colour);
      Check(player.canvas.Peek(x, y) == value, "temporal colour renders the frame sample without 31 overwrites");
      visited |= 1 << value;
    }
    Check(visited == 0x7ffe, "temporal sine colour visits all fourteen default colour indices");
  }
  click(800, 144); // Parameter overview
  click(840, 316); // Colour
  click(850, 282); // Across scan
  Check(player.ScopeModulation(0, 9).colour_across_scan, "GUI exposes original per-point colour sampling");
  frame();
  click(850, 282); // Over time
  Check(!player.ScopeModulation(0, 9).colour_across_scan, "GUI restores per-frame colour sampling");
  player.FollowScopeParameter(0, 9);
  Check(player.ScopeModulation(0, 9).colour_across_scan, "reset colour preserves native KML scan timing");
  player.Stop();
  Check(!player.ScopeEdited(0, ScopeField::XPhase), "stopping releases live oscillators");
}

void CheckScopeFractionalSpeed() {
  Controls ui(nullptr);
  Patterns patterns;
  Gesture gesture;
  ui.Resize(960, 600);
  auto& player = ui.scripts;
  Check(player.OpenScope(), "open fractional scope fixture");
  auto tick = [&] { player.Tick(ui, patterns, 0, 160, 100, 0); };
  ScopeOscillator slow{3, 0, 0, 128};
  slow.SetSpeedHundredths(1);
  slow.shared_clock = true;
  player.SetScopeModulation(0, 2, slow);
  // Configure the second target later, as a user would through the GUI.
  for (int i = 0; i < 57; ++i) tick();
  slow.phase_offset = 90;
  player.SetScopeModulation(0, 3, slow);
  for (int i = 57; i < 300; ++i) {
    tick();
    Check(((player.ScopeValue(0, ScopeField::YPhase) - player.ScopeValue(0, ScopeField::XPhase)) & 255) == 64,
          "fractional shared clocks keep exact quadrature across the old 256-tick boundary");
  }
  Check(player.ScopeModulation(0, 2).phase == 3 && player.ScopeModulation(0, 2).subphase == 0,
        "speed 0.01 advances only three wave samples in 300 ticks");
  for (int i = 300; i < 25600; ++i) tick();
  Check(player.ScopeModulation(0, 2).phase == 0 && player.ScopeModulation(0, 2).subphase == 0,
        "slowest shared clock wraps after its full 25600-tick cycle");
  tick();
  player.SetScopeValue(0, ScopeField::Enabled, 0);
  const auto paused = player.ScopeModulation(0, 2);
  for (int i = 0; i < 10; ++i) tick();
  Check(player.ScopeModulation(0, 2).phase == paused.phase &&
            player.ScopeModulation(0, 2).subphase == paused.subphase,
        "disabled traces preserve fractional phase as well as whole samples");
  player.SetScopeValue(0, ScopeField::Enabled, 1);
  ScopeOscillator reverse{3, 0, 0, 128};
  reverse.SetSpeedHundredths(-10);
  player.SetScopeModulation(0, 2, reverse);
  for (int i = 0; i < 10; ++i) tick();
  Check(player.ScopeModulation(0, 2).phase == 255 && player.ScopeModulation(0, 2).subphase == 0,
        "independent speed -0.1 advances exactly one sample backwards in ten ticks");
  for (bool scan : {false, true}) {
    ScopeOscillator colour{1, 0, 0, 7};
    colour.SetSpeedHundredths(1);
    colour.colour_across_scan = scan;
    player.SetScopeModulation(0, 9, colour);
    for (int i = 0; i < 100; ++i) tick();
    Check(player.ScopeModulation(0, 9).phase == (scan ? 32 : 1) &&
              player.ScopeModulation(0, 9).subphase == 0,
          "fractional colour timing distinguishes points from frames without rounding away small steps");
  }
  auto click = [&](float x, float y) {
    Check(ui.Press(x, y, patterns, gesture, 0, nullptr), "fractional scope controls");
    ui.EndEdit(patterns);
  };
  click(595, 560); // Tools
  click(815, 66);  // Sillyscope
  click(880, 100); // Modulation, X phase
  player.SetScopeModulation(0, 2, {3, 0, 1, 128});
  const auto other = player.ScopeModulation(0, 3);
  click(720, 310); // Speed minus, 1 -> 0.99
  Check(player.ScopeModulation(0, 2).SpeedHundredths() == 99,
        "speed control gives hundredth precision below one");
  click(900, 310); // Speed plus, 0.99 -> 1
  Check(player.ScopeModulation(0, 2).SpeedHundredths() == 100,
        "speed control returns exactly to legacy speed one");
  Check(player.ScopeModulation(0, 3).SpeedHundredths() == other.SpeedHundredths(),
        "fine speed editing does not alter other targets");
}

void CheckScopeFractionalOutput() {
  Controls ui(nullptr);
  Patterns patterns;
  auto& player = ui.scripts;
  ui.mirror = false;
  Check(player.OpenScope({1, false}), "open subpixel scope fixture");
  player.SetPlotSymmetry(false, {1, false});
  player.SetPlotSymmetry(true, {1, false});
  player.SetScopeValue(0, ScopeField::Laser, 0);
  player.SetScopeValue(0, ScopeField::Colour, 15);
  player.SetScopeValue(0, ScopeField::Trail, 1);
  player.SetScopeValue(0, ScopeField::XSweep, 0);
  player.SetScopeValue(0, ScopeField::YSweep, 0);
  player.SetScopeValue(0, ScopeField::XPhase, 0);
  player.SetScopeValue(0, ScopeField::YPhase, 0);
  player.SetScopeValue(0, ScopeField::XAmplitude, 0);
  player.SetScopeValue(0, ScopeField::YAmplitude, 0);
  player.SetScopeValue(0, ScopeField::XCentre, 0);
  player.SetScopeValue(0, ScopeField::YCentre, 0);
  // Magnification exposes discarded Atari subpixels in the actual canvas commands.
  // Checking the clock alone missed the previous regression.
  player.canvas.Resize(6400, 200);
  std::vector<SDL_Color> pixels(6400 * 200);
  PaletteColours palette{};
  palette[15] = {255, 255, 255, 255};
  auto pixel = [&](int x, int y) { return pixels[y * 6400 + x].r; };
  auto frame = [&] {
    player.Tick(ui, patterns, 0, 160, 100, 0);
    player.canvas.BeginEffects();
    player.DrawEffects(6400, 200, 1);
    player.canvas.WritePixels(pixels.data(), 6400 * sizeof(SDL_Color), palette);
  };
  auto dot = [&](double x) {
    const int left = int(std::floor(x * 20));
    Check(pixel(left, 100) == 255 && pixel(left - 1, 100) == 0,
          "fractional spatial output reaches the final dot without Atari-pixel snapping");
  };
  ScopeOscillator ramp{3, 128, 0, 128};
  ramp.SetSpeedHundredths(25);
  player.SetScopeModulation(0, 6, ramp);
  for (int i = 0; i < 4; ++i) {
    frame();
    Check(std::abs(player.ScopePreciseValue(0, ScopeField::XCentre) - i * .25) < 1e-9,
          "centre modulation changes output each frame while the whole wave index stays unchanged");
    dot(160 + i * .25);
  }
  player.SetScopeValue(0, ScopeField::XCentre, 0);
  player.SetScopeValue(0, ScopeField::XAmplitude, 128);
  player.SetScopeValue(0, ScopeField::XWave, 3);
  player.SetScopeModulation(0, 2, ramp);
  for (int i = 0; i < 4; ++i) {
    frame();
    Check(std::abs(player.ScopePreciseValue(0, ScopeField::XPhase) - i * .25) < 1e-9,
          "phase destination retains its fractional modulator output");
    dot(32 + i * .25);
  }
  player.SetScopeValue(0, ScopeField::XPhase, 0);
  player.SetScopeValue(0, ScopeField::XWave, 5); // Constant 127 at this trace phase.
  player.SetScopeModulation(0, 4, ramp);
  for (int i = 0; i < 4; ++i) {
    frame();
    Check(std::abs(player.ScopePreciseValue(0, ScopeField::XAmplitude) - i * .25) < 1e-9,
          "amplitude destination retains its fractional modulator output");
    dot(160 + 127 * i * .25 / 128);
  }
  player.SetScopeValue(0, ScopeField::XAmplitude, 128);
  player.SetScopeValue(0, ScopeField::XWave, 3);
  player.SetScopeValue(0, ScopeField::XPhase, 128);
  player.SetScopeValue(0, ScopeField::Laser, 1);
  player.SetScopeModulation(0, 0, ramp);
  for (int i = 0; i < 4; ++i) {
    frame();
    const int right = 3200 + 31 * i * 5;
    Check(pixel(right, 100) == 255 && pixel(right + 1, 100) == 0,
          "fractional sweep advances all scan points and survives line endpoint scaling");
  }
  player.SetScopeValue(0, ScopeField::XSweep, 0);
  ramp.phase = 255;
  player.SetScopeModulation(0, 2, ramp);
  ramp.phase_offset = 90;
  player.SetScopeModulation(0, 3, ramp);
  for (int i = 0; i < 8; ++i) {
    frame();
    const double x = player.ScopePreciseValue(0, ScopeField::XPhase);
    const double y = player.ScopePreciseValue(0, ScopeField::YPhase);
    Check(std::abs(x - (127 + i * .25)) < 1e-9 && std::abs(y - x - 64) < 1e-9,
          "phase ramps cross their signed seam continuously and preserve quadrature");
  }
}

void CheckScopeSymmetry() {
  using enum KmlOp;
  Controls ui(nullptr);
  Patterns patterns;
  Gesture gesture;
  ui.Resize(960, 600);
  auto& player = ui.scripts;
  auto click = [&](float x, float y) {
    Check(ui.Press(x, y, patterns, gesture, 0, nullptr), "scope symmetry control");
    ui.EndEdit(patterns);
  };
  auto command = [&](KmlOp op, KmlArgs args) {
    player.Command(op, args, 0);
    return args;
  };
  auto render = [&] {
    player.canvas.BeginEffects();
    player.DrawEffects(320, 200, ui.ActiveSymmetry());
  };
  auto lit = [&](int x, int y) { return player.canvas.Peek(x, y) == 15; };
  click(595, 560);  // Tools
  click(815, 66);   // Sillyscope
  player.SetScopeValue(0, ScopeField::Colour, 15);
  player.canvas.Resize(320, 200);
  command(XAMPLITUDE, {1, -1, 0});
  command(YAMPLITUDE, {1, -1, 0});
  command(SCTRAIL, {1, -1, 0});
  command(XCENTRE, {1, -1, -110});
  command(YCENTRE, {1, -1, -30});
  player.Tick(ui, patterns, 0, 160, 100, 0);
  command(XCENTRE, {1, -1, -100});
  player.Tick(ui, patterns, .02, 160, 100, 0);
  render();
  Check(lit(60, 70) && lit(259, 70) && lit(60, 129) && lit(259, 129),
        "new scope inherits four-way dock mask");

  command(SYM, {0, 2});     // Horizontal copy only.
  command(SYM, {1, 8});     // Vertical copy only (Atari node 3).
  command(FXENABLE, {32});  // Pre off, post on.
  render();
  Check(lit(259, 70) && !lit(60, 70) && !lit(259, 129), "laser keeps raw pre nodes and skips post");
  command(LASER, {1, 0});
  render();
  Check(lit(60, 129) && !lit(60, 70) && !lit(259, 129) && !lit(50, 129), "dots bypass pre and follow post");
  command(FXENABLE, {33});
  render();
  Check(lit(259, 129) && !lit(60, 129) && !lit(259, 70), "dots pass through both enabled stages");

  click(310, 575);  // Dock bypass of the KML pre stage.
  Check(command(FXSTATE, {})[0] == 32 && command(PSTATE, {})[0] == 2, "dock bypass preserves mask and post");
  click(399, 545);  // Symmetry Edit.
  click(750, 335);  // Quarter-turn preset, while bypassed.
  Check(command(FXSTATE, {})[0] == 32 && command(PSTATE, {})[0] == SwapSymmetryOrder(0x69),
        "editing selected nodes leaves pre bypassed");
  click(817, 57);  // Post-sym
  click(890, 57);  // Disable post.
  render();
  Check(lit(60, 70) && !lit(259, 70) && !lit(60, 129), "live post switch affects dots");
  ui.UndoRedo(patterns, false);
  Check(command(FXSTATE, {})[0] == 32 && command(PSTATE, {})[1] == 8, "undo restores the post stage");
  command(SYM, {0, 0});
  command(LASER, {1, 1});
  render();
  Check(!lit(60, 70) && !lit(259, 70), "empty pre selection suppresses even a bypassed laser");
  command(SYM, {0, 16});  // Diagonal only; (60,70) becomes (130,0).
  command(XCENTRE, {1, -1, -60});
  player.Tick(ui, patterns, .04, 160, 100, 0);
  command(XCENTRE, {1, -1, -50});
  player.Tick(ui, patterns, .06, 160, 100, 0);
  command(FXENABLE, {36});  // Cube and post cannot intercept the laser.
  render();
  Check(lit(130, 50) && !lit(110, 70) && !lit(130, 154), "diagonal laser uses pre geometry alone");

  // A star drawn alongside the scope shares the plot stage. Applying the same
  // single reflection a second time would put it back at its original position.
  command(SYM, {0, 2});
  command(FXENABLE, {0});
  click(750, 57);  // Pre-sym
  click(890, 57);  // Enable the horizontal copy for both effects.
  player.SetEmitter({{20, 40}});
  player.SetStarValue(StarParam::Interval, 1);
  player.machine.system[10] = player.machine.system[11] = 15;
  player.machine.system[16] = 0;
  player.SetStarEmission(true);
  player.Tick(ui, patterns, .08, 160, 100, 0);
  render();
  Check(lit(299, 40) && !lit(20, 40), "a star shares the scope's pre-symmetry exactly once");
}

void CheckStarfieldTrails() {
  Controls ui(nullptr);
  auto& player = ui.scripts;
  Patterns patterns;
  Gesture gesture;
  ui.Resize(960, 600);
  auto click = [&](float x, float y) {
    Check(ui.Press(x, y, patterns, gesture, 0, nullptr), "starfield controls");
    ui.EndEdit(patterns);
  };
  click(595, 560);  // Tools
  click(815, 106);  // Starfield
  click(885, 99);   // Colour & trail
  click(885, 137);  // Right edge of Trail length
  Check(player.StarValue(StarParam::Trail) == 127, "live star trail reaches 127 steps");
  player.SetEmitter({{20, 40}});
  player.SetStarValue(StarParam::VelocityX, 1);
  player.SetStarValue(StarParam::VelocityZ, 0);
  player.SetStarValue(StarParam::Spin, 0);
  player.machine.system[16] = 0;  // Fixed depth, one screen pixel of motion per tick.
  player.machine.system[10] = player.machine.system[11] = 15;
  player.canvas.Resize(320, 200);
  player.Tick(ui, patterns, 0, 160, 100, 0);
  player.SetStarEmission(false);
  for (int i = 1; i <= 130; ++i) player.Tick(ui, patterns, i * .02, 160, 100, 0);
  auto render = [&] {
    player.canvas.BeginEffects();
    player.DrawEffects(320, 200, ui.ActiveSymmetry());
  };
  auto lit = [&](int x, int y) { return player.canvas.Peek(x, y) == 15; };
  render();
  Check(!lit(22, 40) && lit(23, 40) && lit(150, 40) && !lit(151, 40),
        "star retains its head and exactly 127 prior positions");
  Check(lit(296, 40) && lit(169, 40) && lit(23, 159) && lit(296, 159), "four-way mirrors the whole trail");
  click(310, 575);  // Bypass dock symmetry
  render();
  Check(lit(23, 40) && !lit(296, 40) && !lit(23, 159), "symmetry bypass restores the single trail");
  click(310, 575);
  ui.symmetry_mask = 1 << 4;
  render();
  Check(!lit(150, 40) && lit(100, 90), "diagonal-only star trail");
  ui.symmetry_mask = 0;
  render();
  Check(!lit(150, 40) && !lit(100, 90), "no star copies when the selection is empty");
  ui.symmetry_mask = 1;
  click(743, 137);
  player.Tick(ui, patterns, 2.62, 160, 100, 0);
  render();
  Check(!lit(150, 40) && lit(151, 40), "zero trail trims an existing star to its head");
  player.FollowStarfield();
  player.machine.system[9] = 64;
  Check(player.StarValue(StarParam::Trail) == 64, "KML trail values above seven retain their length");
}

void CheckStarEmitter() {
  Controls ui(nullptr);
  auto& player = ui.scripts;
  Patterns patterns;
  Gesture gesture;
  ui.Resize(960, 600);
  auto click = [&](float x, float y) {
    Check(ui.Press(x, y, patterns, gesture, 0, nullptr), "emitter panel click");
    ui.EndEdit(patterns);
  };
  click(595, 560);
  click(815, 106);
  click(670, 258);  // Point
  click(154, 133);  // Quarter of the 616 x 532 canvas
  Check(player.Emitter().center.x == 80 && player.Emitter().center.y == 50 && !player.Emitter().width,
        "placed point follows canvas coordinates");
  click(875, 136);  // Follow mouse
  ui.Move(308, 266, patterns);
  ui.Move(850, 140, patterns);
  Check(player.Emitter().center.x == 160 && player.Emitter().center.y == 100, "hover tracks only on canvas");
  click(730, 136);  // Click to place
  ui.Move(160, 100, patterns);
  Check(player.Emitter().center.x == 160, "placed mode keeps the last followed center");
  click(760, 258);  // Full canvas
  Check(player.Emitter().Bounds().w == 320 && player.Emitter().Bounds().h == 200, "full canvas preset");
  click(743 + 142 * .15f, 202);  // 48-pixel width
  click(743 + 142 * .10f, 230);  // 20-pixel height
  auto before = player.Emitter().Bounds();
  float edge = (before.x + before.w) * 616.f / 320;
  Check(ui.Press(edge, 266, patterns, gesture, 0, nullptr), "grab emitter edge");
  ui.Move(edge + 10 * 616.f / 320, 266, patterns);
  ui.EndEdit(patterns);
  Check(player.Emitter().width == 68 && player.Emitter().height == 20, "resize emitter from its edge");
  player.canvas.Resize(320, 200);
  player.machine.system[16] = 0;
  player.machine.system[10] = player.machine.system[11] = 15;
  player.SetStarValue(StarParam::VelocityX, 0);
  player.SetStarValue(StarParam::VelocityZ, 0);
  player.SetStarValue(StarParam::Spin, 0);
  player.Tick(ui, patterns, 0, 0, 0, 0);
  KmlArgs args{};
  player.Command(KmlOp::STARFIELD, args, 0);
  int tick = 0;
  auto emit = [&] {
    player.ClearStars();
    player.Command(KmlOp::ISTAR, args, 0);
    player.Tick(ui, patterns, .02 * ++tick, 0, 0, 0);
    player.canvas.BeginEffects();
    player.DrawEffects(320, 200, 1);
  };
  auto lit = [&](int x, int y) { return player.canvas.Peek(x, y) == 15; };
  player.SetEmitter({{100, 80}, 5, 3});
  click(812, 167); // Sweep
  for (int i = 0; i < 16; ++i) {
    emit();
    Check(lit(98 + i % 5, 79 + i / 5 % 3), "sweep traverses each row then wraps");
  }
  click(903, 167); // Orbit
  for (int i = 0; i <= 32; ++i) {
    emit();
    if (i % 8 == 0) {
      constexpr SDL_Point cardinal[] = {{102, 80}, {100, 81}, {98, 80}, {100, 79}};
      auto p = cardinal[i / 8 % 4];
      Check(lit(p.x, p.y), "orbit quarter turns around the emitter");
    }
  }
  click(726, 167); // Random
  for (int i = 0; i < 20; ++i) {
    emit();
    bool found = false;
    for (int y = 79; y <= 81; ++y)
      for (int x = 98; x <= 102; ++x) found |= lit(x, y);
    Check(found, "random star spawns inside its region");
  }
  auto moved = player.Emitter();
  moved.center = {200, 120};
  moved.width = moved.height = 0;
  player.SetEmitter(moved);
  player.Command(KmlOp::ISTAR, args, 0);
  player.Tick(ui, patterns, .02 * ++tick, 0, 0, 0);
  player.canvas.BeginEffects();
  player.DrawEffects(320, 200, 1);
  bool previous = false;
  for (int y = 79; y <= 81; ++y)
    for (int x = 98; x <= 102; ++x) previous |= lit(x, y);
  Check(previous && lit(200, 120), "moving the emitter only moves newly born stars");
  player.FollowStarfield();
  Check(!player.EmitterEdited() && !player.EmitterFollowsMouse(), "Follow KML releases the live emitter");
}

void CheckStarSpin() {
  Controls ui(nullptr);
  Patterns patterns;
  Gesture gesture;
  auto& player = ui.scripts;
  ui.Resize(960, 600);
  auto click = [&](float x, float y) {
    Check(ui.Press(x, y, patterns, gesture, 0, nullptr), "spin controls");
    ui.EndEdit(patterns);
  };
  click(595, 560);
  click(815, 106);
  click(775, 99);  // Motion
  Check(player.Spin().degrees_per_second == 0, "fresh starfield has zero spin");
  player.canvas.Resize(320, 200);
  player.machine.system[3] = player.machine.system[5] = player.machine.system[16] = 0;
  player.machine.system[10] = player.machine.system[11] = 15;
  player.Tick(ui, patterns, 0, 0, 0, 0);
  KmlArgs args{};
  player.Command(KmlOp::STARFIELD, args, 0);
  auto run = [&](int ticks) {
    player.ClearStars();
    player.SetEmitter({{240, 100}});
    player.Command(KmlOp::ISTAR, args, 0);
    for (int i = 0; i <= ticks; ++i) player.Tick(ui, patterns, i * .02, 0, 0, 0);
    player.canvas.BeginEffects();
    player.DrawEffects(320, 200, 1);
  };
  auto lit = [&](int x, int y) { return player.canvas.Peek(x, y) == 15; };
  player.machine.system[9] = 0;
  click(743, 295);
  run(100);
  Check(lit(240, 100), "zero spin leaves an off-axis star stationary");
  click(900, 295);
  run(50);
  Check(player.Spin().degrees_per_second == 1 && lit(239, 101), "one degree per second turns a star gently");
  click(884, 324);
  run(50);
  Check(player.Spin().reverse && lit(239, 98), "reverse changes the direction at the same speed");
  click(769, 324); // Full range
  click(885, 295);
  Check(player.Spin().degrees_per_second == 9000, "original maximum spin speed remains reachable");
  click(672, 324);
  Check(player.Spin().degrees_per_second == 360 && player.Spin().reverse, "fine range caps speed at one turn per second");
  player.FollowStarfield();
  player.machine.system[6] = 1;
  run(64);
  Check(!player.StarEdited(StarParam::Spin) && lit(160, 180), "KML still turns a quarter revolution in 64 ticks");
}

void CheckMidi() {
  MIDIClientRef client{};
  MIDIEndpointRef src{}, dst{};
  Check(MIDIClientCreate(CFSTR("Trip KML test"), nullptr, nullptr, &client) == noErr, "MIDI client");
  Check(MIDISourceCreate(client, CFSTR("Trip KML test input"), &src) == noErr, "virtual source");
  auto echo = [](const MIDIPacketList* list, void* context, void*) {
    MIDIReceived(*static_cast<MIDIEndpointRef*>(context), list);
  };
  Check(MIDIDestinationCreate(client, CFSTR("Trip KML test output"), echo, &src, &dst) == noErr,
        "virtual destination");
  auto index = [](bool input, MIDIEndpointRef target) {
    auto names = KmlMidi::Devices(input);
    for (size_t i = 0; i < names.size(); ++i)
      if ((input ? MIDIGetSource(i) : MIDIGetDestination(i)) == target && !names[i].empty()) return int(i);
    return -1;
  };
  int input = index(true, src), output = index(false, dst);
  Check(input >= 0 && output >= 0, "enumerated MIDI devices");
  {
    KmlMidi midi;
    KmlMachine vm;
    midi.Select(input, output);
    auto command = [&](KmlOp op, int a = 0, int b = 0, int c = 0) {
      KmlArgs args{a, b, c};
      midi.Command(op, args);
      return args[1];
    };
    auto wait = [&](auto predicate) {
      for (int i = 0; i < 150; ++i) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, .01, false);
        midi.Tick(vm);
        if (predicate()) return true;
      }
      return false;
    };
    command(KmlOp::SYNTH, 1);
    const UInt8 data[]{0x91, 60, 72, 0xe1, 0, 81};
    MIDIPacketList list{};
    Check(MIDIPacketListAdd(&list, sizeof(list), MIDIPacketListInit(&list), 0, sizeof(data), data) != nullptr,
          "MIDI packet");
    Check(MIDIReceived(src, &list) == noErr, "MIDI input injection");
    Check(wait([&] {
            return command(KmlOp::MPITCH, 2) == 60 && command(KmlOp::MVELOCITY, 2) == 72 &&
                   command(KmlOp::MBEND, 2) == 81;
          }),
          "notes, velocity and pitch bend");
    command(KmlOp::MCHAN, 2);
    command(KmlOp::EXTERN, 2, 9, 4);
    Check(wait([&] { return vm.Active(3); }), "EXTERN over CoreMIDI");
    vm.Stop();
    command(KmlOp::WAKE_UP);
    Check(wait([&] { return vm.Active(0); }), "WAKE_UP SysEx over CoreMIDI");
    command(KmlOp::LINK, 2);
    vm.system[0] = 301;
    vm.system[1] = 178;
    vm.system[2] = 2;
    command(KmlOp::SEND);
    midi.Tick(vm);
    command(KmlOp::UNSEND);
    vm.system[0] = vm.system[1] = vm.system[2] = 0;
    Check(wait([&] { return vm.system[0] == 301 && vm.system[1] == 178 && vm.system[2] == 2; }),
          "SEND and LINK cursor loopback");
  }
  MIDIClientDispose(client);
}
}  // namespace
int main() {
  @autoreleasepool {
    CheckWaveRouting();
    CheckDemoClockDefaults();
    CheckOscillatorSymmetry();
    CheckWaveMultiplier();
    CheckDotShapes();
    CheckScopeScan();
    CheckScopeDefaults();
    CheckScopeModulation();
    CheckScopeFractionalSpeed();
    CheckScopeFractionalOutput();
    CheckScopeSymmetry();
    CheckStarfieldTrails();
    CheckStarEmitter();
    CheckStarSpin();
    Check(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
    auto window = SDL_CreateWindow("Trip-A-Tron test", 800, 600, SDL_WINDOW_HIDDEN);
    Check(window != nullptr, SDL_GetError());
    CheckCanvasPresentation(window);
    CheckEditor(window);
    CheckMidi();
    SDL_DestroyWindow(window);
    SDL_Quit();
    std::puts("Mac KML editor and CoreMIDI input/output checks passed.");
  }
}

#include "kml_player.h"
#include "atari_patterns.h"
#include "controls.h"
#include "../st_keyboard.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <numbers>
#include <cctype>
#include <string_view>
#include <type_traits>

namespace trip_native {
namespace {
using enum KmlOp;
constexpr int keyIndex[] = {
#include "kml_keys.inc"
};
int Word(std::span<const uint8_t> b, size_t p) { return b[p] * 256 + b[p + 1]; }
constexpr int route_off = 0x2323;
constexpr double degrees_per_spin_unit = 360.0 / (256 * Gesture::tick);
int StarTrailLength(int length) { return std::clamp(length, 0, KmlPlayer::max_star_trail); }
int CursorCoordinate(int mouse, int position, int offset, int extent) {
  int value = (position == route_off ? mouse : position) + (offset == route_off ? 0 : offset);
  return (value % extent + extent) % extent;
}
void PutWord(std::span<uint8_t> image, int offset, int value) {
  image[offset] = uint8_t(uint16_t(value) >> 8);
  image[offset + 1] = uint8_t(value);
}
constexpr size_t atari_wave_bytes = 2400;
constexpr std::string_view clock_tag = "TATCLK01";
constexpr std::string_view muted_clock_tag = "TATCLK02";
constexpr std::string_view phased_clock_tag = "TATCLK03";
constexpr size_t extended_wave_bytes = atari_wave_bytes + clock_tag.size() + 8;
constexpr size_t muted_wave_bytes = extended_wave_bytes + 2;  // One mute bit per destination.
constexpr size_t phased_wave_bytes = muted_wave_bytes + 16;  // Eight big-endian phase angles in degrees.
std::string_view ClockTag(std::streamoff size) {
  switch (size) {
    case extended_wave_bytes: return clock_tag;
    case muted_wave_bytes: return muted_clock_tag;
    case phased_wave_bytes: return phased_clock_tag;
    default: return {};
  }
}
bool WaveBankSize(std::streamoff size) {
  return size == atari_wave_bytes || !ClockTag(size).empty();
}
bool ValidWaveBank(std::span<const uint8_t> image) {
  if (!WaveBankSize(image.size())) return false;
  if (image.size() != atari_wave_bytes) {
    auto tag = ClockTag(image.size());
    if (!std::equal(tag.begin(), tag.end(), image.begin() + atari_wave_bytes)) return false;
    for (uint8_t multiplier : image.subspan(atari_wave_bytes + tag.size(), 8))
      if (!multiplier || multiplier > KmlPlayer::WaveClock::max_multiplier) return false;
    if (image.size() == phased_wave_bytes)
      for (int i = 0; i < 8; ++i)
        if (Word(image, muted_wave_bytes + 2 * i) > KmlPlayer::WaveClock::max_phase) return false;
  }
  std::array<bool, 8> used{};
  for (int i = 0; i < 8; ++i) {
    // The eight addresses select packed records of 256 samples and three clock words.
    int record = Word(image, i * 4 + 2) - 32;
    if (Word(image, 4 * i) || record < 0 || record % 262 || record / 262 >= 8 || used[record / 262])
      return false;
    used[record / 262] = true;
  }
  return true;
}
SDL_Color Colour(int w) {
  return {Uint8(((w >> 8) & 7) * 255 / 7), Uint8(((w >> 4) & 7) * 255 / 7), Uint8((w & 7) * 255 / 7), 255};
}
std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
}  // namespace
bool KmlPlayer::LoadFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  bool macro = Lower(path.extension().string()) == ".ewe";
  size_t size = macro ? 2000 : 8916;
  if (!in || in.tellg() != std::streamoff(size)) {
    machine.error = macro ? "Expected a 2000-byte EWE macro" : "Expected an 8916-byte KML bank";
    return false;
  }
  std::vector<uint8_t> bytes(size);
  in.seekg(0);
  if (!in.read(reinterpret_cast<char*>(bytes.data()), size)) {
    machine.error = "Could not read script set";
    return false;
  }
  if (macro) return LoadMacro(path.parent_path(), bytes);
  auto stem = path.stem().u8string();
  std::string title(stem.begin(), stem.end());
  KmlMedia media;
  auto dir = path.parent_path();
  auto config = ReadAtariAsset(dir, (Lower(title) == "demo1" ? "default" : Lower(title)) + ".ewe");
  if (!config.empty() && !media.ReadMacro(dir, config, machine.error)) return false;
  return Load(bytes, title, dir, std::move(media), BankOrigin::File, config);
}
bool KmlPlayer::LoadMacro(const std::filesystem::path& dir, std::span<const uint8_t> bytes) {
  KmlMedia set;
  if (!set.ReadMacro(dir, bytes, machine.error)) return false;
  std::vector<uint8_t> data;
  if (set.bank.empty()) {
    if (!machine.bank.Encode(data, machine.error)) return false;
  } else
    data = ReadAtariAsset(dir, set.bank);
  if (data.empty()) {
    machine.error = "Missing KML bank in macro";
    return false;
  }
  auto title = std::filesystem::path(set.bank).stem().string();
  for (char& c : title) c = char(std::toupper(static_cast<unsigned char>(c)));
  if (!Load(data, title.empty() ? (name.empty() ? "Untitled" : name) : title, dir, std::move(set),
            BankOrigin::Macro, bytes))
    return false;
  if (!machine.bank.programs[126].empty()) machine.Start(126);
  return true;
}
bool KmlPlayer::LoadExample(int index) {
  if (index < 0 || index >= std::size(examples)) return false;
  auto stem = Lower(examples[index]);
  auto records = ReadAtariAsset(directory, (index == 1 ? "default" : stem) + ".ewe");
  if (!records.empty()) return LoadMacro(directory, records);
  auto bytes = ReadAtariAsset(directory, stem + ".kml");
  if (bytes.empty()) {
    machine.error = "Original demo data unavailable";
    return false;
  }
  return Load(bytes, examples[index], directory, {});
}
bool KmlPlayer::Load(std::span<const uint8_t> bytes, std::string title, const std::filesystem::path& dir,
                     KmlMedia media, BankOrigin origin, std::span<const uint8_t> macro) {
  KmlBank bank;
  if (!bank.Decode(bytes, machine.error)) return false;
  std::optional<PatternDefinitions> defs;
  if (!media.patterns.empty()) {
    defs.emplace();
    if (!DecodeAtariPatterns(ReadAtariAsset(dir, media.patterns), *defs)) {
      machine.error = "Invalid " + media.patterns;
      return false;
    }
  }
  auto pal = ReadAtariAsset(dir, media.palettes.empty() ? "demo.pal" : media.palettes);
  std::vector<uint8_t> wav;
  if (origin != BankOrigin::New)
    wav = ReadAtariAsset(dir, media.waves.empty() ? "demo.wav" : media.waves);
  if (!media.palettes.empty() && pal.size() != 19488) {
    machine.error = "Invalid " + media.palettes;
    return false;
  }
  if (!media.waves.empty() && !ValidWaveBank(wav)) {
    machine.error = "Invalid " + media.waves;
    return false;
  }
  imported_patterns_ = std::move(defs);
  machine.bank = std::move(bank);
  media_ = std::move(media);
  media_pending_ = true;
  allocated_ = {};
  sequence_time_ = 0;
  sequence_event_ = 0;
  sequence_running_ = false;
  Stop();
  canvas.Reset();
  machine.system = {160, 100, 0, 0, 0, 24, 0, 160, 100, 6, 1, 15, 0, 4, -1, -1, -1, 0, 5, 3000, -1024, 1};
  machine.system[50] = 500;
  name = std::move(title);
  asset_dir_ = dir;
  macro_records_.assign(macro.begin(), macro.end());
  boot_ = origin == BankOrigin::Macro;
  last_program_ = 0;
  if (!preview_) RefreshBindings();
  for (int i = 0; i < 200; ++i)
    for (int c = 0; c < 16; ++c)
      palettes_[i][c] =
          pal.size() == 19488 ? Colour(Word(pal, 32 * i + 2 * c)) : PaletteSettings{}.colours[c];
  for (int i = 0; i < 9; ++i)
    for (int c = 0; c < 16; ++c)
      colour_channels_[i][c] =
          pal.size() == 19488 ? Colour(Word(pal, 19200 + 32 * i + 2 * c)) : palettes_[0][c];
  for (int i = 0; i < 200; ++i)
    for (int j = 0; j < 4; ++j) {
      int pos = 6400 + 64 * i + 16 * j;
      auto& cycle = cycles_[i][j];
      cycle = pal.size() == 19488 ? Cycle{pal[pos] & 15, pal[pos + 1] & 15, int8_t(pal[pos + 2]),
                                          std::max(1, int(pal[pos + 3]))}
                                  : Cycle{};
      if (pal.size() == 19488)
        for (int k = 0; k < 3; ++k) {
          int at = pos + 4 + 4 * k;
          cycle.rgb[k] = {int8_t(pal[at]), int8_t(pal[at + 2]), pal[at + 3]};
        }
    }
  pointer_trail_.clear();
  secondary_point_ = {160, 100};
  channel_on_ = {};
  current_palette_ = 0;
  locked_ = false;
  if (ValidWaveBank(wav)) {
    ReadWaves(wav);
    pending_demo_clock_defaults_ = wav.size() == atari_wave_bytes &&
                                   (media_.waves.empty() || Lower(media_.waves) == "demo.wav");
  } else {
    WaveImage empty{};
    for (int i = 0; i < 8; ++i) {
      int p = 32 + 262 * i;
      PutWord(empty, 4 * i + 2, p);
      PutWord(empty, p + 256, 1);
      PutWord(empty, p + 260, 255);
    }
    for (int i = 0; i < 16; ++i) PutWord(empty, 2288 + 2 * i, 0x2323);
    ReadWaves(empty);
    if (origin == BankOrigin::New)
      for (auto& route : routes_) route.scale = 26;  // 10% of unity (256).
    constexpr std::array<Shape, 8> defaults{Shape::Sine, Shape::Triangle, Shape::Rising, Shape::Falling,
                                            Shape::Square, Shape::Pulse, Shape::Rectified, Shape::Harmonic};
    for (int wave = 1; wave <= 8; ++wave) {
      SetWaveShape(wave, origin == BankOrigin::New ? defaults[wave - 1] : Shape::Sine);
      if (origin == BankOrigin::New) SetClockMultiplier(wave, 10);
    }
  }
  scope_symmetry_in_use_ = false;
  seed_scope_symmetry_ = origin == BankOrigin::New;
  fx_ = 0;
  sym_[0] = sym_[1] = 1;
  cursors_[0][0] = cursors_[0][1] = 1;
  cursors_[1][0] = cursors_[1][1] = cursors_[1][2] = 0;
  maps_ = {};
  traces_ = {};
  pending_scope_start_ = origin == BankOrigin::New;
  if (pending_scope_start_) traces_[0].osc[2] = {1, 0, 1, 128};
  ticks_ = 0;
  global_ = map_ = 0;
  for (auto& t : traces_) {
    t.osc[0].phase = 3;
    t.osc[1].phase = 4;
    t.osc[4].phase = 120;
    t.osc[5].phase = 85;
    t.osc[8].phase = 8;
    t.osc[9] = origin == BankOrigin::New ? Osc{1, 0, 8, 7} : Osc{-1, 15};
    for (auto& osc : t.osc) osc.sampled = SampleOsc(osc);
  }
  for (size_t i = 0; i < media_.maps.size(); ++i) maps_[i] = std::move(media_.maps[i]);
  return true;
}
int KmlPlayer::KeySlot(SDL_Scancode scan) {
  int st = input::StScancode(scan);
  return st < int(std::size(keyIndex)) ? keyIndex[st] : -1;
}
std::vector<KmlBinding> KmlPlayer::Keyboard() {
  bool listed[100]{};
  std::vector<KmlBinding> keys;
  for (int i = 1; i < SDL_SCANCODE_COUNT; ++i) {
    auto scan = SDL_Scancode(i);
    int key = KeySlot(scan);
    if (key < 0 || listed[key]) continue;
    keys.push_back({scan, -1, -1, SDL_GetScancodeName(scan)});
    listed[key] = true;
  }
  std::sort(keys.begin(), keys.end(), [](auto& a, auto& b) { return KeySlot(a.scan) < KeySlot(b.scan); });
  return keys;
}
void KmlPlayer::RefreshBindings() {
  ++bank_revision_;
  bindings.clear();
  uint32_t signature = 2166136261u;
  auto hashWord = [&](unsigned value) { signature = (signature ^ value) * 16777619u; };
  for (const auto& program : machine.bank.programs) {
    for (const auto& instruction : program) {
      hashWord(unsigned(instruction.op));
      for (auto arg : instruction.args) hashWord(arg);
    }
    hashWord(0xffff);
  }
  for (auto bind : Keyboard()) {
    int key = KeySlot(bind.scan);
    bind.program = machine.bank.keys[key];
    bind.channel = machine.bank.channels[key];
    if (bind.program >= 0) {
      Describe(bind, machine.bank, signature);
      bindings.push_back(std::move(bind));
    }
  }
}
bool KmlPlayer::Trigger(SDL_Scancode scan) {
  int st = input::StScancode(scan);
  if (name.empty() || st >= int(std::size(keyIndex)) || keyIndex[st] < 0) return false;
  int key = keyIndex[st];
  if (machine.bank.keys[key] < 0) return false;
  machine.error.clear();
  last_program_ = machine.bank.keys[key];
  machine.Start(machine.bank.keys[key], machine.bank.channels[key]);
  return true;
}
void KmlPlayer::Trigger(const KmlBinding& binding) {
  machine.error.clear();
  last_program_ = binding.program;
  machine.Start(binding.program, binding.channel);
}
void KmlPlayer::Stop() {
  pending_scope_start_ = false;
  machine.Stop();
  midi_.Close();
  sequence_running_ = false;
  starfield_ = false;
  FollowStarfield();
  stars_.clear();
  for (auto& t : traces_) {
    t.edits = {};
    t.modulation_edits = {};
    t.on = 0;
    t.frames.clear();
  }
}
void KmlPlayer::ApplyEditor(KmlBank bank, int program, int input, int output, bool play) {
  if (name.empty()) {
    if (!LoadEmptyBank(bank)) return;
  } else {
    machine.Stop();
    machine.bank = std::move(bank);
    RefreshBindings();
  }
  machine.error.clear();
  midi_.Select(input, output);
  last_program_ = program;
  if (play) machine.Start(program);
}

bool KmlPlayer::LoadEmptyBank(const KmlBank& bank) {
  std::vector<uint8_t> bytes;
  return bank.Encode(bytes, machine.error) && Load(bytes, "Untitled", directory, {}, BankOrigin::New);
}
bool KmlPlayer::OpenStarfield() {
  if (!name.empty()) return true;
  if (!LoadEmptyBank()) return false;
  machine.system[int(StarParam::VelocityX)] = 1;
  machine.system[int(StarParam::VelocityZ)] = -18;
  machine.system[int(StarParam::Spin)] = 0;
  machine.system[int(StarParam::Interval)] = 2;
  SetEmitter({{160, 100}, 64, 40});
  starfield_ = true;
  return true;
}
int KmlPlayer::StarValue(StarParam param) const {
  if (auto edit = star_edits_[int(param)]) return *edit;
  int value = machine.system[int(param)];
  switch (param) {
    case StarParam::Width:
    case StarParam::Height:
      return 1 + (value & 7);
    case StarParam::Trail:
      return StarTrailLength(value);
    case StarParam::FirstColour:
    case StarParam::LastColour:
      return value & 15;
    case StarParam::Interval:
      return std::max(1, value);
    default:
      return value;
  }
}
void KmlPlayer::SetStarValue(StarParam param, int value) {
  if (param == StarParam::Spin) live_spin_.reset();
  star_edits_[int(param)] = param == StarParam::Trail ? StarTrailLength(value) : value;
}
StarSpin KmlPlayer::Spin() const {
  if (live_spin_) return *live_spin_;
  int units = ((StarValue(StarParam::Spin) + 128) & 255) - 128;
  return {int(std::lround(std::abs(units) * degrees_per_spin_unit)), units < 0};
}
void KmlPlayer::SetSpin(StarSpin spin) {
  spin.degrees_per_second = std::clamp(spin.degrees_per_second, 0, StarSpin::max_speed);
  live_spin_ = spin;
}
SDL_Rect StarEmitter::Bounds() const {
  int w = std::clamp(width, 1, 320), h = std::clamp(height, 1, 200);
  return {std::clamp(center.x - w / 2, 0, 320 - w), std::clamp(center.y - h / 2, 0, 200 - h), w, h};
}
StarEmitter KmlPlayer::Emitter() const {
  if (emitter_) return *emitter_;
  StarEmitter result;
  int x = StarValue(StarParam::OriginX), y = StarValue(StarParam::OriginY);
  result.center = {x < 0 ? 160 : std::clamp(x, 0, 319), y < 0 ? 100 : std::clamp(y, 0, 199)};
  result.width = x < 0 ? 320 : 0;
  result.height = y < 0 ? 200 : 0;
  return result;
}
void KmlPlayer::SetEmitter(StarEmitter emitter) {
  emitter.center.x = std::clamp(emitter.center.x, 0, 319);
  emitter.center.y = std::clamp(emitter.center.y, 0, 199);
  emitter.width = std::clamp(emitter.width, 0, 320);
  emitter.height = std::clamp(emitter.height, 0, 200);
  if (!emitter_ || emitter_->spread != emitter.spread) emission_step_ = 0;
  emitter_ = emitter;
}
bool KmlPlayer::HasStarEdits() const {
  return live_spin_.has_value() || emitter_.has_value() || emission_edit_.has_value() ||
         std::any_of(star_edits_.begin(), star_edits_.end(), [](auto value) { return value.has_value(); });
}
void KmlPlayer::FollowStarfield() {
  emission_edit_.reset();
  emitter_.reset();
  live_spin_.reset();
  emission_step_ = 0;
  star_edits_ = {};
}
SymmetryStage KmlPlayer::PlotSymmetry(bool post) const {
  return {SwapSymmetryOrder(sym_[post]), (fx_ & (post ? 32 : 1)) != 0};
}

void KmlPlayer::SetPlotSymmetry(bool post, SymmetryStage stage) {
  const int bit = post ? 32 : 1;
  sym_[post] = SwapSymmetryOrder(stage.mask);
  fx_ = (fx_ & ~bit) | (stage.enabled ? bit : 0);
  if (!post) seed_scope_symmetry_ = false;
}

bool KmlPlayer::OpenScope(SymmetryStage live) {
  if (name.empty() && !LoadEmptyBank()) return false;
  if (pending_scope_start_) {
    traces_[0].on = traces_[0].laser = 1;
    pending_scope_start_ = false;
  }
  if (seed_scope_symmetry_) SetPlotSymmetry(false, live);
  scope_symmetry_in_use_ = true;
  return true;
}

bool KmlPlayer::OpenWaveforms() {
  if (name.empty()) return LoadEmptyBank();
  if (pending_demo_clock_defaults_) {
    // The bundled demo bank leaves unused FX oscillators waiting for a KML gate.
    for (int i = 0; i < int(clocks_.size()); ++i) {
      bool routed = std::any_of(routes_.begin(), routes_.end(),
                                [i](const Route& route) { return route.base && route.wave == i; });
      if (!routed && clocks_[i].mode >= 2) SetClockMode(i + 1, 0);
    }
    pending_demo_clock_defaults_ = false;
  }
  return true;
}

void KmlPlayer::ReadWaves(std::span<const uint8_t> image) {
  pending_demo_clock_defaults_ = false;
  std::copy_n(image.begin(), wave_image_.size(), wave_image_.begin());
  routed_.fill(0x2323);
  int muted = image.size() >= muted_wave_bytes ? Word(image, extended_wave_bytes) : 0;
  for (int i = 0; i < 16; ++i) {
    int p = 2128 + 2 * i;
    routes_[i] = {Word(image, p), int16_t(Word(image, p + 32)), Word(image, p + 64) & 7, Word(image, p + 96),
                  int16_t(Word(image, p + 128)), bool(muted & (1 << i))};
  }
  clocks_ = {};
  for (int i = 0; i < 8; ++i) {
    int p = Word(image, 4 * i + 2);
    for (int j = 0; j < 256; ++j) waves_[i][j] = int8_t(image[p + j]);
    int flags = Word(image, p + 256);
    auto& c = clocks_[i];
    c.mode = (flags >> 6) & 3;
    c.period = c.count = std::max(1, flags & 63);
    if (image.size() > atari_wave_bytes) c.multiplier = image[atari_wave_bytes + clock_tag.size() + i];
    c.start = c.index = image[p + 259];
    c.end = image[p + 261];
    c.gated = c.mode >= 2;
    if (image.size() == phased_wave_bytes) SetClockPhase(i + 1, Word(image, muted_wave_bytes + 2 * i));
  }
}

bool KmlPlayer::LoadWaveFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  const std::streamoff size = in.tellg();
  if (!WaveBankSize(size)) return false;
  std::vector<uint8_t> image(static_cast<size_t>(size));
  in.seekg(0);
  if (!in.read(reinterpret_cast<char*>(image.data()), image.size()) || !ValidWaveBank(image) ||
      !OpenWaveforms())
    return false;
  ReadWaves(image);
  return true;
}

bool KmlPlayer::SaveWaveFile(const std::filesystem::path& path) const {
  if (name.empty()) return false;
  auto image = wave_image_;
  for (int i = 0; i < 8; ++i) {
    int p = Word(image, 4 * i + 2);
    for (int j = 0; j < 256; ++j) image[p + j] = uint8_t(waves_[i][j]);
    const auto& c = clocks_[i];
    int rate = c.period;
    if (!(image[p + 257] & 63) && rate == 1) rate = 0;
    image[p + 257] = uint8_t(c.mode * 64 + rate);
    image[p + 259] = uint8_t(c.start);
    image[p + 261] = uint8_t(c.end);
  }
  uint16_t muted = 0;
  for (int i = 0; i < 16; ++i) {
    const auto& r = routes_[i];
    if (r.muted) muted |= 1 << i;
    int p = 2128 + 2 * i;
    PutWord(image, p, r.base);
    PutWord(image, p + 32, r.constant);
    PutWord(image, p + 64, (Word(image, p + 64) & ~7) | r.wave);
    PutWord(image, p + 96, r.logic);
    PutWord(image, p + 128, r.scale);
  }
  bool phased = std::any_of(clocks_.begin(), clocks_.end(), [](const auto& c) { return c.phase != 0; });
  if (!phased && !muted &&
      std::all_of(clocks_.begin(), clocks_.end(), [](const auto& c) { return c.multiplier == 1; }))
    return WriteBankFile(path, image);
  std::vector<uint8_t> extended(image.begin(), image.end());
  auto tag = phased ? phased_clock_tag : muted ? muted_clock_tag : clock_tag;
  extended.insert(extended.end(), tag.begin(), tag.end());
  for (const auto& c : clocks_) extended.push_back(uint8_t(c.multiplier));
  if (muted || phased) {
    extended.push_back(uint8_t(muted >> 8));
    extended.push_back(uint8_t(muted));
  }
  if (phased) {
    extended.resize(phased_wave_bytes);
    for (int i = 0; i < 8; ++i) PutWord(extended, muted_wave_bytes + 2 * i, clocks_[i].phase);
  }
  return WriteBankFile(path, extended);
}

void KmlPlayer::SetWaveSample(int wave, int index, int value) {
  auto slot = (wave - 1) & 7;
  auto sample = int8_t(std::clamp(value, -128, 127));
  waves_[slot][index & 255] = sample;
  auto& clock = clocks_[slot];
  if (!clock.gated && clock.SampleIndex() == (index & 255)) clock.value = sample;
}

void KmlPlayer::SetWaveShape(int wave, Shape shape) {
  for (int i = 0; i < 256; ++i) {
    double phase = i / 256.0, angle = phase * 2 * std::numbers::pi;
    int value = 0;
    switch (shape) {
      case Shape::Sine:
        value = int(127 * std::sin(angle));
        break;
      case Shape::Triangle:
        value = int(127 * (1 - 4 * std::abs(phase - .5)));
        break;
      case Shape::Rising:
        value = i - 128;
        break;
      case Shape::Falling:
        value = 127 - i;
        break;
      case Shape::Square:
        value = i < 128 ? 127 : -127;
        break;
      case Shape::Pulse:
        value = i < 64 ? 127 : -127;
        break;
      case Shape::Rectified:
        value = int(127 * (2 * std::abs(std::sin(angle)) - 1));
        break;
      case Shape::Harmonic:
        value = int(90 * std::sin(angle) + 36 * std::sin(3 * angle));
        break;
    }
    SetWaveSample(wave, i, value);
  }
}

void KmlPlayer::TriggerClock(int wave) {
  auto& c = clocks_[(wave - 1) & 7];
  c.direction = 1;
  c.index = c.start;
  c.count = c.period;
  c.value = ScopeWave(wave)[c.SampleIndex()];
  c.gated = false;
}

void KmlPlayer::SetClockMode(int wave, int mode) {
  auto& c = clocks_[(wave - 1) & 7];
  c.mode = std::clamp(mode, 0, 3);
  TriggerClock(wave);
  if (c.mode >= 2) {
    c.gated = true;
    c.value = 0;
  }
}

void KmlPlayer::SetClockPeriod(int wave, int period) {
  auto& c = clocks_[(wave - 1) & 7];
  c.period = std::clamp(period, 1, 63);
  c.count = std::min(c.count, c.period);
}

void KmlPlayer::SetClockMultiplier(int wave, int multiplier) {
  clocks_[(wave - 1) & 7].multiplier = std::clamp(multiplier, 1, WaveClock::max_multiplier);
}

void KmlPlayer::SetClockPhase(int wave, int degrees) {
  auto& c = clocks_[(wave - 1) & 7];
  c.phase = std::clamp(degrees, 0, WaveClock::max_phase);
  if (!c.gated) c.value = ScopeWave(wave)[c.SampleIndex()];
}

void KmlPlayer::SetClockRange(int wave, int start, int end) {
  auto& c = clocks_[(wave - 1) & 7];
  c.start = std::clamp(start, 0, 255);
  c.end = std::clamp(end, c.start, 255);
  c.index = std::clamp(c.index, c.start, c.end);
  if (!c.gated) c.value = ScopeWave(wave)[c.SampleIndex()];
}

int KmlPlayer::SampleOsc(const Osc& o) const {
  return o.wave < 1 ? o.phase : (ScopeWave(o.wave)[o.SampleIndex()] * o.amplitude) >> 7;
}

double KmlPlayer::SampleWavePrecise(int wave, double phase) const {
  const double base = std::floor(phase), fraction = phase - base;
  const int index = int(base) & 255;
  const auto& samples = ScopeWave(wave);
  return samples[index] + fraction * (samples[(index + 1) & 255] - samples[index]);
}
double KmlPlayer::SampleOscPrecise(const Osc& oscillator, bool circular) const {
  if (oscillator.wave < 1 || !oscillator.Fractional()) return SampleOsc(oscillator);
  const double phase = oscillator.phase + oscillator.subphase / 100.0 + oscillator.phase_offset * 256.0 / 360;
  const double base = std::floor(phase), fraction = phase - base;
  const int index = int(base) & 255;
  const auto& wave = ScopeWave(oscillator.wave);
  const double first = wave[index] * oscillator.amplitude / 128.0;
  double difference = (wave[(index + 1) & 255] - wave[index]) * oscillator.amplitude / 128.0;
  // Phase destinations wrap. A full-range saw must continue forwards at its seam,
  // rather than interpolate backwards through a revolution in the final sample.
  if (circular) difference = std::remainder(difference, 256.0);
  return first + fraction * difference;
}

ScopeOscillator KmlPlayer::ScopeModulation(int trace, int parameter) const {
  const auto& t = traces_[trace];
  if (auto value = t.edits[int(scope_parameters[parameter])]) return {-1, *value, 0, 0, *value};
  return t.modulation_edits[parameter].value_or(t.osc[parameter]);
}
void KmlPlayer::SetScopeModulation(int trace, int parameter, ScopeOscillator oscillator) {
  auto& t = traces_[trace];
  oscillator.wave = std::clamp(oscillator.wave, -1, 8);
  oscillator.SetSpeedHundredths(std::clamp(oscillator.SpeedHundredths(), -12800, 12700));
  oscillator.phase_offset = std::clamp(oscillator.phase_offset, 0, 359);
  if (oscillator.shared_clock && oscillator.wave > 0)
    oscillator.SyncClock(t.modulation_tick, parameter == 9 && oscillator.colour_across_scan ? 32 : 1);
  oscillator.sampled = SampleOsc(oscillator);
  oscillator.precise_sampled = SampleOscPrecise(oscillator, parameter == 2 || parameter == 3);
  t.modulation_edits[parameter] = oscillator;
  t.edits[int(scope_parameters[parameter])].reset();
}
void KmlPlayer::UseScopeModulationWave(int trace, int parameter, int wave) {
  auto& t = traces_[trace];
  auto oscillator = t.modulation_edits[parameter].value_or(t.osc[parameter]);
  const bool shared = t.modulation_edits[parameter] ? oscillator.shared_clock : true;
  if (oscillator.wave < 1) {
    constexpr int amounts[] = {127, 127, 128, 128, 128, 128, 128, 128, 15, 7};
    oscillator = {1, 0, 1, amounts[parameter]};
  }
  oscillator.shared_clock = shared;
  if (parameter == 9 && !t.modulation_edits[parameter]) oscillator.colour_across_scan = false;
  if (wave > 0) oscillator.wave = wave;
  SetScopeModulation(trace, parameter, oscillator);
  SetScopeValue(trace, ScopeField::Enabled, 1);
}
void KmlPlayer::FollowScopeParameter(int trace, int parameter) {
  auto& t = traces_[trace];
  t.modulation_edits[parameter].reset();
  t.edits[int(scope_parameters[parameter])].reset();
}
int KmlPlayer::ScopeValue(int trace, ScopeField field) const {
  const auto& t = traces_[trace];
  if (auto edit = t.edits[int(field)]) return *edit;
  using enum ScopeField;
  switch (field) {
    case Enabled: return t.on;
    case Laser: return t.laser;
    case XWave: return ((t.xwave - 1) & 7) + 1;
    case YWave: return ((t.ywave - 1) & 7) + 1;
    default: break;
  }
  const auto found = std::find(scope_parameters.begin(), scope_parameters.end(), field);
  if (found == scope_parameters.end()) return 0;
  const auto oscillator = ScopeModulation(trace, int(found - scope_parameters.begin()));
  const int value = oscillator.sampled;
  switch (field) {
    case XSweep:
    case YSweep: return ((value + 128) & 255) - 128;
    case XPhase:
    case YPhase: return value & 255;
    case Trail: return (value + (oscillator.wave > 0 ? 16 : 0)) & 31;
    case Colour: return (value + (oscillator.wave > 0 ? 8 : 0)) & 15;
    default: return value;
  }
}
double KmlPlayer::ScopePreciseValue(int trace, ScopeField field) const {
  const auto& t = traces_[trace];
  if (t.edits[int(field)]) return *t.edits[int(field)];
  const auto found = std::find(scope_parameters.begin(), scope_parameters.end(), field);
  if (found == scope_parameters.end()) return ScopeValue(trace, field);
  const auto& edit = t.modulation_edits[found - scope_parameters.begin()];
  if (!edit || edit->wave < 1 || !edit->Fractional() || field == ScopeField::Trail || field == ScopeField::Colour)
    return ScopeValue(trace, field);
  auto wrap = [](double value) { return value - 256 * std::floor(value / 256); };
  switch (field) {
    case ScopeField::XSweep:
    case ScopeField::YSweep: return wrap(edit->precise_sampled + 128) - 128;
    case ScopeField::XPhase:
    case ScopeField::YPhase: return wrap(edit->precise_sampled);
    default: return edit->precise_sampled;
  }
}

bool KmlPlayer::ScopeEdited(int trace, ScopeField field) const {
  if (traces_[trace].edits[int(field)]) return true;
  auto found = std::find(scope_parameters.begin(), scope_parameters.end(), field);
  return found != scope_parameters.end() &&
         traces_[trace].modulation_edits[found - scope_parameters.begin()].has_value();
}
void KmlPlayer::SetScopeValue(int trace, ScopeField field, int value) {
  traces_[trace].edits[int(field)] = value;
  if (field == ScopeField::Enabled) {
    if (value)
      scope_symmetry_in_use_ = true;
    else
      traces_[trace].frames.clear();
  }
}
void KmlPlayer::FollowScope(int trace) {
  auto& t = traces_[trace];
  t.edits = {};
  t.modulation_edits = {};
  if (!t.on) t.frames.clear();
}
void KmlPlayer::Unload() {
  scope_symmetry_in_use_ = false;
  ++bank_revision_;
  Stop();
  machine.bank = {};
  last_program_ = 0;
  name.clear();
  bindings.clear();
  canvas.Reset();
  machine.error.clear();
}
void KmlPlayer::Tick(Controls& ui, Patterns& patterns, double time, int x, int y, int buttons) {
  if (name.empty()) return;
  ui_ = &ui;
  patterns_ = &patterns;
  now_ = time;
  machine.system[0] = x;
  machine.system[1] = y;
  machine.system[2] = buttons;
  if (media_pending_) {
    media_pending_ = false;
    if (imported_patterns_) {
      patterns.Clear();
      static_cast<PatternDefinitions&>(patterns) = std::move(*imported_patterns_);
      imported_patterns_.reset();
      ui.ResetHistory();
    }
    for (size_t i = 0; i < media_.frames.size(); ++i) {
      allocated_[i] = true;
      canvas.Image(int(i), media_.frames[i].pixels, false);
      palettes_[i] = media_.frames[i].palette;
    }
    media_.frames.clear();
  }
  if (sequence_running_) {
    while (sequence_event_ < media_.sequence.size() &&
           media_.sequence[sequence_event_].time <= sequence_time_) {
      const auto& event = media_.sequence[sequence_event_++];
      force_[event.channel] = event.force;
      machine.Start(event.program, event.channel);
    }
    ++sequence_time_;
  }
  midi_.Tick(machine);
  Oscillators(machine.system[0], machine.system[1]);
  machine.Tick(*this);
  if (macro_pending_) {
    macro_pending_ = false;
    if (!media_.next.empty()) {
      auto next = ReadAtariAsset(asset_dir_, media_.next);
      if (!LoadMacro(asset_dir_, next)) machine.Stop();
    }
  }
  for (auto& cycle : cycles_[current_palette_]) {
    if (!cycle.speed || cycle.first > cycle.last) continue;
    auto& colours = ui.palette.colours;
    auto first = colours.begin() + cycle.first, last = colours.begin() + cycle.last + 1;
    if (--cycle.count <= 0) {
      cycle.count = std::max(1, 24 - std::abs(cycle.speed));
      if (cycle.last > cycle.first) std::rotate(first, cycle.speed > 0 ? last - 1 : first + 1, last);
    }
    auto& colour = colours[cycle.speed > 0 ? cycle.first : cycle.last];
    std::array<Uint8*, 3> rgb{&colour.r, &colour.g, &colour.b};
    for (int k = 0; k < 3; ++k) {
      auto& mod = cycle.rgb[k];
      if (!mod.rate) continue;
      if (mod.wave < 0 || mod.wave >= 8) {
        *rgb[k] = 0;
        continue;
      }
      auto& clock = clocks_[mod.wave];
      int phase = mod.index + mod.rate;
      if (phase > clock.end)
        phase += clock.start - clock.end;
      else if (phase <= clock.start)
        phase += clock.end - clock.start;
      mod.index = phase & 255;
      *rgb[k] = ((waves_[mod.wave][mod.index] + 128) >> 5) * 255 / 7;
    }
    palettes_[current_palette_] = colours;
  }
  Effects();
  ++ticks_;
}
template <class Coordinate>
static auto PlotSymmetryCopy(Coordinate x, Coordinate y, int i) {
  if (i & 4) {
    std::swap(x, y);
    x += 60;
    y -= 60;
  }
  using Point = std::conditional_t<std::is_integral_v<Coordinate>, SDL_Point, SDL_FPoint>;
  return Point{((i ^ (i >> 1)) & 1) ? 319 - x : x, (i & 2) ? 199 - y : y};
}

template <class Coordinate, class Draw>
void KmlPlayer::Transform(Coordinate x, Coordinate y, Draw draw) const {
  auto half = [](Coordinate value) -> Coordinate {
    if constexpr (std::is_integral_v<Coordinate>) return value >> 1;
    else return value / 2;
  };
  if (routed_[6] != 0x2323) x = x * routed_[6] / 319;
  if (routed_[7] != 0x2323) y = y * routed_[7] / 199;
  if (routed_[8] != 0x2323) x += routed_[8];
  if (routed_[9] != 0x2323) y += routed_[9];
  for (int i = 0; i < 8; ++i)
    if (((fx_ & 1) ? sym_[0] : 1) & (1 << i)) {
      auto p = PlotSymmetryCopy(x, y, i);
      if ((fx_ & 2) && p.x >= 0 && p.x < 320 && p.y >= 0 && p.y < 200) {
        auto it = maps_[map_].find(int(p.y) * 320 + int(p.x));
        if (it != maps_[map_].end()) {
          if (it->second.x < 0 || it->second.y < 0) continue;
          p = {Coordinate(it->second.x) + (p.x - int(p.x)), Coordinate(it->second.y) + (p.y - int(p.y))};
        }
      }
      auto post = [&](Coordinate x, Coordinate y) {
        for (int j = 0; j < 8; ++j)
          if (((fx_ & 32) ? sym_[1] : 1) & (1 << j)) {
            auto q = PlotSymmetryCopy(x, y, j);
            draw(q);
          }
      };
      auto paint = [&](Coordinate x, Coordinate y) {
        if (fx_ & 8) {
          if constexpr (std::is_integral_v<Coordinate>) y = half(y) + ((5 * x) >> 4);
          else y = half(y) + 5 * x / 16;
          x = half(x);
        }
        if (fx_ & 16) {
          for (auto rect : media_.globals[global_].windows)
            post(rect.x + x * rect.w / 319, rect.y + y * rect.h / 199);
        } else
          post(x, y);
      };
      if (fx_ & 4) {
        if (p.x < 60 || p.x >= 260) continue;
        Coordinate u = p.x - 60, v = p.y;
        if (cube_ & 4) paint(half(u + v + 120), half(half(v) + 100 - half(u)));
        if (cube_ & 1) paint(half(u + 120), half(v + 100 + half(u)));
        if (cube_ & 2) paint(half(u + 320), half(v + 200 - half(u)));
      } else
        paint(p.x, p.y);
    }
}
void KmlPlayer::Plot(int x, int y, int colour) {
  Transform(x, y, [&](SDL_Point p) { canvas.Draw(PLOT, {p.x, p.y, colour}); });
}
void KmlPlayer::Stroke(Patterns& patterns, Effect effect, float x, float y, double time, double delay) {
  const auto point = ModulatedPointer(x, y).value_or(SDL_FPoint{x, y});
  StartPattern(patterns, effect, point.x, point.y, time, delay, StrokeSource::Brush);
}
std::optional<SDL_FPoint> KmlPlayer::ModulatedPointer(float x, float y) const {
  if (!(routes_[0].base || routes_[1].base || routes_[2].base || routes_[3].base)) return std::nullopt;
  // Replay and interpolated strokes carry their own mouse coordinates between clock ticks.
  int mx = std::clamp(int(x * 320), 0, 319), my = std::clamp(int(y * 200), 0, 199);
  auto axis = [&](int i, float pointer, int mouse, int extent) {
    int base = routes_[i].base;
    if (!base && !routes_[i + 2].base) return pointer;
    int target = CursorCoordinate(mouse, EvaluateRoute(i, mx, my), EvaluateRoute(i + 2, mx, my), extent);
    // Keep the fractional mouse position when adding a displacement to its own axis.
    if (!base || ((base & 1) ? i == 0 : (base & 2) && i == 1))
      return pointer + float(target - mouse) / extent;
    return float(target) / (extent - 1);
  };
  return SDL_FPoint{axis(0, x, mx, 320), axis(1, y, my, 200)};
}
void KmlPlayer::StartPattern(Patterns& patterns, Effect effect, float x, float y, double time, double delay,
                             StrokeSource source) {
  Patterns::Visit(patterns, effect, [&](auto& bank) { bank.SelectSlot(machine.system[21] - 1); });
  float sx = secondary_point_.x / 319.f, sy = secondary_point_.y / 199.f;
  if (cursors_[0][0])
    patterns.Start(effect, x, y, time, delay, cursors_[1][0] ? sx : .5f, cursors_[1][0] ? sy : .5f, source);
  if (cursors_[1][0] && (effect != Effect::Line || !cursors_[0][0]))
    patterns.Start(effect, sx, sy, time, delay, x, y, source);
}
void KmlPlayer::DrawMarks(int w, int h, const std::vector<Mark>& marks, int brush_symmetry) {
  float unit = std::min(w / 320.f, h / 200.f);
  bool transformed = fx_ || std::any_of(routed_.begin() + 6, routed_.begin() + 10,
                                        [](int value) { return value != route_off; });
  for (auto m : marks) {
    const int tool = int(m.effect);
    const int size = ui_ ? ui_->dot_sizes[tool] : 1;
    m.width *= size;
    m.height *= size;
    int mask = m.source == StrokeSource::Brush ? brush_symmetry : 1;
    auto paint = [&](SDL_FRect rect) {
      canvas.EffectDot(rect, m.colour, ui_ ? ui_->dot_shapes[tool] : DotShape::Square, mask,
                       ui_ ? ui_->dot_softness[tool] : 100);
    };
    if (m.source == StrokeSource::Brush && !transformed) {
      paint(MarkRect(m, w, h, unit));
      continue;
    }
    int x = int(std::round(319 * (m.centre_x + m.dx * unit / w))),
        y = int(std::round(199 * (m.centre_y + m.dy * unit / h)));
    Transform(x, y, [&](SDL_Point p) {
      paint({p.x * w / 320.f - m.width * unit / 2, p.y * h / 200.f - m.height * unit / 2,
             std::max(1.f, m.width * unit), std::max(1.f, m.height * unit)});
    });
  }
}
PaletteColours KmlPlayer::Displayed(const PaletteColours& palette) const {
  int count = int(std::count(channel_on_.begin(), channel_on_.end(), true));
  if (!count) return palette;
  int phase = ticks_ % count;
  for (int i = 0; i < 9; ++i)
    if (channel_on_[i] && phase-- == 0) return colour_channels_[i];
  return palette;
}
int KmlPlayer::EvaluateRoute(int destination, int x, int y) const {
  const auto& r = routes_[destination];
  if (!r.base) return route_off;
  int base = (r.base & 1) ? x : (r.base & 2) ? y : r.constant;
  if (r.muted) return base;
  int n = clocks_[r.wave].value, flags = r.logic >> 8, shift = r.logic & 15;
  if (flags & 4)
    n = -n;
  else if (flags & 2)
    n >>= shift;
  else if (flags & 1)
    n = (unsigned(n) << shift) & 255;
  if (r.scale) n = ((n + 128) * r.scale >> 8) - (r.scale >> 1);
  return base + n;
}
void KmlPlayer::Oscillators(int x, int y) {
  for (int i = 0; i < 8; ++i) {
    auto& c = clocks_[i];
    if (c.gated) continue;
    c.count -= c.multiplier;
    while (c.count <= 0) {
      c.count += c.period;
      if (c.mode == 1) {
        if (c.index >= c.end)
          c.direction = -1;
        else if (c.index <= c.start)
          c.direction = 1;
        if (c.start <= c.end) c.index = std::clamp(c.index + c.direction, c.start, c.end);
      } else if (c.index >= c.end) {
        c.index = c.start;
        if (c.mode >= 2) {
          c.gated = true;
          c.value = 0;
          c.count = c.period;
          break;
        }
      } else
        ++c.index;
      c.value = waves_[i][c.SampleIndex()];
    }
  }
  for (int i = 0; i < 16; ++i) routed_[i] = EvaluateRoute(i, x, y);
  auto value = [&](int i, int fallback) { return routed_[i] == 0x2323 ? fallback : routed_[i]; };
  machine.system[0] = CursorCoordinate(x, routed_[0], routed_[2], 320);
  machine.system[1] = CursorCoordinate(y, routed_[1], routed_[3], 200);
  pointer_trail_.push_back({machine.system[0], machine.system[1]});
  while (pointer_trail_.size() > size_t(media_.globals[global_].trailback + 1)) pointer_trail_.pop_front();
  secondary_point_ = cursors_[1][2] ? pointer_trail_.front() : SDL_Point{value(4, 160), value(5, 100)};
  if (routed_[10] != 0x2323) canvas.Display(routed_[10]);
  if (routed_[11] != 0x2323) machine.system[21] = 1 + (routed_[11] & 63);
}
SDL_Point KmlPlayer::NextEmission() {
  const auto area = emitter_->Bounds();
  const unsigned step = emission_step_++;
  switch (emitter_->spread) {
    case StarSpread::Sweep: {
      int columns = std::min(16, area.w), rows = std::min(8, area.h);
      int column = step % columns, row = (step / columns) % rows;
      return {area.x + column * (area.w - 1) / std::max(1, columns - 1),
              area.y + row * (area.h - 1) / std::max(1, rows - 1)};
    }
    case StarSpread::Orbit: {
      double angle = (step % 32) * (2 * std::numbers::pi / 32);
      return {area.x + int(std::lround((area.w - 1) * .5 * (1 + std::cos(angle)))),
              area.y + int(std::lround((area.h - 1) * .5 * (1 + std::sin(angle))))};
    }
    default:
      return {std::uniform_int_distribution<int>(area.x, area.x + area.w - 1)(random_),
              std::uniform_int_distribution<int>(area.y, area.y + area.h - 1)(random_)};
  }
}
void KmlPlayer::AddStar() {
  if (stars_.size() >= 64) return;
  auto& s = machine.system;
  auto randomByte = [&]() { return int(random_() & 255); };
  int x = StarValue(StarParam::OriginX), y = StarValue(StarParam::OriginY);
  bool placed = x >= 0 && y >= 0 && StarEdited(StarParam::OriginX) && StarEdited(StarParam::OriginY);
  if (emitter_) {
    auto point = NextEmission();
    x = point.x;
    y = point.y;
    placed = true;
  } else {
    if (x == -1) x = randomByte() + randomByte();
    if (y == -1) y = randomByte();
  }
  int z = s[16] < 0 ? randomByte() * 8 : s[16];
  Star star{x,
            y,
            z,
            0,
            1 + (s[22] & 7),
            1 + (s[23] & 7),
            s[10] & 15,
            s[10] & 15,
            s[11] & 15,
            std::max(1, int(s[13])),
            StarTrailLength(s[9])};
  star.bounce = s[12] != 0;
  if (placed) star.screen_origin = SDL_Point{x, y};
  stars_.push_back(std::move(star));
}
void KmlPlayer::Effects() {
  auto& s = machine.system;
  if (StarEmitting() && ticks_ % std::max(1, StarValue(StarParam::Interval)) == 0) AddStar();
  const int vx = StarValue(StarParam::VelocityX), vy = StarValue(StarParam::VelocityY),
            vz = StarValue(StarParam::VelocityZ);
  double spin = StarValue(StarParam::Spin);
  if (live_spin_) spin = (live_spin_->reverse ? -1 : 1) * live_spin_->degrees_per_second / degrees_per_spin_unit;
  auto rotate = [](int& x, int& y, int cx, int cy, double angle) {
    angle = std::fmod(angle, 256.);
    if (angle == 0) return;
    if (angle < 0) angle += 256;
    double theta = angle * std::numbers::pi / 128;
    int sn = int(std::sin(theta) * 16384), cs = int(std::cos(theta) * 16384), dx = x - cx, dy = y - cy;
    x = cx + ((dx * cs) >> 14) - ((dy * sn) >> 14);
    y = cy + ((dy * cs) >> 14) + ((dx * sn) >> 14);
  };
  for (auto it = stars_.begin(); it != stars_.end();) {
    auto& star = *it;
    if (star.expired) {
      if (!star.trail.empty()) star.trail.pop_front();
      if (star.trail.empty()) {
        it = stars_.erase(it);
        continue;
      }
    } else {
      int x = star.x, y = star.y, z = star.z;
      rotate(x, y, s[7], s[8], star.angle + s[17]);
      rotate(x, z, s[7], s[50], s[51]);
      rotate(z, y, s[50], s[8], s[52]);
      int denom = s[20] - z;
      if (denom) {
        x += int(int64_t(x - 160) * z / denom);
        y += int(int64_t(y - 100) * z / denom);
      }
      // Place a manually emitted star under the pointer after depth projection.
      // Keep that translation for its lifetime so its trajectory stays continuous.
      if (star.screen_origin) {
        star.screen_offset = {star.screen_origin->x - x, star.screen_origin->y - y};
        star.screen_origin.reset();
      }
      x += star.screen_offset.x;
      y += star.screen_offset.y;
      star.expired = !denom || x < 0 || x > 319 || y < 0 || y > 199;
      if (!star.expired) star.trail.push_back({x, y});
      star.x = int16_t(star.x + vx);
      star.y = int16_t(star.y + vy);
      star.z = int16_t(star.z + vz);
      star.angle = std::fmod(star.angle + spin, 256.);
      star.expired |= star.z < 0 || star.z > s[19];
      int low = star_edits_[int(StarParam::FirstColour)].value_or(star.low);
      int high = star_edits_[int(StarParam::LastColour)].value_or(star.high);
      int range = std::abs(high - low) + 1, phase = (++star.age) / star.rate;
      int step = star.bounce && range > 1 ? range - 1 - std::abs(phase % (2 * range - 2) - (range - 1))
                                          : phase % range;
      star.colour = low + (high >= low ? step : -step);
    }
    int trail = star_edits_[int(StarParam::Trail)].value_or(star.trailLength);
    while (star.trail.size() > size_t(1 + trail)) star.trail.pop_front();
    ++it;
  }
  for (int index = 0; index < int(traces_.size()); ++index) {
    auto& t = traces_[index];
    if (ScopeValue(index, ScopeField::Enabled)) {
      // The ST scans 32 points per frame. Sweep is spacing within that scan,
      // and phase is its starting position, independent of the previous frame.
      for (auto& o : t.osc) o.sampled = SampleOsc(o);
      for (int i = 0; i < int(t.modulation_edits.size()); ++i) {
        if (auto& edit = t.modulation_edits[i]; edit) {
          if (edit->shared_clock && edit->wave > 0)
            edit->SyncClock(t.modulation_tick, i == 9 && edit->colour_across_scan ? 32 : 1);
          edit->sampled = SampleOsc(*edit);
          edit->precise_sampled = SampleOscPrecise(*edit, i == 2 || i == 3);
        }
      }
      auto x_amplitude = ScopeModulation(index, 4), y_amplitude = ScopeModulation(index, 5);
      auto& colour_osc = t.modulation_edits[9] ? *t.modulation_edits[9] : t.osc[9];
      std::array<Trace::Point, 32> frame;
      bool smooth = false;
      for (int i = 0; i < 8; ++i)
        if (const auto& edit = t.modulation_edits[i]; edit && edit->wave > 0 && edit->Fractional() &&
            !t.edits[int(scope_parameters[i])]) smooth = true;
      double x_phase = ScopePreciseValue(index, ScopeField::XPhase);
      double y_phase = ScopePreciseValue(index, ScopeField::YPhase);
      for (auto& point : frame) {
        auto coordinate = [&](double phase, ScopeField wave, const Osc& amplitude, int axis) -> float {
          const auto centre = axis == 0 ? ScopeField::XCentre : ScopeField::YCentre;
          if (!smooth)
            return float(ScopeValue(index, centre) +
                         ((ScopeWave(ScopeValue(index, wave))[int(phase) & 255] * SampleOsc(amplitude)) >> 7));
          return float(ScopePreciseValue(index, centre) +
                       SampleWavePrecise(ScopeValue(index, wave), phase) * SampleOscPrecise(amplitude) / 128);
        };
        int colour = t.edits[int(ScopeField::Colour)].has_value()
                         ? ScopeValue(index, ScopeField::Colour)
                         : (SampleOsc(colour_osc) + (colour_osc.wave > 0 ? 8 : 0)) & 15;
        point = {{160 + coordinate(x_phase, ScopeField::XWave, x_amplitude, 0),
                  100 + coordinate(y_phase, ScopeField::YWave, y_amplitude, 1)}, colour, smooth};
        x_phase += ScopePreciseValue(index, ScopeField::XSweep);
        y_phase += ScopePreciseValue(index, ScopeField::YSweep);
        if (x_amplitude.wave > 0) x_amplitude.Advance();
        if (y_amplitude.wave > 0) y_amplitude.Advance();
        // Original colour runs across the scan. Temporal colour holds one value for the frame.
        if (colour_osc.wave > 0 && colour_osc.colour_across_scan)
          colour_osc.Advance();
      }
      if (colour_osc.wave > 0 && !colour_osc.colour_across_scan)
        colour_osc.Advance();
      for (int i = 0; i < 9; ++i) {
        auto& o = t.osc[i];
        if (o.wave > 0) o.Advance();
        if (auto& edit = t.modulation_edits[i]; edit && edit->wave > 0)
          edit->Advance();
      }
      if (t.modulation_edits[9] && t.osc[9].wave > 0)
        t.osc[9].Advance(32);
      t.modulation_tick = (t.modulation_tick + 1) % 25600;
      t.frames.push_back(frame);
      const int trail = std::max(1, ScopeValue(index, ScopeField::Trail) & 31);
      while (t.frames.size() > size_t(trail)) t.frames.pop_front();
    }
  }
}
void KmlPlayer::DrawEffects(int w, int h, int star_symmetry) {
  for (int index = 0; index < int(traces_.size()); ++index) {
    const auto& t = traces_[index];
    if (ScopeValue(index, ScopeField::Enabled)) {
      const bool laser = ScopeValue(index, ScopeField::Laser) != 0;
      const int size = ui_ ? ui_->dot_sizes[3 + index] : 1;
      for (const auto& frame : t.frames) {
        std::array<SDL_FPoint, 8> previous{};
        bool first = true;
        for (const auto& point : frame) {
          auto pt = point.position;
          if (laser) {
            // Atari Line-A lasers use pre-symmetry alone, even in bypass.
            for (int i = 0; i < 8; ++i)
              if (sym_[0] & (1 << i)) {
                auto q = PlotSymmetryCopy(pt.x, pt.y, i);
                SDL_FPoint p{q.x * w / 320.f, q.y * h / 200.f};
                if (!point.smooth) p = {float(int(p.x)), float(int(p.y))};
                if (first) previous[i] = p;
                canvas.EffectLine(previous[i].x, previous[i].y, p.x, p.y, point.colour);
                previous[i] = p;
              }
          } else {
            auto dot = [&](auto p) {
              canvas.EffectDot({(p.x - (size - 1) / 2.f) * w / 320.f,
                                (p.y - (size - 1) / 2.f) * h / 200.f,
                                std::max(1.f, size * w / 320.f), std::max(1.f, size * h / 200.f)}, point.colour,
                               ui_ ? ui_->dot_shapes[3 + index] : DotShape::Square, 1,
                               ui_ ? ui_->dot_softness[3 + index] : 100);
            };
            if (point.smooth) Transform(pt.x, pt.y, dot);
            else Transform(int(pt.x), int(pt.y), dot);
          }
          first = false;
        }
      }
    }
  }
  // In a scope session the dock edits the plot stages already applied by Transform.
  const int extra_star_copies = UsingScopeSymmetry() ? 1 : star_symmetry;
  for (const auto& star : stars_) {
    const int size = ui_ ? ui_->dot_sizes[5] : 1;
    int width = size * star_edits_[int(StarParam::Width)].value_or(star.width);
    int height = size * star_edits_[int(StarParam::Height)].value_or(star.height);
    for (auto pt : star.trail)
      Transform(pt.x, pt.y, [&](SDL_Point p) {
        canvas.EffectDot({p.x * w / 320.f, p.y * h / 200.f, std::max(1.f, width * w / 320.f),
                          std::max(1.f, height * h / 200.f)}, star.colour,
                         ui_ ? ui_->dot_shapes[5] : DotShape::Square, extra_star_copies,
                         ui_ ? ui_->dot_softness[5] : 100);
      });
  }
  if (cursors_[1][0] && cursors_[1][1]) {
    float x = secondary_point_.x * w / 320.f, y = secondary_point_.y * h / 200.f;
    canvas.EffectLine(x - 4, y, x + 4, y, 15);
    canvas.EffectLine(x, y - 4, x, y + 4, 15);
  }
}
int KmlPlayer::Command(KmlOp op, KmlArgs& v, int channel) {
  int a = v[0], b = v[1], c = v[2];
  auto& pal = ui_->palette.colours;
  auto& sys = machine.system;
  auto byte = [](int value) { return Uint8((value & 7) * 255 / 7); };
  auto& trace = traces_[(a - 1) & 1];
  switch (op) {
    case CLS:
      canvas.Clear();
      break;
    case BLOCK:
    case BOX:
    case ALINE:
    case TRIANGLE:
    case ELLIPSE:
      canvas.Draw(op, v);
      break;
    case PLOT:
      Plot(a, b, c);
      break;
    case VPEEK:
      v[2] = canvas.Peek(a, b);
      return 4;
    case NUMERIC: {
      static constexpr uint16_t digits[]{0x7b6f, 0x2492, 0x73e7, 0x73cf, 0x5bc9,
                                         0x79cf, 0x79ef, 0x7249, 0x7bef, 0x7bcf};
      for (char ch : std::to_string(c)) {
        int bits = ch == '-' ? 7 << 6 : digits[ch - '0'];
        for (int i = 0; i < 15; ++i)
          if (bits & (1 << (14 - i))) {
            int x = a + i % 3, y = b + i / 3;
            canvas.Draw(PLOT, {x, y, canvas.Peek(x, y) ^ 15});
          }
        a += 5;
      }
      break;
    }
    case ATYPE:
      if (a >= 0 && a <= 2) ui_->effect = a == 0 ? Effect::Decay : a == 1 ? Effect::Line : Effect::Expandor;
      break;
    case PATTERN: {
      StartPattern(*patterns_, ui_->effect, a / 319.f, b / 199.f, now_, ui_->delay_ticks * .02, StrokeSource::Kml);
      break;
    }
    case CURSOR:
      if (a == 1 || a == 2)
        for (int i = 0; i < 3; ++i) cursors_[a - 1][i] = v[i + 1] & 1;
      break;
    case SECONDARY:
      cursors_[1][0] = a & 1;
      cursors_[1][1] = !(b & 1);
      cursors_[1][2] = c & 1;
      break;
    case FXENABLE:
      seed_scope_symmetry_ = false;
      fx_ = a & 63;
      break;
    case FXSTATE:
      v[0] = fx_;
      return 1;
    case SYM:
      if (!(a & 1)) seed_scope_symmetry_ = false;
      sym_[a & 1] = b & 255;
      break;
    case PSTATE:
      v[0] = sym_[0];
      v[1] = sym_[1];
      return 3;
    case FULL_WHAMMY:
      seed_scope_symmetry_ = false;
      sym_[0] = sym_[1] = 255;
      fx_ = 37;
      break;
    case CUBE:
      cube_ = ((a & 1) << 2) | (b & 1) | ((c & 1) << 1);
      break;
    case LLAMA:
      patterns_->line.length = std::clamp(a, 0, 320);
      break;
    case STARFIELD:
      starfield_ = a > 0;
      if (a < 0) stars_.clear();
      break;
    case ISTAR:
      if (emission_edit_.value_or(true)) AddStar();
      break;
    case SCOPE:
      for (int i = 0; i < 2; ++i)
        if (v[i] >= 0) {
          pending_scope_start_ = false;
          traces_[i].on = v[i] & 1;
          if (traces_[i].on) {
            scope_symmetry_in_use_ = true;
            seed_scope_symmetry_ = false;
          }
          if (!ScopeValue(i, ScopeField::Enabled)) traces_[i].frames.clear();
        }
      break;
    case SSTATE:
      v[0] = traces_[0].on;
      v[1] = traces_[1].on;
      return 3;
    case LASER:
      trace.laser = b & 1;
      break;
    case XWAVE:
      trace.xwave = b;
      break;
    case YWAVE:
      trace.ywave = b;
      break;
    case XSWEEP:
    case YSWEEP:
    case XPHASE:
    case YPHASE:
    case XAMPLITUDE:
    case YAMPLITUDE:
    case XCENTRE:
    case YCENTRE:
    case SCTRAIL:
    case COLOUR: {
      auto& oscillator = trace.osc[int(op) - int(XSWEEP)];
      oscillator = {b, c, v[3], v[4]};
      oscillator.sampled = SampleOsc(oscillator);
      break;
    }
    case USER_WAVE:
      v[2] = waves_[(a - 1) & 7][b & 255];
      return 4;
    case MWAVE:
      SetWaveSample(a, b, int8_t(c));
      break;
    case GATE: {
      auto& clock = clocks_[(a - 1) & 7];
      if (clock.gated && clock.phase) clock.value = ScopeWave(a)[clock.SampleIndex()];
      clock.gated = false;
      break;
    }
    case LOCK:
      locked_ = true;
      break;
    case UNLOCK:
      locked_ = false;
      break;
    case PALETTE:
      if (a >= 0 && a < 200 && (b >= 0 || !locked_)) {
        if (b < 0) current_palette_ = a;
        pal = palettes_[a];
        if (b >= 0)
          for (auto& col : pal) {
            col.r = col.r * (b & 7) / 7;
            col.g = col.g * (b & 7) / 7;
            col.b = col.b * (b & 7) / 7;
          }
      }
      break;
    case STROBE:
      pal[a & 15] = {byte(b), byte(c), byte(v[3]), 255};
      palettes_[current_palette_][a & 15] = pal[a & 15];
      break;
    case ROTATE_PALETTE: {
      int first = a & 15, last = b & 15;
      if (last > first) {
        int n = last - first + 1, step = ((c % n) + n) % n;
        std::rotate(pal.begin() + first, pal.begin() + first + step, pal.begin() + last + 1);
        palettes_[current_palette_] = pal;
      }
      break;
    }
    case CGET:
      if (a >= 0 && a < 200) {
        auto col = palettes_[a][b & 15];
        v[2] = (col.r * 7 + 127) / 255;
        v[3] = (col.g * 7 + 127) / 255;
        v[4] = (col.b * 7 + 127) / 255;
      }
      return 28;
    case CHANNEL:
      if (a >= 1 && a <= 9) channel_on_[a - 1] = b != 0;
      break;
    case DISPLAY_FRAME:
      canvas.Display(a < 0 ? canvas.logical() : a);
      if (!locked_ && a >= 0 && a < 200) {
        current_palette_ = a;
        pal = palettes_[a];
      }
      break;
    case LOGICAL_SCREEN:
      if (a >= 0 && a < 200) {
        if (!allocated_[a]) {
          palettes_[a] = pal;
          cycles_[a] = cycles_[current_palette_];
          allocated_[a] = true;
        }
        current_palette_ = a;
        pal = palettes_[a];
      }
      canvas.Select(a);
      canvas.Display(a);
      break;
    case SNAPSHOT:
      canvas.Snapshot(a, b != 0);
      if (a >= 0 && a < 200) {
        palettes_[a] = pal;
        allocated_[a] = true;
      }
      break;
    case PICTURE:
      canvas.Picture(a, b != 0, c != 0);
      break;
    case SLICE:
      canvas.Slice(v);
      break;
    case MAP:
      if (a >= 1 && a <= 16) map_ = a - 1;
      break;
    case MCLEAR:
      maps_[map_].clear();
      break;
    case MSET:
      if (a >= 0 && a < 320 && b >= 0 && b < 200) maps_[map_][b * 320 + a] = {c, v[3]};
      break;
    case MORPH:
      if (a >= 0 && a <= 16 && b >= 0 && b <= 16) {
        canvas.Morph(c, v[3], v[4], a ? &maps_[a - 1] : nullptr, b ? &maps_[b - 1] : nullptr);
        for (int i = std::max(0, v[3]); i < std::min(200, v[3] + v[4]); ++i) {
          allocated_[i] = true;
          if (c >= 0 && c < 200) palettes_[i] = palettes_[c];
        }
      }
      break;
    case SMART_BOMB_VSEQ:
      allocated_ = {};
      media_.stash.clear();
      media_.sequence.clear();
      sequence_running_ = false;
      maps_ = {};
      canvas.Display(-1);
      canvas.Select(-1);
      canvas.Picture(-1, false, false);
      break;
    case MACRO_LOAD:
      macro_pending_ = !preview_;
      break;
    case UNPACK: {
      KmlPicture pic;
      if (media_.Unpack(a, pic)) {
        canvas.Image(b, pic.pixels, c != 0);
        if (b >= 0 && b < 200) {
          palettes_[b] = pic.palette;
          allocated_[b] = true;
        }
      }
      break;
    }
    case RUN_SEQUENCER:
      sequence_running_ = true;
      break;
    case STOP_SEQUENCER:
      sequence_running_ = false;
      break;
    case SEQTIME: {
      sequence_time_ = std::max(0, 30000 * a + 3000 * b + 500 * c + 50 * v[3] + 10 * v[4] + v[5]);
      sequence_event_ = std::lower_bound(media_.sequence.begin(), media_.sequence.end(), sequence_time_,
                                         [](const auto& event, uint32_t time) { return event.time < time; }) -
                        media_.sequence.begin();
      break;
    }
    case GLOBAL: {
      global_ = a & 15;
      const auto& g = media_.globals[global_];
      ui_->timing.on_ticks = std::clamp(g.paint, 1, 50);
      ui_->timing.off_ticks = std::clamp(g.rest, 0, 50);
      ui_->timing.enabled = g.rest > 0;
      break;
    }
    case GFORCE:
      v[0] = force_[channel];
      return 1;
    default:
      if (preview_) {
        if (op == MPITCH || op == MBEND || op == MVELOCITY) {
          v[1] = 0;
          return 2;
        }
        return 0;
      }
      return midi_.Command(op, v);
  }
  return 0;
}
}  // namespace trip_native

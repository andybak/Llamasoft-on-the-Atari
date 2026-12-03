#include "kml_player.h"
#include "atari_patterns.h"
#include "controls.h"
#include "../st_keyboard.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <numbers>
#include <cctype>

namespace trip_native {
namespace {
using enum KmlOp;
constexpr int keyIndex[] = {
#include "kml_keys.inc"
};
int Word(std::span<const uint8_t> b, size_t p) { return b[p] * 256 + b[p + 1]; }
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
  return Load(bytes, title, dir, std::move(media));
}
bool KmlPlayer::LoadMacro(const std::filesystem::path& dir, std::span<const uint8_t> bytes) {
  KmlMedia set;
  if (!set.ReadMacro(dir, bytes, machine.error)) return false;
  auto data = ReadAtariAsset(dir, set.bank.empty() ? "empty.kml" : set.bank);
  if (data.empty()) {
    machine.error = "Missing KML bank in macro";
    return false;
  }
  auto title = std::filesystem::path(set.bank).stem().string();
  for (char& c : title) c = char(std::toupper(static_cast<unsigned char>(c)));
  return Load(data, title.empty() ? "Empty" : title, dir, std::move(set));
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
                     KmlMedia media) {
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
  auto wav = ReadAtariAsset(dir, media.waves.empty() ? "demo.wav" : media.waves);
  if (!media.palettes.empty() && pal.size() != 19488) {
    machine.error = "Invalid " + media.palettes;
    return false;
  }
  if (!media.waves.empty() && wav.size() != 2400) {
    machine.error = "Invalid " + media.waves;
    return false;
  }
  imported_patterns_ = std::move(defs);
  machine.bank = std::move(bank);
  media_ = std::move(media);
  media_pending_ = true;
  sequence_time_ = 0;
  sequence_event_ = 0;
  sequence_running_ = false;
  Stop();
  canvas.Reset();
  machine.system = {160, 100, 0, 0, 0, 24, 0, 160, 100, 6, 1, 15, 0, 4, -1, -1, -1, 0, 5, 3000, -1024, 1};
  machine.system[50] = 500;
  name = std::move(title);
  asset_dir_ = dir;
  last_program_ = 0;
  RefreshBindings();
  for (int i = 0; i < 200; ++i)
    for (int c = 0; c < 16; ++c)
      palettes_[i][c] =
          pal.size() == 19488 ? Colour(Word(pal, 32 * i + 2 * c)) : PaletteSettings{}.colours[c];
  for (int i = 0; i < 9; ++i)
    for (int c = 0; c < 16; ++c)
      colour_channels_[i][c] =
          pal.size() == 19488 ? Colour(Word(pal, 19200 + 32 * i + 2 * c)) : palettes_[0][c];
  channel_on_ = {};
  current_palette_ = 0;
  locked_ = false;

  for (int i = 0; i < 8; ++i) {
    size_t off = wav.size() >= 32 && Word(wav, i * 4) == 0 ? Word(wav, i * 4 + 2) : wav.size();
    for (int j = 0; j < 256; ++j)
      waves_[i][j] =
          off + 256 <= wav.size() ? int8_t(wav[off + j]) : int8_t(127 * std::sin(j * std::numbers::pi / 128));
  }
  fx_ = 0;
  sym_[0] = sym_[1] = 1;
  cursors_[0][0] = cursors_[0][1] = 1;
  cursors_[1][0] = 0;
  maps_ = {};
  traces_ = {};
  ticks_ = 0;
  global_ = map_ = 0;
  for (auto& t : traces_) {
    t.osc[0].phase = 3;
    t.osc[1].phase = 4;
    t.osc[4].phase = 120;
    t.osc[5].phase = 85;
    t.osc[8].phase = 8;
    t.osc[9].phase = 15;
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
  bindings.clear();
  for (auto bind : Keyboard()) {
    int key = KeySlot(bind.scan);
    bind.program = machine.bank.keys[key];
    bind.channel = machine.bank.channels[key];
    if (bind.program >= 0) bindings.push_back(std::move(bind));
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
  machine.Stop();
  midi_.Close();
  sequence_running_ = false;
  starfield_ = false;
  stars_.clear();
  for (auto& t : traces_) {
    t.on = 0;
    t.points.clear();
  }
}
void KmlPlayer::Unload() {
  Stop();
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
  machine.Tick(*this);
  if (macro_pending_) {
    macro_pending_ = false;
    if (!media_.next.empty()) {
      auto next = ReadAtariAsset(asset_dir_, media_.next);
      if (!LoadMacro(asset_dir_, next)) machine.Stop();
    }
  }
  Effects();
  ++ticks_;
}
void KmlPlayer::Plot(int x, int y, int colour) {
  auto copy = [](int x, int y, int i) {
    if (i & 4) {
      std::swap(x, y);
      x += 60;
      y -= 60;
    }
    return SDL_Point{(i & 1) ? 319 - x : x, (i & 2) ? 199 - y : y};
  };
  for (int i = 0; i < 8; ++i)
    if (((fx_ & 1) ? sym_[0] : 1) & (1 << i)) {
      auto p = copy(x, y, i);
      if ((fx_ & 2) && p.x >= 0 && p.x < 320 && p.y >= 0 && p.y < 200) {
        auto it = maps_[map_].find(p.y * 320 + p.x);
        if (it != maps_[map_].end()) p = it->second;
      }
      auto post = [&](int x, int y) {
        for (int j = 0; j < 8; ++j)
          if (((fx_ & 32) ? sym_[1] : 1) & (1 << j)) {
            auto q = copy(x, y, j);
            canvas.Draw(PLOT, {q.x, q.y, colour});
          }
      };
      auto paint = [&](int x, int y) {
        if (fx_ & 8) {
          y = (y >> 1) + ((5 * x) >> 4);
          x >>= 1;
        }
        if (fx_ & 16) {
          for (auto rect : media_.globals[global_].windows)
            post(rect.x + x * rect.w / 319, rect.y + y * rect.h / 199);
        } else
          post(x, y);
      };
      if (fx_ & 4) {
        if (p.x < 60 || p.x >= 260) continue;
        int u = p.x - 60, v = p.y;
        if (cube_ & 4) paint((u + v + 120) >> 1, ((v >> 1) + 100 - (u >> 1)) >> 1);
        if (cube_ & 1) paint((u + 120) >> 1, (v + 100 + (u >> 1)) >> 1);
        if (cube_ & 2) paint((u + 320) >> 1, (v + 200 - (u >> 1)) >> 1);
      } else
        paint(p.x, p.y);
    }
}
void KmlPlayer::AddStar() {
  if (stars_.size() >= 1024) stars_.pop_front();
  auto& s = machine.system;
  auto coord = [&](int pos, int range) { return pos == -1 ? int(random_() % range) - range / 2 : pos; };
  stars_.push_back(
      {coord(s[14], 640), coord(s[15], 400), s[16] == -1 ? int(random_() % 2000) : s[16], 0, {}});
}
void KmlPlayer::Effects() {
  auto& s = machine.system;
  if (starfield_ && ticks_ % std::max(1, int(s[18])) == 0) AddStar();
  s[17] = int16_t((s[17] + s[6]) & 255);
  double sn = std::sin(s[17] * std::numbers::pi / 128), cs = std::cos(s[17] * std::numbers::pi / 128);
  for (auto it = stars_.begin(); it != stars_.end();) {
    auto& star = *it;
    star.x += s[3];
    star.y += s[4];
    star.z += s[5];
    double depth = s[20], z = depth - star.z;
    int dx = star.x - s[7], dy = star.y - s[8];
    int x = 160 + int((s[7] + dx * cs - dy * sn) * (z ? depth / z : 0)),
        y = 100 + int((s[8] + dx * sn + dy * cs) * (z ? depth / z : 0));
    if (++star.age > 4096 || star.z < std::min(0, int(s[20])) || star.z > std::max(2000, int(s[19]))) {
      it = stars_.erase(it);
      continue;
    }
    star.trail.push_back({x, y});
    while (star.trail.size() > size_t(1 + std::clamp<int>(s[9], 0, 7))) star.trail.pop_front();
    ++it;
  }
  for (auto& t : traces_)
    if (t.on) {
      int values[10]{};
      for (int i = 0; i < 10; ++i) {
        auto& o = t.osc[i];
        values[i] = o.wave < 1 ? o.phase : waves_[(o.wave - 1) & 7][o.phase & 255] * o.amplitude / 128;
        if (o.wave > 0) o.phase = (o.phase + o.speed) & 255;
      }
      t.x = (t.x + values[0]) & 255;
      t.y = (t.y + values[1]) & 255;
      t.points.push_back(
          {160 + values[6] + waves_[(t.xwave - 1) & 7][(t.x + values[2]) & 255] * values[4] / 128,
           100 + values[7] + waves_[(t.ywave - 1) & 7][(t.y + values[3]) & 255] * values[5] / 128});
      while (t.points.size() > size_t(std::clamp(2 + std::abs(values[8]), 2, 256))) t.points.pop_front();
      t.colour = values[9] & 15;
    }
}
void KmlPlayer::DrawEffects(SDL_Renderer* r, int w, int h, const PaletteColours& pal) {
  auto draw = [&](const std::deque<SDL_Point>& points, int colour, bool lines, int mask) {
    auto c = pal[colour & 15];
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
    for (int j = 0; j < 8; ++j)
      if (mask & (1 << j)) {
        SDL_FPoint last{};
        bool first = true;
        for (auto p : points) {
          auto q = SymmetryCopy({p.x * w / 320.f, p.y * h / 200.f, 1, 1}, float(w), float(h), j);
          if (lines && !first)
            SDL_RenderLine(r, last.x, last.y, q.x, q.y);
          else
            SDL_RenderPoint(r, q.x, q.y);
          last = {q.x, q.y};
          first = false;
        }
      }
  };
  for (const auto& t : traces_)
    if (t.on) draw(t.points, t.colour, t.laser, (fx_ & (1 | 32)) ? sym_[fx_ & 32 ? 1 : 0] : 1);
  auto& s = machine.system;
  int low = std::min(s[10], s[11]), range = std::abs(int(s[10]) - s[11]) + 1;
  for (const auto& star : stars_) {
    int phase = star.age / std::max(1, int(s[13]));
    int colour =
        s[12] && range > 1 ? range - 1 - std::abs(phase % (2 * range - 2) - (range - 1)) : phase % range;
    draw(star.trail, low + colour, true, 1);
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
      Patterns::Visit(*patterns_, ui_->effect, [&](auto& bank) { bank.SelectSlot(sys[21] - 1); });
      patterns_->Start(ui_->effect, a / 319.f, b / 199.f, now_, ui_->delay_ticks * .02);
      break;
    }
    case CURSOR:
      if (a == 1 || a == 2)
        for (int i = 0; i < 3; ++i) cursors_[a - 1][i] = v[i + 1] & 1;
      break;
    case SECONDARY:
      for (int i = 0; i < 3; ++i) secondary_[i] = v[i] & 1;
      break;
    case FXENABLE:
      fx_ = a & 63;
      break;
    case FXSTATE:
      v[0] = fx_;
      return 1;
    case SYM:
      sym_[a & 1] = b & 255;
      break;
    case PSTATE:
      v[0] = sym_[0];
      v[1] = sym_[1];
      return 3;
    case FULL_WHAMMY:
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
      AddStar();
      break;
    case SCOPE:
      for (int i = 0; i < 2; ++i)
        if (v[i] >= 0) {
          traces_[i].on = v[i] & 1;
          if (!traces_[i].on) traces_[i].points.clear();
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
    case COLOUR:
      trace.osc[int(op) - int(XSWEEP)] = {b, c, v[3], v[4]};
      break;
    case USER_WAVE:
      v[2] = waves_[(a - 1) & 7][b & 255];
      return 4;
    case MWAVE:
      waves_[(a - 1) & 7][b & 255] = int8_t(c);
      break;
    case GATE:
      for (auto& t : traces_)
        for (auto& o : t.osc)
          if (o.wave == a) o.phase = 0;
      break;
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
      canvas.Display(a);
      if (!locked_ && a >= 0 && a < 200) {
        current_palette_ = a;
        pal = palettes_[a];
      }
      break;
    case LOGICAL_SCREEN:
      canvas.Select(a);
      break;
    case SNAPSHOT:
      canvas.Snapshot(a, b != 0);
      if (a >= 0 && a < 200) palettes_[a] = pal;
      break;
    case PICTURE:
      canvas.Picture(a, b != 0);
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
    case MORPH: {
      if (a < 0 || a > 16 || b < 0 || b > 16 || c < 0 || c >= 256 || v[3] < 0 || v[3] >= 256) break;
      int old = canvas.logical();
      canvas.Select(c);
      std::vector<uint8_t> source(64000), image(64000);
      for (int i = 0; i < 64000; ++i) source[i] = canvas.Peek(i % 320, i / 320);
      canvas.Select(old);
      int n = std::min(v[4], 256 - v[3]);
      auto mapped = [&](int id, int i) {
        if (id) {
          auto it = maps_[id - 1].find(i);
          if (it != maps_[id - 1].end()) return it->second;
        }
        return SDL_Point{i % 320, i / 320};
      };
      for (int frame = 0; frame < n; ++frame) {
        std::fill(image.begin(), image.end(), 0);
        for (int i = 0; i < 64000; ++i) {
          auto from = mapped(a, i), to = mapped(b, i);
          int x = from.x + (to.x - from.x) * frame / std::max(1, n - 1),
              y = from.y + (to.y - from.y) * frame / std::max(1, n - 1);
          if (x >= 0 && x < 320 && y >= 0 && y < 200) image[y * 320 + x] = source[i];
        }
        canvas.Image(v[3] + frame, image, false);
      }
      break;
    }
    case SMART_BOMB_VSEQ:
      media_.stash.clear();
      media_.sequence.clear();
      sequence_running_ = false;
      maps_ = {};
      canvas.Display(-1);
      canvas.Select(-1);
      canvas.Picture(-1, false);
      break;
    case MACRO_LOAD:
      macro_pending_ = true;
      break;
    case UNPACK: {
      KmlPicture pic;
      if (media_.Unpack(a, pic)) {
        canvas.Image(b, pic.pixels, c != 0);
        if (b >= 0 && b < 200) palettes_[b] = pic.palette;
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
      return midi_.Command(op, v);
  }
  return 0;
}
}  // namespace trip_native

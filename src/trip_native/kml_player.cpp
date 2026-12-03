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
  if (!in || in.tellg() != 8916) {
    machine.error = "Expected an 8916-byte KML bank";
    return false;
  }
  std::vector<uint8_t> data(8916);
  in.seekg(0);
  if (!in.read(reinterpret_cast<char*>(data.data()), data.size())) {
    machine.error = "Could not read KML bank";
    return false;
  }
  auto title = path.stem().u8string();
  return Load(data, std::string(title.begin(), title.end()), path.parent_path());
}
bool KmlPlayer::LoadExample(int index) {
  if (index < 0 || index >= std::size(examples)) return false;
  auto data = ReadAtariAsset(directory, Lower(examples[index]) + ".kml");
  if (data.empty()) {
    machine.error = "Original Trip-A-Tron data unavailable";
    return false;
  }
  return Load(data, examples[index], directory);
}
bool KmlPlayer::Load(std::span<const uint8_t> bytes, std::string title, const std::filesystem::path& dir) {
  if (!machine.bank.Decode(bytes, machine.error)) return false;
  Stop();
  canvas.Reset();
  machine.system = {};
  machine.system[20] = -1024;
  machine.system[21] = 1;
  machine.system[14] = machine.system[15] = -1;
  machine.system[16] = 800;
  machine.system[18] = 2;
  machine.system[19] = 2000;
  machine.system[10] = 1;
  machine.system[11] = 15;
  machine.system[13] = 8;
  name = std::move(title);
  asset_dir_ = dir;
  bindings.clear();
  bool listed[100]{};
  for (int sc = 1; sc < SDL_SCANCODE_COUNT; ++sc) {
    int st = input::StScancode(SDL_Scancode(sc)), key = st < int(std::size(keyIndex)) ? keyIndex[st] : -1;
    if (key < 0 || listed[key] || machine.bank.keys[key] < 0) continue;
    bindings.push_back({SDL_Scancode(sc), machine.bank.keys[key], machine.bank.channels[key],
                        SDL_GetScancodeName(SDL_Scancode(sc))});
    listed[key] = true;
  }
  std::sort(bindings.begin(), bindings.end(), [](auto& a, auto& b) {
    return keyIndex[input::StScancode(a.scan)] < keyIndex[input::StScancode(b.scan)];
  });
  auto asset = [&](const char* n) {
    auto data = ReadAtariAsset(dir, n);
    if (data.empty() && directory != dir) data = ReadAtariAsset(directory, n);
    return data;
  };
  auto pal = asset("demo.pal");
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
  auto wav = asset("demo.wav");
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
  next_macro_ = Lower(name) == "demo1" ? "demo2" : Lower(name) == "demo2" ? "demo1" : "";
  return true;
}
bool KmlPlayer::Trigger(SDL_Scancode scan) {
  int st = input::StScancode(scan);
  if (name.empty() || st >= int(std::size(keyIndex)) || keyIndex[st] < 0) return false;
  int key = keyIndex[st];
  if (machine.bank.keys[key] < 0) return false;
  machine.error.clear();
  machine.Start(machine.bank.keys[key], machine.bank.channels[key]);
  return true;
}
void KmlPlayer::Trigger(const KmlBinding& binding) {
  machine.error.clear();
  machine.Start(binding.program, binding.channel);
}
void KmlPlayer::Stop() {
  machine.Stop();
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
  machine.Tick(*this);
  if (macro_pending_) {
    macro_pending_ = false;
    if (!next_macro_.empty()) {
      auto target = next_macro_;
      auto data = ReadAtariAsset(asset_dir_, target + ".kml");
      if (!data.empty()) Load(data, target == "demo1" ? "DEMO1" : "DEMO2", asset_dir_);
    }
  }
  Effects();
  ++ticks_;
}
void KmlPlayer::Plot(int x, int y, int colour) {
  auto& s = machine.system;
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
      if (fx_ & 16) {
        p.x = 160 + (p.x - 160) * s[22] / 100;
        p.y = 100 + (p.y - 100) * s[23] / 100;
      }
      auto paint = [&](int x, int y) {
        for (int j = 0; j < 8; ++j)
          if (((fx_ & 32) ? sym_[1] : 1) & (1 << j)) {
            auto q = copy(x, y, j);
            canvas.Draw(PLOT, {q.x, q.y, colour});
          }
      };
      if (fx_ & 4) {
        int u = p.x / 4, v = p.y / 4;
        if (cube_ & 4) paint(160 + u - v, 25 + (u + v) / 2);
        if (cube_ & 1) paint(110 + u, 50 + v + u / 2);
        if (cube_ & 2) paint(190 - u, 50 + v + u / 2);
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
      line_length_ = a;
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
      maps_ = {};
      canvas.Display(-1);
      canvas.Select(-1);
      canvas.Picture(-1, false);
      break;
    case MACRO_LOAD:
      macro_pending_ = true;
      break;
    case GFORCE:
      v[0] = force_[channel];
      return 1;
    default:
      return -1;
  }
  return 0;
}
}  // namespace trip_native

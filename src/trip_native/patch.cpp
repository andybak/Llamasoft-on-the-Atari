#include "patch.h"
#include "controls.h"
#include "atari_patterns.h"

#ifdef __APPLE__
#include "mac_ui.h"
#include <sstream>
#else
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <objbase.h>
#endif
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>

namespace trip_native {
namespace fs = std::filesystem;

bool HasExtension(const fs::path& path, const char* extension) {
  const auto utf8 = path.extension().u8string();
  return SDL_strcasecmp(reinterpret_cast<const char*>(utf8.c_str()), extension) == 0;
}

#ifdef _WIN32
std::future<PatchSelection> ChoosePatchFile(SDL_Window* window, bool save, fs::path initial, bool wave_bank) {
  auto hwnd = static_cast<HWND>(
      SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
  return std::async(std::launch::async, [hwnd, save, wave_bank, initial = std::move(initial)] {
    auto com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    std::wstring name =
        initial.empty() && save ? (wave_bank ? L"Untitled.wav" : L"Untitled.tripatch") : initial.wstring();
    name.resize(32768, wchar_t(0));
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = hwnd;
    dialog.lpstrFile = name.data();
    dialog.nMaxFile = static_cast<DWORD>(name.size());
    dialog.lpstrFilter = save ? L"Trip-A-Tron patches (*.tripatch)\0*.tripatch\0"
                              : L"Trip-A-Tron patches and Atari banks\0*.tripatch;*.pat;*.kml;*.ewe\0KML scripts and macro sets\0*.kml;*.ewe\0All files\0*.*\0";
    dialog.lpstrDefExt = L"tripatch";
    if (wave_bank) {
      dialog.lpstrTitle = save ? L"Save Atari wave bank" : L"Open Atari wave bank";
      dialog.lpstrFilter = L"Trip-A-Tron Atari wave banks (*.wav)\0*.wav\0";
      dialog.lpstrDefExt = L"wav";
    }
    dialog.Flags =
        OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    bool accepted = save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog);
    bool failed = !accepted && CommDlgExtendedError() != 0;
    if (SUCCEEDED(com)) CoUninitialize();
    return PatchSelection{accepted ? fs::path(name.c_str()) : fs::path{}, failed};
  });
}
#endif

bool WriteBankFile(const fs::path& path, std::span<const uint8_t> bytes) {
#ifdef __APPLE__
  return WriteMacFile(path, {reinterpret_cast<const char*>(bytes.data()), bytes.size()});
#else
  wchar_t temp[MAX_PATH];
  auto dir = path.has_parent_path() ? path.parent_path() : fs::path(L".");
  if (!GetTempFileNameW(dir.c_str(), L"tat", 0, temp)) return false;
  std::ofstream out(fs::path(temp), std::ios::binary);
  out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
  out.close();
  if (out && MoveFileExW(temp, path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
  DeleteFileW(temp);
  return false;
#endif
}

namespace {
void WritePattern(std::ostream& out, const ExpandorPattern& patterns) {
  out << patterns.expandor_lifetime << ' ' << patterns.expandor.size() << '\n';
  for (auto p : patterns.expandor)
    out << p.dx << ' ' << p.dy << ' ' << p.vx << ' ' << p.vy << ' ' << p.colour << ' ' << p.width << ' '
        << p.height << '\n';
  out << patterns.expandor_radius << '\n';
}

bool ReadPattern(std::istream& file, ExpandorPattern& loaded, int version) {
  if (version >= 2 && (!(file >> loaded.expandor_lifetime) || loaded.expandor_lifetime < 1 ||
                       loaded.expandor_lifetime > Patterns::kMaxExpandorLifetime))
    return false;
  if (version >= 8) {
    int point_count;
    if (!(file >> point_count) || point_count < 0 || point_count > Patterns::kMaxExpandorPoints) return false;
    loaded.expandor.resize(point_count);
  }
  for (auto& p : loaded.expandor) {
    if (!(file >> p.dx >> p.dy >> p.vx >> p.vy >> p.colour) ||
        !(std::abs(p.dx) <= kMaxPatternRadius && std::abs(p.dy) <= kMaxPatternRadius &&
          std::abs(p.vx) <= 13 && std::abs(p.vy) <= 13) ||
        p.colour < 0 || p.colour > 15)
      return false;
    if (version >= 10 && (!(file >> p.width >> p.height) ||
                          !(p.width >= 1 && p.width <= 8 && p.height >= 1 && p.height <= 100)))
      return false;
  }
  if (version >= 10 && (!(file >> loaded.expandor_radius) || loaded.expandor_radius < 6 ||
                        loaded.expandor_radius > kMaxPatternRadius))
    return false;
  for (const auto& p : loaded.expandor)
    if (std::abs(p.dx) > loaded.expandor_radius || std::abs(p.dy) > loaded.expandor_radius) return false;
  return true;
}

void WritePattern(std::ostream& out, const DecayPattern& patterns) {
  out << patterns.decay_levels << ' ' << patterns.decay.size() << '\n';
  for (auto p : patterns.decay)
    out << p.level << ' ' << p.dx << ' ' << p.dy << ' ' << p.width << ' ' << p.height << ' ' << p.colour
        << '\n';
  out << patterns.decay_radius << '\n';
}

bool ReadPattern(std::istream& file, DecayPattern& loaded, int version) {
  if (version >= 3 && (!(file >> loaded.decay_levels) || loaded.decay_levels < 1 ||
                       loaded.decay_levels > Patterns::kMaxDecayLevels))
    return false;
  int count;
  if (!(file >> count) || count < 0) return false;
  const int max_span = version >= 10 ? 2 * kMaxPatternRadius + 1 : 19;
  if (count > max_span * max_span * loaded.decay_levels) return false;
  loaded.decay.resize(count);
  for (auto& p : loaded.decay) {
    if (!(file >> p.level >> p.dx >> p.dy >> p.width >> p.height >> p.colour) || p.level < 0 ||
        p.level >= loaded.decay_levels ||
        !(std::abs(p.dx) <= kMaxPatternRadius && std::abs(p.dy) <= kMaxPatternRadius && p.width > 0 &&
          p.width <= 8 && p.height > 0 && p.height <= 100) ||
        p.colour < 0 || p.colour > 15)
      return false;
  }
  if (version >= 10 &&
      (!(file >> loaded.decay_radius) || loaded.decay_radius < 9 || loaded.decay_radius > kMaxPatternRadius))
    return false;
  const int span = loaded.decay_radius * 2 + 1;
  if (count > span * span * loaded.decay_levels) return false;
  for (const auto& p : loaded.decay)
    if (std::abs(p.dx) > loaded.decay_radius || std::abs(p.dy) > loaded.decay_radius) return false;
  return true;
}

void WritePattern(std::ostream& out, const LineDefinition& patterns) {
  out << patterns.line.length << ' ' << patterns.line.trailback;
  for (int colour : patterns.line.mask) out << ' ' << colour;
  out << '\n';
}

bool ReadPattern(std::istream& file, LineDefinition& loaded, int version) {
  if (version >= 4) {
    if (!(file >> loaded.line.length >> loaded.line.trailback) || loaded.line.length < 1 ||
        loaded.line.length > LinePattern::kMaxLength || loaded.line.trailback < 0 ||
        loaded.line.trailback > LinePattern::kMaxTrailback)
      return false;
    for (auto& colour : loaded.line.mask)
      if (!(file >> colour) || colour < -1 || colour > 15) return false;
  }
  return true;
}

template <class T>
void WriteBank(std::ostream& out, const PatternBank<T>& bank) {
  out << bank.Count() << ' ' << bank.selected << '\n';
  for (int i = 0; i < bank.Count(); ++i)
    if (i != bank.selected) WritePattern(out, *bank.slots[i]);
}

template <class T>
bool ReadBank(std::istream& file, PatternBank<T>& bank, int version) {
  int count, selected;
  if (!(file >> count >> selected) || count < 1 || count > kPatternSlots || selected < 0 || selected >= count)
    return false;
  bank.slots.resize(count);
  bank.selected = selected;
  for (int i = 0; i < count; ++i) {
    if (i == selected) continue;
    auto slot = std::make_shared<T>();
    if (!ReadPattern(file, *slot, version)) return false;
    bank.slots[i] = std::move(slot);
  }
  return true;
}
}  // namespace

bool SavePatch(const fs::path& path, const Controls& ui, const Patterns& patterns,
               const PalettePhases& phases) {
  if (HasExtension(path, ".pat")) return false;
#ifdef __APPLE__
  std::ostringstream out;
#else
  wchar_t temporary[MAX_PATH];
  if (!GetTempFileNameW(path.parent_path().c_str(), L"tat", 0, temporary)) return false;
  std::ofstream out{fs::path(temporary)};
#endif
  out.imbue(std::locale::classic());
  out << std::setprecision(std::numeric_limits<double>::max_digits10) << "Trip-A-Tron 12\n"
      << static_cast<int>(ui.effect) << ' ' << ui.mirror << ' ' << ui.delay_ticks << '\n'
      << ui.cycle << '\n';
  for (std::size_t i = 0; i < ui.palette.ranges.size(); ++i) {
    const auto& range = ui.palette.ranges[i];
    out << range.first << ' ' << range.last << ' ' << range.speed << ' ' << range.direction << ' '
        << range.running << ' ' << range.Wrap(phases[i]) << '\n';
  }
  for (auto c : ui.palette.colours) out << +c.r << ' ' << +c.g << ' ' << +c.b << '\n';
  WritePattern(out, static_cast<const ExpandorPattern&>(patterns));
  WritePattern(out, static_cast<const DecayPattern&>(patterns));
  WritePattern(out, static_cast<const LineDefinition&>(patterns));
  out << ui.timing.enabled << ' ' << ui.timing.on_ticks << ' ' << ui.timing.off_ticks << '\n';
  out << ui.symmetry_mask << '\n';
  WriteBank(out, static_cast<const DecayBank&>(patterns));
  WriteBank(out, static_cast<const ExpandorBank&>(patterns));
  WriteBank(out, static_cast<const LineBank&>(patterns));
  for (auto shape : ui.dot_shapes) out << int(shape) << ' ';
  out << '\n';
  for (int value : ui.dot_sizes) out << value << ' ';
  out << '\n';
  for (int value : ui.dot_softness) out << value << ' ';
  out << '\n';
#ifdef __APPLE__
  return out && WriteMacFile(path, out.str());
#else
  out.close();
  if (out && MoveFileExW(temporary, path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    return true;
  DeleteFileW(temporary);
  return false;
#endif
}

bool LoadPatch(const fs::path& path, Controls& ui, Patterns& patterns, PalettePhases& phases) {
  if (HasExtension(path, ".pat")) {
    if (!LoadAtariPatterns(path, patterns)) return false;
    patterns.Clear();
    ui.ResetHistory();
    return true;
  }
  std::error_code ec;
  if (fs::file_size(path, ec) > 64 * 1024 * 1024 || ec) return false;
  std::ifstream file(path);
  file.imbue(std::locale::classic());
  std::string magic;
  int version, delay, effect;
  bool mirror, cycle = true;
  PalettePhases new_phases{};
  PaletteSettings palette;
  if (!(file >> magic >> version >> effect >> mirror >> delay) || magic != "Trip-A-Tron" || version < 1 ||
      version > 12 || effect < 0 || effect > (version < 4 ? 1 : 2) || delay < 1 || delay > 12)
    return false;
  if (version >= 5 && !(file >> cycle)) return false;
  const std::size_t range_count = version >= 5 ? palette.ranges.size() : 1;
  for (std::size_t i = 0; i < range_count; ++i) {
    auto& r = palette.ranges[i];
    auto& phase = new_phases[i];
    if (!(file >> r.first >> r.last >> r.speed >> r.direction >> r.running >> phase) || r.first < 1 ||
        r.last > 15 || r.first > r.last || r.speed < 1 || r.speed > 24 ||
        (r.direction != 1 && r.direction != -1) || !std::isfinite(phase) || phase < 0 || phase >= r.Length())
      return false;
    if (version < 5) {
      cycle = r.running;
      r.running = true;
    }
  }
  for (auto& c : palette.colours) {
    int r, g, b;
    if (!(file >> r >> g >> b) || r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255) return false;
    c = {Uint8(r), Uint8(g), Uint8(b), 255};
  }
  Patterns loaded;
  if (!ReadPattern(file, static_cast<ExpandorPattern&>(loaded), version) ||
      !ReadPattern(file, static_cast<DecayPattern&>(loaded), version) ||
      !ReadPattern(file, static_cast<LineDefinition&>(loaded), version))
    return false;
  StrokeTiming timing;
  if (version >= 6 && (!(file >> timing.enabled >> timing.on_ticks >> timing.off_ticks) ||
                       timing.on_ticks < 0 || timing.on_ticks > StrokeTiming::kMaxTicks ||
                       timing.off_ticks < 0 || timing.off_ticks > StrokeTiming::kMaxTicks))
    return false;
  int symmetry_mask = kFourWay;
  if (version >= 7 && (!(file >> symmetry_mask) || symmetry_mask < 0 || symmetry_mask > 255)) return false;
  if (version >= 9 && (!ReadBank(file, static_cast<DecayBank&>(loaded), version) ||
                       !ReadBank(file, static_cast<ExpandorBank&>(loaded), version) ||
                       !ReadBank(file, static_cast<LineBank&>(loaded), version)))
    return false;
  std::array<DotShape, 6> shapes{};
  if (version >= 11)
    for (auto& shape : shapes) {
      int value;
      if (!(file >> value) || value < 0 || value > 2) return false;
      shape = DotShape(value);
    }
  std::array<int, 6> sizes{1, 1, 1, 1, 1, 1}, softness{100, 100, 100, 100, 100, 100};
  if (version >= 12) {
    for (auto& size : sizes)
      if (!(file >> size) || size < 1 || size > 16) return false;
    for (auto& value : softness)
      if (!(file >> value) || value < 0 || value > 100) return false;
  }
  file >> std::ws;
  if (!file.eof() || file.bad()) return false;
  patterns = std::move(loaded);
  ui.palette = palette;
  ui.timing = timing;
  ui.effect = static_cast<Effect>(effect);
  ui.mirror = mirror;
  ui.symmetry_mask = symmetry_mask;
  ui.dot_shapes = shapes;
  ui.dot_sizes = sizes;
  ui.dot_softness = softness;
  ui.delay_ticks = delay;
  ui.cycle = cycle;

  phases = new_phases;
  ui.ResetHistory();
  return true;
}
}  // namespace trip_native

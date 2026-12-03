#include "patch.h"
#include "controls.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <objbase.h>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>

namespace trip_native {
namespace fs = std::filesystem;

std::future<PatchSelection> ChoosePatchFile(SDL_Window* window, bool save, fs::path initial) {
  auto hwnd = static_cast<HWND>(
      SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
  return std::async(std::launch::async, [hwnd, save, initial = std::move(initial)] {
    auto com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    std::wstring name = initial.empty() && save ? L"Untitled.tripatch" : initial.wstring();
    name.resize(32768, wchar_t(0));
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = hwnd;
    dialog.lpstrFile = name.data();
    dialog.nMaxFile = static_cast<DWORD>(name.size());
    dialog.lpstrFilter = L"Trip-A-Tron patches (*.tripatch)\0*.tripatch\0All files\0*.*\0";
    dialog.lpstrDefExt = L"tripatch";
    dialog.Flags =
        OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    bool accepted = save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog);
    bool failed = !accepted && CommDlgExtendedError() != 0;
    if (SUCCEEDED(com)) CoUninitialize();
    return PatchSelection{accepted ? fs::path(name.c_str()) : fs::path{}, failed};
  });
}

namespace {
void WritePattern(std::ostream& out, const ExpandorPattern& patterns) {
  out << patterns.expandor_lifetime << ' ' << patterns.expandor.size() << '\n';
  for (auto p : patterns.expandor)
    out << p.dx << ' ' << p.dy << ' ' << p.vx << ' ' << p.vy << ' ' << p.colour << '\n';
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
        !(std::abs(p.dx) <= 6 && std::abs(p.dy) <= 6 && std::abs(p.vx) <= 13 && std::abs(p.vy) <= 13) ||
        p.colour < 0 || p.colour > 15)
      return false;
  }
  return true;
}

void WritePattern(std::ostream& out, const DecayPattern& patterns) {
  out << patterns.decay_levels << ' ' << patterns.decay.size() << '\n';
  for (auto p : patterns.decay)
    out << p.level << ' ' << p.dx << ' ' << p.dy << ' ' << p.width << ' ' << p.height << ' ' << p.colour
        << '\n';
}

bool ReadPattern(std::istream& file, DecayPattern& loaded, int version) {
  if (version >= 3 && (!(file >> loaded.decay_levels) || loaded.decay_levels < 1 ||
                       loaded.decay_levels > Patterns::kMaxDecayLevels))
    return false;
  int count;
  if (!(file >> count) || count < 0 || count > 19 * 19 * loaded.decay_levels) return false;
  loaded.decay.resize(count);
  for (auto& p : loaded.decay) {
    if (!(file >> p.level >> p.dx >> p.dy >> p.width >> p.height >> p.colour) || p.level < 0 ||
        p.level >= loaded.decay_levels ||
        !(std::abs(p.dx) <= 9 && std::abs(p.dy) <= 9 && p.width > 0 && p.width <= 8 && p.height > 0 &&
          p.height <= 100) ||
        p.colour < 0 || p.colour > 15)
      return false;
  }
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
  wchar_t temporary[MAX_PATH];
  if (!GetTempFileNameW(path.parent_path().c_str(), L"tat", 0, temporary)) return false;
  std::ofstream out{fs::path(temporary)};
  out.imbue(std::locale::classic());
  out << std::setprecision(std::numeric_limits<double>::max_digits10) << "Trip-A-Tron 9\n"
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
  out.close();
  if (out && MoveFileExW(temporary, path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    return true;
  DeleteFileW(temporary);
  return false;
}

bool LoadPatch(const fs::path& path, Controls& ui, Patterns& patterns, PalettePhases& phases) {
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
      version > 9 || effect < 0 || effect > (version < 4 ? 1 : 2) || delay < 1 || delay > 12)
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
  file >> std::ws;
  if (!file.eof() || file.bad()) return false;
  patterns = std::move(loaded);
  ui.palette = palette;
  ui.timing = timing;
  ui.effect = static_cast<Effect>(effect);
  ui.mirror = mirror;
  ui.symmetry_mask = symmetry_mask;
  ui.delay_ticks = delay;
  ui.cycle = cycle;

  phases = new_phases;
  ui.ResetHistory();
  return true;
}
}  // namespace trip_native

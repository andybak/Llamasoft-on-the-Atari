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

bool SavePatch(const fs::path& path, const Controls& ui, const Patterns& patterns, double phase) {
  wchar_t temporary[MAX_PATH];
  if (!GetTempFileNameW(path.parent_path().c_str(), L"tat", 0, temporary)) return false;
  std::ofstream out{fs::path(temporary)};
  out.imbue(std::locale::classic());
  out << std::setprecision(std::numeric_limits<double>::max_digits10) << "Trip-A-Tron 4\n"
      << static_cast<int>(ui.effect) << ' ' << ui.mirror << ' ' << ui.delay_ticks << '\n'
      << ui.palette.first << ' ' << ui.palette.last << ' ' << ui.palette.speed << ' ' << ui.direction << ' '
      << ui.cycle << ' ' << std::fmod(phase, ui.palette.Length()) << '\n';
  for (auto c : ui.palette.colours) out << +c.r << ' ' << +c.g << ' ' << +c.b << '\n';
  out << patterns.expandor_lifetime << '\n';
  for (auto p : patterns.expandor)
    out << p.dx << ' ' << p.dy << ' ' << p.vx << ' ' << p.vy << ' ' << p.colour << '\n';
  out << patterns.decay_levels << ' ' << patterns.decay.size() << '\n';
  for (auto p : patterns.decay)
    out << p.level << ' ' << p.dx << ' ' << p.dy << ' ' << p.width << ' ' << p.height << ' ' << p.colour
        << '\n';
  out << patterns.line.length << ' ' << patterns.line.trailback;
  for (int colour : patterns.line.mask) out << ' ' << colour;
  out << '\n';
  out.close();
  if (out && MoveFileExW(temporary, path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    return true;
  DeleteFileW(temporary);
  return false;
}

bool LoadPatch(const fs::path& path, Controls& ui, Patterns& patterns, double& phase) {
  std::error_code ec;
  if (fs::file_size(path, ec) > 1024 * 1024 || ec) return false;
  std::ifstream file(path);
  file.imbue(std::locale::classic());
  std::string magic;
  int version, delay, direction;
  int effect;
  bool mirror, cycle;
  double new_phase;
  PaletteSettings palette;
  if (!(file >> magic >> version) || magic != "Trip-A-Tron" || (version < 1 || version > 4) ||
      !(file >> effect >> mirror >> delay >> palette.first >> palette.last >> palette.speed >> direction >>
        cycle >> new_phase) ||
      effect < 0 || effect > (version < 4 ? 1 : 2) || delay < 1 || delay > 12 || palette.first < 1 ||
      palette.last > 15 || palette.first > palette.last || palette.speed < 1 || palette.speed > 24 ||
      (direction != 1 && direction != -1) || !std::isfinite(new_phase) || new_phase < 0 ||
      new_phase >= palette.Length())
    return false;
  for (auto& c : palette.colours) {
    int r, g, b;
    if (!(file >> r >> g >> b) || r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255) return false;
    c = {Uint8(r), Uint8(g), Uint8(b), 255};
  }
  Patterns loaded;
  if (version >= 2 && (!(file >> loaded.expandor_lifetime) || loaded.expandor_lifetime < 1 ||
                       loaded.expandor_lifetime > Patterns::kMaxExpandorLifetime))
    return false;
  for (auto& p : loaded.expandor) {
    if (!(file >> p.dx >> p.dy >> p.vx >> p.vy >> p.colour) ||
        !(std::abs(p.dx) <= 6 && std::abs(p.dy) <= 6 && std::abs(p.vx) <= 13 && std::abs(p.vy) <= 13) ||
        p.colour < 0 || p.colour > 15)
      return false;
  }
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
  if (version >= 4) {
    if (!(file >> loaded.line.length >> loaded.line.trailback) || loaded.line.length < 1 ||
        loaded.line.length > LinePattern::kMaxLength || loaded.line.trailback < 0 ||
        loaded.line.trailback > LinePattern::kMaxTrailback)
      return false;
    for (auto& colour : loaded.line.mask)
      if (!(file >> colour) || colour < -1 || colour > 15) return false;
  }
  file >> std::ws;
  if (!file.eof() || file.bad()) return false;
  patterns = std::move(loaded);
  ui.palette = palette;
  ui.effect = static_cast<Effect>(effect);
  ui.mirror = mirror;
  ui.delay_ticks = delay;
  ui.cycle = cycle;
  ui.direction = direction;
  phase = new_phase;
  ui.ResetHistory();
  return true;
}
}  // namespace trip_native

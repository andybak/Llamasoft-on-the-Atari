#include "controls.h"

#ifdef __APPLE__
#include "mac_ui.h"
#else
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#include <algorithm>
#include <cmath>
#include <utility>
#include <cstdio>
#include <chrono>

namespace trip_native {
namespace {
constexpr float dock = 68, side = 248;
constexpr SDL_Color panel_bg{22, 24, 32, 255}, dock_bg{29, 32, 42, 255}, field{13, 15, 22, 255};
constexpr SDL_Color edge{56, 62, 76, 255}, muted{165, 174, 192, 255}, ink{237, 240, 248, 255};
constexpr SDL_Color accent{112, 235, 216, 255}, dim{82, 90, 106, 255};
constexpr SDL_Color points[] = {
    {112, 235, 216, 255}, {244, 150, 184, 255}, {250, 197, 122, 255}, {172, 153, 255, 255}};
constexpr int line_minimum[] = {1, 0, 1};
constexpr int line_maximum[] = {LinePattern::kMaxLength, LinePattern::kMaxTrailback, 12};
constexpr float step_track_width = 150;
enum DockItem { Pattern, Palette, Mirror, Loop, Tools, Scripts, Files, Screen, Count };
constexpr const char* point_actions[] = {"Add", "Duplicate", "Remove", "Rotate"};
SDL_FRect PointAction(float x, int i) {
  constexpr float edges[] = {0, 37, 99, 156, 211};
  return {x + edges[i], 45, edges[i + 1] - edges[i] - 3, 27};
}
bool PointActionEnabled(int i, int count) {
  if (i >= 2) return count > 0;
  return count < Patterns::kMaxExpandorPoints && (i == 0 || count > 0);
}
SDL_FRect RotationButton(float x, float y, int index, int count) {
  const float step = 211.f / count;
  return {x + step * index, y, step - 3, 27};
}
struct PatternTabs {
  int first, count;
  SDL_FRect row;
  float page_button;
  float TabWidth() const { return (row.w - 2 * page_button) / std::max(1, count); }
};
PatternTabs MakeTabs(SDL_FRect grid, int selected, int total, bool decay) {
  const int per_page = decay ? 6 : 4;
  const int first = selected / per_page * per_page;
  const float width = decay ? grid.w : side - 40;
  return {first,
          std::min(total - first, per_page),
          {grid.x + (grid.w - width) / 2, grid.y + grid.h + 8, width, 26},
          !decay && total > per_page ? 20.f : 0.f};
}
struct SymmetryPreset {
  const char* name;
  int mask;
};
constexpr std::array<SymmetryPreset, 6> symmetry_presets{{{"Left / right", 0x03},
                                                          {"Top / bottom", 0x05},
                                                          {"Half-turn", 0x09},
                                                          {"Four-way", kFourWay},
                                                          {"Quarter-turns", 0x69},
                                                          {"Eight-way", 0xff}}};
const char* SymmetryName(int mask) {
  for (const auto& preset : symmetry_presets)
    if (preset.mask == mask) return preset.name;
  return mask == 0 ? "No copies" : mask == 1 ? "Original" : "Custom";
}
SDL_FRect SymmetryTarget(float x, int i) {
  auto rect = SymmetryCopy({144, 39, 24, 24}, 208, 146, i);
  rect.x += x;
  rect.y += 79;
  return rect;
}
SDL_FRect PresetButton(float x, int i) { return {x + (i % 2) * 106, 258.f + (i / 2) * 34, 101, 29}; }
bool Inside(float x, float y, SDL_FRect rect) {
  return x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h;
}
void Colour(SDL_Renderer* r, SDL_Color c) { SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a); }
void Dot(SDL_Renderer* r, float x, float y, int radius, SDL_Color c) {
  Colour(r, c);
  for (int i = -radius; i <= radius; ++i) {
    const float half = std::sqrt(float(radius * radius - i * i));
    SDL_RenderLine(r, x - half, y + i, x + half, y + i);
  }
}

// Rasterise the system UI typeface once at double size for high-density displays.
constexpr int cell = 48, columns = 16, atlas_w = cell * columns, atlas_h = cell * 6;
SDL_Texture* MakeFont(SDL_Renderer* r, std::array<int, 95>& advances) {
#ifdef __APPLE__
  return MakeMacFont(r, advances, cell, columns);
#else
  HDC dc = CreateCompatibleDC(nullptr);
  if (!dc) return nullptr;
  BITMAPINFO info{};
  info.bmiHeader = {sizeof(BITMAPINFOHEADER), atlas_w, -atlas_h, 1, 32, BI_RGB};
  void* pixels = nullptr;
  HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
  HFONT font = CreateFontW(-32, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
  SDL_Texture* texture = nullptr;
  if (bitmap && font) {
    auto old_bitmap = SelectObject(dc, bitmap);
    auto old_font = SelectObject(dc, font);
    PatBlt(dc, 0, 0, atlas_w, atlas_h, BLACKNESS);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    for (int i = 0; i < 95; ++i) {
      wchar_t ch = wchar_t(32 + i);
      SIZE sz{};
      GetTextExtentPoint32W(dc, &ch, 1, &sz);
      advances[i] = sz.cx;
      TextOutW(dc, (i % columns) * cell, (i / columns) * cell, &ch, 1);
    }
    GdiFlush();
    auto* rgba = static_cast<Uint32*>(pixels);
    for (int i = 0; i < atlas_w * atlas_h; ++i) rgba[i] = ((rgba[i] & 255) << 24) | 0xffffff;
    texture = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, atlas_w, atlas_h);
    if (texture) {
      SDL_UpdateTexture(texture, nullptr, pixels, atlas_w * 4);
      SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
      SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
    }
    SelectObject(dc, old_font);
    SelectObject(dc, old_bitmap);
  }
  DeleteObject(font);
  DeleteObject(bitmap);
  DeleteDC(dc);
  return texture;
#endif
}
}  // namespace

Controls::Controls(SDL_Renderer* r) : renderer_(r) {
  if (r) font_ = MakeFont(r, advances_);
}
Controls::~Controls() {
  preview_stop_.request_stop();
  if (font_) SDL_DestroyTexture(font_);
}
void Controls::Text(float x, float y, const char* value, float size, SDL_Color c) {
  if (!font_) {
    Colour(renderer_, c);
    SDL_RenderDebugText(renderer_, x, y, value);
    return;
  }
  SDL_SetTextureColorMod(font_, c.r, c.g, c.b);
  const float scale = size / 32;
  for (; *value; ++value) {
    const int i = *value - 32;
    if (i < 0 || i >= 95) continue;
    SDL_FRect src{float(i % columns * cell), float(i / columns * cell), float(advances_[i]), cell};
    SDL_FRect dst{x, y, src.w * scale, src.h * scale};
    SDL_RenderTexture(renderer_, font_, &src, &dst);
    x += advances_[i] * scale;
  }
}
void Controls::Fill(SDL_FRect rect, SDL_Color c) {
  Colour(renderer_, c);
  SDL_RenderFillRect(renderer_, &rect);
}
void Controls::Line(float x, float y, float ex, float ey, SDL_Color c) {
  Colour(renderer_, c);
  SDL_RenderLine(renderer_, x, y, ex, ey);
}
void Controls::Resize(float w, float h) {
  width_ = w;
  height_ = h;
}
SDL_FRect Controls::Canvas() const {
  return {0, 0, std::max(1.f, width_ - (visible_ && panel_ != Panel::None ? PanelWidth() : 0)),
          std::max(1.f, height_ - (visible_ ? dock : 0))};
}
float Controls::PanelWidth() const {
  return panel_ == Panel::Scripts || panel_ == Panel::Scope || panel_ == Panel::Starfield ||
                 panel_ == Panel::Video || panel_ == Panel::Waves || panel_ == Panel::DotStyle
             ? 344.f
             : side;
}
bool Controls::PanelHasUndo() const {
  return panel_ != Panel::None && panel_ != Panel::Files && panel_ != Panel::Tools &&
         panel_ != Panel::Scripts && panel_ != Panel::Scope && panel_ != Panel::Starfield &&
         panel_ != Panel::Video && panel_ != Panel::Waves;
}
SDL_FRect Controls::Grid() const {
  const float size = std::clamp(height_ - dock - 300, 82.f, side - 40);
  return {width_ - side / 2 - size / 2, 80, size, size};
}
float Controls::SliderY() const { return Grid().y + Grid().h + 78; }
void Controls::PickDecayMark(float x, float y, int radius) {
  const auto g = Grid();
  if (visible_ && panel_ == Panel::Pattern && effect == Effect::Decay && Inside(x, y, g))
    decay_cell_ = {int((x - g.x) * (radius * 2 + 1) / g.w) - radius,
                   int((y - g.y) * (radius * 2 + 1) / g.h) - radius};
}
int Controls::SelectedDecayMark(const Patterns& patterns) const {
  const auto& pts = patterns.decay;
  auto it = std::find_if(pts.begin(), pts.end(), [&](const DecayPoint& p) {
    return p.level == level_ && DecayCell(p.dx) == decay_cell_.x && DecayCell(p.dy) == decay_cell_.y;
  });
  return it == pts.end() ? -1 : int(it - pts.begin());
}
SDL_FRect Controls::DockItem(int i) const {
  // Edges in logical pixels at the minimum window width.
  constexpr int edges[Count + 1] = {0, 160, 226, 328, 433, 525, 609, 675, 760};
  const float scale = width_ / edges[Count];
  return {scale * edges[i], height_ - dock, scale * (edges[i + 1] - edges[i]), dock};
}
// Leave room to grab the origin handle at the edge of large Atari patterns.
static float OriginUnit(float grid_size, int radius) {
  return std::min(grid_size / (2 * radius + 2), (grid_size - 12) / (2 * radius));
}
SDL_FPoint Controls::Origin(const MovingPoint& p, int radius) const {
  auto g = Grid();
  return {g.x + g.w / 2 + p.dx * OriginUnit(g.w, radius), g.y + g.h / 2 + p.dy * OriginUnit(g.h, radius)};
}
SDL_FPoint Controls::Tip(const MovingPoint& p, int radius) const {
  auto a = Origin(p, radius);
  auto g = Grid();
  float scale = g.w / (2 * radius + 1);
  // Keep the arrowhead reachable when moving the start puts its endpoint off the grid.
  if (p.vx > 0) scale = std::min(scale, (g.x + g.w - 5 - a.x) / p.vx);
  if (p.vx < 0) scale = std::min(scale, (g.x + 5 - a.x) / p.vx);
  if (p.vy > 0) scale = std::min(scale, (g.y + g.h - 5 - a.y) / p.vy);
  if (p.vy < 0) scale = std::min(scale, (g.y + 5 - a.y) / p.vy);
  return {a.x + p.vx * scale, a.y + p.vy * scale};
}
void Controls::BeginEdit(const Patterns& patterns) {
  EndEdit(patterns);
  before_edit_.emplace(EditState{patterns, *this, level_, point_, decay_cell_});
}

void Controls::EndEdit(const Patterns& patterns) {
  Release();
  if (!before_edit_) return;
  if (before_edit_->patterns != patterns || before_edit_->settings != *this || before_edit_->plot_edit) {
    if (undo_.size() == 64) undo_.pop_front();
    undo_.push_back(std::move(*before_edit_));
    redo_.clear();
  }
  before_edit_.reset();
}

void Controls::ResetHistory() {
  bank_page_ = 0;
  active_range_ = 0;
  level_ = 0;
  point_ = 0;
  rotation_pivot_ = {};
  decay_pivot_ = {};
  decay_cell_ = {};
  rotation_result_ = RotationResult::Applied;
  Release();
  before_edit_.reset();
  undo_.clear();
  redo_.clear();
}

void Controls::UndoRedo(Patterns& patterns, bool redo) {
  rotation_result_ = RotationResult::Applied;
  gradient_armed_ = false;
  EndEdit(patterns);
  auto& from = redo ? redo_ : undo_;
  if (from.empty()) return;
  auto& to = redo ? undo_ : redo_;
  to.push_back({patterns, *this, level_, point_, decay_cell_});
  if (auto edit = from.back().plot_edit; edit && edit->bank == scripts.BankRevision()) {
    to.back().plot_edit = PlotSymmetryEdit{edit->bank, edit->post, scripts.PlotSymmetry(edit->post)};
    scripts.SetPlotSymmetry(edit->post, edit->previous);
  }
  static_cast<PatternDefinitions&>(patterns) = std::move(from.back().patterns);
  static_cast<InstrumentSettings&>(*this) = std::move(from.back().settings);
  level_ = from.back().level;
  point_ = from.back().point;
  decay_cell_ = from.back().decay_cell;
  if (panel_ == Panel::Bank)
    bank_page_ = Patterns::Visit(patterns, effect, [](const auto& bank) { return bank.selected / 16; });
  if (panel_ == Panel::Levels && effect != Effect::Decay) panel_ = Panel::Pattern;
  if (panel_ == Panel::Rotation && effect == Effect::Line) panel_ = Panel::Pattern;
  from.pop_back();
}
void Controls::Select(Effect selected) {
  effect = selected;
  panel_ = Panel::Pattern;
  Release();
}

void Controls::SlotChanged(int selected) {
  bank_page_ = selected / 16;
  if (effect == Effect::Decay) {
    level_ = 0;
    decay_cell_ = {};
  } else if (effect == Effect::Expandor) {
    point_ = 0;
  }
  rotation_result_ = RotationResult::Applied;
  Release();
}

void Controls::StepSlot(Patterns& patterns, int step) {
  Patterns::Visit(patterns, effect, [&](auto& bank) {
    const int next = bank.selected + step;
    if (next >= 0 && next < bank.Count()) {
      bank.SelectSlot(next);
      SlotChanged(next);
    }
  });
}
void Controls::ToggleTiming() {
  panel_ = visible_ && panel_ == Panel::Timing ? Panel::None : Panel::Timing;
  visible_ = true;
  gradient_armed_ = false;
  Release();
}
void Controls::ToggleUI() {
  gradient_armed_ = false;
  visible_ = !visible_;
  Release();
}

void Controls::BrowsePatch(SDL_Window* window, bool save) {
  if (dialog_.valid()) return;
  Release();
  visible_ = true;
  panel_ = Panel::Files;
  saving_ = save;
  picking_waves_ = false;
  patch_status_ = "";
  dialog_ = ChoosePatchFile(window, save, patch_path_);
}

void Controls::FinishPatch(Patterns& patterns, PalettePhases& phases) {
  if (!dialog_.valid() || dialog_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
  auto selection = dialog_.get();
  if (picking_waves_) {
    picking_waves_ = false;
    if (selection.failed) {
      wave_status_ = "Picker unavailable";
    } else if (!selection.path.empty()) {
      bool ok = saving_ ? scripts.SaveWaveFile(selection.path) : scripts.LoadWaveFile(selection.path);
      wave_status_ =
          saving_ ? (ok ? "Bank saved" : "Save failed") : (ok ? "Bank loaded" : "Invalid wave bank");
      if (ok) wave_path_ = std::move(selection.path);
    }
    return;
  }
  if (selection.failed) {
    patch_status_ = "File picker unavailable";
    return;
  }
  if (selection.path.empty()) return;
  if (!saving_ && (HasExtension(selection.path, ".kml") || HasExtension(selection.path, ".ewe"))) {
    scripts.LoadFile(selection.path);
    panel_ = Panel::Scripts;
    script_page_ = 0;
    return;
  }
  bool ok = saving_ ? SavePatch(selection.path, *this, patterns, phases)
                    : LoadPatch(selection.path, *this, patterns, phases);
  if (ok) {
    if (!saving_ && scripts.UsingScopeSymmetry() && !HasExtension(selection.path, ".pat"))
      scripts.SetPlotSymmetry(false, {symmetry_mask, mirror});
    patch_path_ = std::move(selection.path);
    if (HasExtension(patch_path_, ".pat")) patch_path_.replace_extension(".tripatch");
  }
  patch_status_ = saving_ ? (ok ? "Patch saved" : "Could not save patch")
                          : (ok ? "Patch loaded" : "Could not read patch");
}
void Controls::DrawThumbnail(const KmlBinding& bind, SDL_FRect box) {
  Fill(box, field);
  if (bind.symmetry) {
    for (int i = 0; i < 8; ++i) {
      if (!(bind.symmetry & (1 << i))) continue;
      int index = (i & ~1) | ((i ^ (i >> 1)) & 1);
      auto a = SymmetryCopy({62, 16, 1, 1}, box.w, box.h, index);
      auto b = SymmetryCopy({68, 24, 1, 1}, box.w, box.h, index);
      auto c = SymmetryCopy({65, 27, 1, 1}, box.w, box.h, index);
      Line(box.x + a.x, box.y + a.y, box.x + b.x, box.y + b.y, accent);
      Line(box.x + b.x, box.y + b.y, box.x + c.x, box.y + c.y, accent);
    }
    return;
  }
  if (bind.kind == PreviewKind::Control) {
    const float x = box.x + box.w / 2, y = box.y + box.h / 2;
    if (bind.title == "Load next bank") {
      Line(x - 6, y - 9, x + 4, y, muted);
      Line(x + 4, y, x - 6, y + 9, muted);
      Line(x + 8, y - 9, x + 8, y + 9, muted);
    } else if (bind.title.find("lear") != std::string::npos) {
      SDL_FRect screen{x - 13, y - 8, 26, 16};
      Colour(renderer_, muted);
      SDL_RenderRect(renderer_, &screen);
      Line(x - 13, y + 8, x + 13, y - 8, muted);
    } else if (bind.title == "Select second symmetry") {
      Text(x - 5, y - 13, "2", 20, accent);
    } else {
      Fill({x - 7, y - 7, 14, 14}, muted);
    }
    return;
  }
  const int key = bind.program + 128 * (bind.channel + 1);
  auto it = thumbnails_.find(key);
  if (it != thumbnails_.end()) {
    if (it->second)
      SDL_RenderTexture(renderer_, it->second.get(), nullptr, &box);
    else
      Text(box.x + 6, box.y + 18, "No preview", 12, muted);
  } else {
    Text(box.x + 8, box.y + 18, "Rendering...", 12, muted);
    if (!pending_preview_.valid()) {
      pending_thumbnail_ = key;
      pending_revision_ = gallery_revision_;
      pending_preview_ = scripts.Preview(bind, preview_stop_.get_token());
    }
  }
}
void Controls::ToolMenu(const SDL_FPoint* press) {
  const float x = width_ - PanelWidth() + 20;
  auto button = [&](int row, const char* label) {
    return LiveButton(press, {x, 50.f + 44 * row, side - 40, 35}, label);
  };
  if (button(0, "Sillyscope")) OpenScope();
  if (button(1, "Starfield")) OpenStarfield();
  if (button(2, "Waveform Builder")) OpenWaves(WavePage::Draw);
  if (button(3, "Oscillator FX")) OpenWaves(WavePage::Routing);
  if (button(4, "Video Sequencer")) panel_ = Panel::Video;
}

void Controls::FilePanel(const SDL_FPoint* press, SDL_Window* window) {
  const float x = width_ - PanelWidth() + 20;
  if (LiveButton(press, {x, 50, side - 40, 35}, "Open patch or Atari file...", false, !dialog_.valid()))
    BrowsePatch(window, false);
  if (LiveButton(press, {x, 94, side - 40, 35}, "Save patch as...", false, !dialog_.valid()))
    BrowsePatch(window, true);
  if (!press) Text(x, 142, patch_status_, 14, muted);
}

void Controls::ScriptPanel(float left, const SDL_FPoint* press, SDL_Window* window) {
  const float x = left + 16, width = PanelWidth() - 32;
  auto button = [&](float dx, float y, float w, const char* label, bool active = false, bool enabled = true) {
    SDL_FRect box{x + dx, y, w, 25};
    if (press) return enabled && Inside(press->x, press->y, box);
    Fill(box, active ? edge : dock_bg);
    if (active) Fill({box.x, y + 23, w, 2}, accent);
    Text(box.x + 7, y + 3, label, 13, !enabled ? dim : active ? accent : ink);
    return false;
  };
  if (gallery_revision_ != scripts.BankRevision()) {
    preview_stop_.request_stop();
    preview_stop_ = {};
    thumbnails_.clear();
    gallery_revision_ = scripts.BankRevision();
    script_page_ = 0;
  }
  if (!press && pending_preview_.valid() &&
      pending_preview_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    auto image = pending_preview_.get();
    if (pending_revision_ == gallery_revision_) {
      PreviewTexture texture(nullptr, SDL_DestroyTexture);
      if (!image.pixels.empty()) {
        texture.reset(SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                        image.width, image.height));
        if (texture) {
          SDL_UpdateTexture(texture.get(), nullptr, image.pixels.data(), image.width * sizeof(SDL_Color));
          SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_LINEAR);
        }
      }
      thumbnails_.emplace(pending_thumbnail_, std::move(texture));
    }
  }
  for (int i = 0; i < 4; ++i) {
    if (button(i * width / 4, 48, width / 4 - 3, KmlPlayer::examples[i],
               scripts.name == KmlPlayer::examples[i])) {
      scripts.LoadExample(i);
      return;
    }
  }
  if (button(0, 80, 51, "Open...")) {
    BrowsePatch(window, false);
    return;
  }
  if (button(54, 80, 66, "Edit bank")) {
    scripts.Edit(window);
    return;
  }
  if (button(123, 80, 70, "Sillyscope")) {
    OpenScope();
    return;
  }
  if (button(196, 80, 64, "Starfield")) {
    OpenStarfield();
    return;
  }
  if (button(263, 80, width - 263, "Unload", false, !scripts.name.empty())) {
    scripts.Unload();
    return;
  }
  if (!scripts.machine.error.empty() && !press) Text(x, 108, scripts.machine.error.c_str(), 12, accent);
  if (scripts.name.empty() || scripts.bindings.empty()) {
    if (!press)
      Text(x, 145,
           scripts.name.empty() ? "Choose a bank or edit a new one." : "No keys assigned in this bank.", 14,
           muted);
    return;
  }
  if (!press) {
    std::string header = scripts.name + "  /  " + std::to_string(scripts.bindings.size()) + " keys";
    Text(x, 132, header.c_str(), 14, muted);
  }
  if (button(width - 56, 128, 56, "Stop")) {
    scripts.Stop();
    return;
  }
  constexpr int top = 161, row = 76;
  const int per_page = std::max(1, int((height_ - dock - top - 34) / row));
  const int count = int(scripts.bindings.size());
  const int pages = (count + per_page - 1) / per_page;
  script_page_ = std::clamp(script_page_, 0, pages - 1);
  int first = script_page_ * per_page;
  for (int cell = 0; cell < per_page && first + cell < count; ++cell) {
    const auto& bind = scripts.bindings[first + cell];
    const float y = float(top + cell * row);
    SDL_FRect thumb{x, y + 5, 96, 60};
    if (!press) {
      DrawThumbnail(bind, thumb);
      Text(x + 107, y, bind.title.c_str(), 15, ink);
      std::string key = "Key  " + bind.label;
      Text(x + 107, y + 20, key.c_str(), 12, muted);
      Line(x, y + row - 4, x + width, y + row - 4, edge);
    }
    if (button(107, y + 39, 47, "Play") || (press && Inside(press->x, press->y, thumb))) {
      scripts.Trigger(bind);
      return;
    }
    if (button(160, y + 39, 79, "View KML")) {
      scripts.Edit(window, &bind);
      return;
    }
  }
  if (pages > 1) {
    float y = height_ - dock - 30;
    if (button(0, y, 58, "Back", false, script_page_ > 0)) --script_page_;
    if (button(width - 58, y, 58, "Next", false, script_page_ + 1 < pages)) ++script_page_;
    if (!press) {
      std::string page = std::to_string(script_page_ + 1) + " / " + std::to_string(pages);
      Text(x + width / 2 - 15, y + 4, page.c_str(), 13, muted);
    }
  }
}
namespace {
struct ScopeSlider {
  ScopeField field;
  const char* name;
  int low, high;
};
constexpr ScopeSlider scope_sliders[] = {{ScopeField::XSweep, "X sweep", -128, 127},
                                         {ScopeField::YSweep, "Y sweep", -128, 127},
                                         {ScopeField::Trail, "Trail length", 0, 31},
                                         {ScopeField::XAmplitude, "X amplitude", -400, 400},
                                         {ScopeField::YAmplitude, "Y amplitude", -400, 400},
                                         {ScopeField::XCentre, "X centre", -500, 500},
                                         {ScopeField::YCentre, "Y centre", -500, 500},
                                         {ScopeField::XPhase, "X phase", 0, 255},
                                         {ScopeField::YPhase, "Y phase", 0, 255}};
constexpr ScopeSlider scope_modulation[] = {{ScopeField::XSweep, "X sweep", -128, 127},
                                           {ScopeField::YSweep, "Y sweep", -128, 127},
                                           {ScopeField::XPhase, "X phase", 0, 255},
                                           {ScopeField::YPhase, "Y phase", 0, 255},
                                           {ScopeField::XAmplitude, "X amplitude", -400, 400},
                                           {ScopeField::YAmplitude, "Y amplitude", -400, 400},
                                           {ScopeField::XCentre, "X centre", -500, 500},
                                           {ScopeField::YCentre, "Y centre", -500, 500},
                                           {ScopeField::Trail, "Trail length", 0, 31},
                                           {ScopeField::Colour, "Colour", 0, 15}};
struct StarSlider {
  StarParam field;
  const char* name;
  int low, high;
};
constexpr StarSlider star_sliders[] = {
    {StarParam::Interval, "Interval", 1, 50},      {StarParam::VelocityX, "X velocity", -64, 64},
    {StarParam::VelocityY, "Y velocity", -64, 64}, {StarParam::VelocityZ, "Z velocity", -256, 256},
    {StarParam::Spin, "Spin deg/s", 0, 360},       {StarParam::Trail, "Trail length", 0, KmlPlayer::max_star_trail},
    {StarParam::Width, "Star width", 1, 8},        {StarParam::Height, "Star height", 1, 8}};
constexpr float live_track_x = 111, live_track_w = 142;
enum WaveSlider { Period, Multiplier, Phase, RangeStart, RangeEnd, Constant, Shift, Amplitude };
constexpr struct {
  const char* label;
  int low, high;
} wave_sliders[] = {{"Ticks / step", 1, 63}, {"Multiplier", 1, KmlPlayer::WaveClock::max_multiplier},
                    {"Phase (deg)", 0, KmlPlayer::WaveClock::max_phase},
                    {"Start", 0, 255},       {"End", 0, 255},       {"Constant", -512, 511},
                    {"Shift bits", 0, 15},   {"Amplitude %", 0, 200}};
constexpr const char* destinations[] = {"KML cursor X",     "KML cursor Y",    "Cursor X offset",
                                        "Cursor Y offset",  "Second cursor X", "Second cursor Y",
                                        "Drawing X scale",  "Drawing Y scale", "Drawing X offset",
                                        "Drawing Y offset", "Display screen",  "Pattern slot"};
// Reserve useful travel near zero while retaining the original full speed range.
int ScopeSpeedFromSlider(int position) {
  const int sign = position < 0 ? -1 : 1, value = std::abs(position);
  return sign * (value <= 100 ? value : value <= 190 ? 100 + (value - 100) * 10
                                                                 : 1000 + (value - 190) * 100);
}
int ScopeSpeedToSlider(int speed) {
  const int sign = speed < 0 ? -1 : 1, value = std::abs(speed);
  return sign * (value <= 100 ? value : value <= 1000 ? 100 + (value - 100 + 5) / 10
                                                               : 190 + (value - 1000 + 50) / 100);
}
int LiveSliderValue(float x, float left, int low, int high) {
  float fraction = std::clamp((x - left - live_track_x) / live_track_w, 0.f, 1.f);
  return low + int(std::round(fraction * (high - low)));
}
}  // namespace

void Controls::OpenScope() {
  if (!scripts.OpenScope({symmetry_mask, mirror})) {
    panel_ = Panel::Scripts;
    return;
  }
  if (!scripts.ScopeValue(scope_trace_, ScopeField::Enabled) &&
      scripts.ScopeValue(1 - scope_trace_, ScopeField::Enabled))
    scope_trace_ = 1 - scope_trace_;
  panel_ = Panel::Scope;
}

void Controls::MoveScopeSlider(float x) {
  const auto& slider = scope_sliders[scope_slider_];
  scripts.SetScopeValue(scope_trace_, slider.field,
                        LiveSliderValue(x, width_ - PanelWidth() + 16, slider.low, slider.high));
}

bool Controls::LiveButton(const SDL_FPoint* press, SDL_FRect box, const char* label, bool active,
                          bool enabled) {
  if (press) return enabled && Inside(press->x, press->y, box);
  Fill(box, active ? edge : dock_bg);
  Text(box.x + 7, box.y + 3, label, 13, !enabled ? dim : active ? accent : ink);
  if (active) Fill({box.x, box.y + box.h - 2, box.w, 2}, accent);
  return false;
}

std::optional<int> Controls::LiveSlider(const SDL_FPoint* press, float x, float y, const char* label, int low,
                                        int high, int value, bool edited, Drag drag, int& selected,
                                        int index, const char* display) {
  if (!press) {
    Text(x, y + 1, label, 14, edited ? accent : ink);
    float fill = live_track_w * (std::clamp(value, low, high) - low) / (high - low);
    Fill({x + live_track_x, y + 10, live_track_w, 2}, edge);
    Fill({x + live_track_x, y + 10, fill, 2}, accent);
    Dot(renderer_, x + live_track_x + fill, y + 11, 4, accent);
    Text(x + 284, y + 1, display ? display : std::to_string(value).c_str(), 13, muted);
  }
  if (LiveButton(press, {x + 82, y, 22, 22}, "-")) return std::clamp(value - 1, low, high);
  if (LiveButton(press, {x + 257, y, 22, 22}, "+")) return std::clamp(value + 1, low, high);
  if (press && Inside(press->x, press->y, {x + live_track_x - 5, y, live_track_w + 9, 23})) {
    drag_ = drag;
    selected = index;
    return LiveSliderValue(press->x, x, low, high);
  }
  return std::nullopt;
}

void Controls::DotShapeButtons(const SDL_FPoint* press, float x, float y, int tool) {
  if (LiveButton(press, {x, y, PanelWidth() - 40, 25}, "Dot settings...")) {
    dot_tool_ = tool;
    dot_parent_ = panel_;
    panel_ = Panel::DotStyle;
  }
}

void Controls::DotStylePanel(const SDL_FPoint* press) {
  const float x = width_ - PanelWidth() + 16;
  constexpr const char* tools[] = {"Decay", "Expandor", "Line pattern", "Sillyscope trace 1",
                                  "Sillyscope trace 2", "Starfield"};
  if (LiveButton(press, {x + 236, 48, 76, 25}, "Back")) {
    panel_ = dot_parent_;
    return;
  }
  if (!press) Text(x, 51, tools[dot_tool_], 14, ink);
  constexpr const char* names[] = {"Square", "Circle", "Soft circle"};
  for (int i = 0; i < 3; ++i)
    if (LiveButton(press, {x + 104 * i, 90, 100, 25}, names[i], dot_shapes[dot_tool_] == DotShape(i)))
      dot_shapes[dot_tool_] = DotShape(i);
  const bool pixels = dot_tool_ >= 2 && dot_tool_ <= 4;
  if (auto value = LiveSlider(press, x, 138, pixels ? "Dot size" : "Size scale", 1, 16,
                              dot_sizes[dot_tool_], false, Drag::DotSlider, dot_slider_, 0))
    dot_sizes[dot_tool_] = *value;
  if (dot_shapes[dot_tool_] == DotShape::SoftCircle)
    if (auto value = LiveSlider(press, x, 180, "Softness", 0, 100, dot_softness[dot_tool_], false,
                                Drag::DotSlider, dot_slider_, 1))
      dot_softness[dot_tool_] = *value;
  if (!press) {
    Text(x, 224, pixels ? "Size in original ST pixels" : "Scales the existing width and height", 12, muted);
    const float size = std::min(120.f, 8.f * dot_sizes[dot_tool_]);
    DrawDot(renderer_, {x + 156 - size / 2, 310 - size / 2, size, size}, palette.colours[15],
            dot_shapes[dot_tool_], dot_softness[dot_tool_]);
  }
}

void Controls::ScopePanel(const SDL_FPoint* press) {
  const float x = width_ - PanelWidth() + 16;
  auto hit = [&](SDL_FRect box) { return press && Inside(press->x, press->y, box); };
  if (LiveButton(press, {x + 122, 14, 64, 25}, "Waves")) {
    wave_slot_ = scripts.ScopeValue(scope_trace_, ScopeField::XWave);
    OpenWaves(WavePage::Draw);
    return;
  }
  if (LiveButton(press, {x + 192, 14, 74, 25}, "Examples")) {
    panel_ = Panel::Scripts;
    return;
  }
  for (int i = 0; i < 2; ++i) {
    if (LiveButton(press, {x + 66 * i, 52, 62, 26}, i == 0 ? "Trace 1" : "Trace 2", scope_trace_ == i)) {
      scope_parameter_picker_ = false;
      scope_trace_ = i;
      return;
    }
  }
  const int trace = scope_trace_;
  bool enabled = scripts.ScopeValue(trace, ScopeField::Enabled) != 0;
  bool lines = scripts.ScopeValue(trace, ScopeField::Laser) != 0;
  if (LiveButton(press, {x + 157, 52, 68, 26}, enabled ? "On" : "Off", enabled))
    scripts.SetScopeValue(trace, ScopeField::Enabled, !enabled);
  if (LiveButton(press, {x + 230, 52, 82, 26}, lines ? "Lines" : "Dots", lines))
    scripts.SetScopeValue(trace, ScopeField::Laser, !lines);

  constexpr const char* pages[] = {"Trace", "Geometry", "Modulation"};
  for (int i = 0; i < 3; ++i)
    if (LiveButton(press, {x + 105 * i, 90, 101, 25}, pages[i], scope_page_ == i))
      { scope_page_ = i; scope_parameter_picker_ = false; }
  if (scope_page_ == 2) {
    ScopeModulationPanel(press);
    return;
  }
  if (scope_page_ == 1) {
    const float step = std::clamp((height_ - dock - 190.f) / 6, 24.f, 44.f);
    for (int i = 3; i < int(std::size(scope_sliders)); ++i) {
      const auto& slider = scope_sliders[i];
      if (auto edit = LiveSlider(press, x, 130 + (i - 3) * step, slider.name, slider.low, slider.high,
                                 scripts.ScopeValue(trace, slider.field), scripts.ScopeEdited(trace, slider.field),
                                 Drag::ScopeSlider, scope_slider_, i))
        scripts.SetScopeValue(trace, slider.field, *edit);
    }
    if (LiveButton(press, {x, 140 + 6 * step, 105, 25}, "Follow KML")) scripts.FollowScope(trace);
    return;
  }

  for (int axis = 0; axis < 2; ++axis) {
    auto field = axis == 0 ? ScopeField::XWave : ScopeField::YWave;
    float y = 128.f + 34 * axis;
    if (!press)
      Text(x, y + 5, axis == 0 ? "X wave" : "Y wave", 14, scripts.ScopeEdited(trace, field) ? accent : ink);
    for (int wave = 1; wave <= 8; ++wave) {
      SDL_FRect box{x + 60 + (wave - 1) * 32.f, y, 29, 29};
      if (hit(box)) {
        scripts.SetScopeValue(trace, field, wave);
        return;
      }
      if (press) continue;
      bool selected = wave == scripts.ScopeValue(trace, field);
      auto colour = selected ? accent : muted;
      Fill(box, selected ? edge : dock_bg);
      const auto& samples = scripts.ScopeWave(wave);
      auto sampleY = [&](int i) { return y + 10 - samples[i] * 7.f / 128; };
      for (int j = 0; j < 22; ++j)
        Line(box.x + 3 + j, sampleY(j * 255 / 22), box.x + 4 + j, sampleY((j + 1) * 255 / 22), colour);
      char number[]{char('0' + wave), 0};
      Text(box.x + 11, y + 15, number, 10, colour);
      if (selected) Fill({box.x, y + 27, box.w, 2}, accent);
    }
  }

  const float step = std::clamp((height_ - dock - 312.f) / 3, 22.f, 40.f);
  for (int i = 0; i < 3; ++i) {
    const auto& slider = scope_sliders[i];
    const float y = 204 + i * step;
    const int value = scripts.ScopeValue(trace, slider.field);
    if (auto edit =
            LiveSlider(press, x, y, slider.name, slider.low, slider.high, value,
                       scripts.ScopeEdited(trace, slider.field), Drag::ScopeSlider, scope_slider_, i)) {
      scripts.SetScopeValue(trace, slider.field, *edit);
      return;
    }
  }
  const float y = 205 + 3 * step;
  if (!press) Text(x, y + 2, "Colour", 14, scripts.ScopeEdited(trace, ScopeField::Colour) ? accent : ink);
  const auto colours = scripts.Displayed(palette.colours);
  int current = scripts.ScopeValue(trace, ScopeField::Colour);
  for (int i = 0; i < 16; ++i) {
    SDL_FRect box{x + 56 + i * 16.f, y, 16, 23};
    if (hit(box)) {
      scripts.SetScopeValue(trace, ScopeField::Colour, i);
      return;
    }
    if (!press) {
      Fill({box.x, box.y, 15, 18}, colours[i]);
      if (current == i) Fill({box.x, y + 20, 15, 3}, ink);
    }
  }
  bool edited = false;
  for (int field = 0; field < int(ScopeField::Count); ++field)
    edited |= scripts.ScopeEdited(trace, ScopeField(field));
  if (LiveButton(press, {x, y + 34, 95, 25}, "Follow KML", false, edited)) scripts.FollowScope(trace);
  if (!press) Text(x + 104, y + 38, edited ? "Live edits on this trace" : "Following KML", 12, muted);
  if (!lines) DotShapeButtons(press, x, y + 68, 3 + trace);
}

void Controls::MoveScopeModulation(float x) {
  auto oscillator = scripts.ScopeModulation(scope_trace_, scope_parameter_);
  const auto& field = scope_modulation[scope_parameter_];
  const int limit = std::max(std::abs(field.low), std::abs(field.high));
  int low = field.low, high = field.high;
  if (oscillator.wave > 0) {
    const int lows[] = {-308, -limit, 0}, highs[] = {307, limit, 359};
    low = lows[scope_mod_slider_];
    high = highs[scope_mod_slider_];
  }
  int value = LiveSliderValue(x, width_ - PanelWidth() + 16, low, high);
  if (oscillator.wave < 1) {
    scripts.SetScopeValue(scope_trace_, field.field, value);
    return;
  }
  if (scope_mod_slider_ == 2) oscillator.phase_offset = value;
  else if (scope_mod_slider_ == 0) oscillator.SetSpeedHundredths(ScopeSpeedFromSlider(value));
  else oscillator.amplitude = value;
  scripts.SetScopeModulation(scope_trace_, scope_parameter_, oscillator);
}

void Controls::ScopeModulationPanel(const SDL_FPoint* press) {
  const float x = width_ - PanelWidth() + 16;
  const auto& field = scope_modulation[scope_parameter_];
  if (!press) Text(x, 136, "Parameter", 12, muted);
  if (LiveButton(press, {x + 80, 132, 232, 25}, field.name, scope_parameter_picker_))
    scope_parameter_picker_ = !scope_parameter_picker_;
  if (scope_parameter_picker_) {
    for (int i = 0; i < 10; ++i) {
      const auto osc = scripts.ScopeModulation(scope_trace_, i);
      const auto label = std::string(scope_modulation[i].name) +
                         (osc.wave > 0 ? " / W" + std::to_string(osc.wave) : " / Fixed");
      if (LiveButton(press, {x + (i % 2) * 158, 172 + (i / 2) * 34.f, 154, 29},
                     label.c_str(), i == scope_parameter_)) {
        scope_parameter_ = i;
        scope_parameter_picker_ = false;
        return;
      }
    }
    return;
  }
  auto oscillator = scripts.ScopeModulation(scope_trace_, scope_parameter_);
  if (!press) Text(x, 164, "Source waveform", 12, muted);
  for (int wave = 1; wave <= 8; ++wave) {
    const auto label = std::to_string(wave);
    if (LiveButton(press, {x + (wave - 1) * 39, 184, 35, 38}, label.c_str(), oscillator.wave == wave)) {
      scripts.UseScopeModulationWave(scope_trace_, scope_parameter_, wave);
      return;
    }
    if (!press) {
      const auto& samples = scripts.ScopeWave(wave);
      const float left = x + (wave - 1) * 39 + 4;
      for (int i = 1; i < 27; ++i)
        Line(left + i - 1, 215 - samples[(i - 1) * 255 / 26] / 32.f,
             left + i, 215 - samples[i * 255 / 26] / 32.f, muted);
    }
  }
  if (!press) {
    const double value = scripts.ScopePreciseValue(scope_trace_, field.field);
    char output[40];
    if (value == std::floor(value)) std::snprintf(output, sizeof(output), "Now %.0f", value);
    else std::snprintf(output, sizeof(output), "Now %.2f", value);
    Text(x + 224, 164, output, 12, muted);
  }
  if (LiveButton(press, {x, 234, 100, 25}, "Fixed value", oscillator.wave < 1)) {
    scripts.SetScopeValue(scope_trace_, field.field, scripts.ScopeValue(scope_trace_, field.field));
    return;
  }
  if (LiveButton(press, {x + 106, 234, 100, 25}, "Waveform", oscillator.wave > 0)) {
    scripts.UseScopeModulationWave(scope_trace_, scope_parameter_);
    return;
  }
  if (LiveButton(press, {x + 212, 234, 100, 25}, "Reset target")) {
    scripts.FollowScopeParameter(scope_trace_, scope_parameter_);
    return;
  }
  if (oscillator.wave < 1) {
    if (auto value = LiveSlider(press, x, 274, "Value", field.low, field.high, oscillator.phase, true,
                                Drag::ScopeModSlider, scope_mod_slider_, 0))
      scripts.SetScopeValue(scope_trace_, field.field, *value);
    return;
  }
  if (scope_parameter_ == 9) {
    if (LiveButton(press, {x, 270, 154, 24},
                   oscillator.shared_clock ? "Clock: shared" : "Clock: own", oscillator.shared_clock)) {
      oscillator.shared_clock = !oscillator.shared_clock;
      scripts.SetScopeModulation(scope_trace_, scope_parameter_, oscillator);
      return;
    }
    if (LiveButton(press, {x + 158, 270, 154, 24},
                   oscillator.colour_across_scan ? "Across scan" : "Over time", true)) {
      oscillator.colour_across_scan = !oscillator.colour_across_scan;
      scripts.SetScopeModulation(scope_trace_, scope_parameter_, oscillator);
      return;
    }
  } else {
    for (int shared = 0; shared <= 1; ++shared)
      if (LiveButton(press, {x + (shared ? 0 : 158), 270, 154, 24},
                     shared ? "Shared clock" : "Independent", oscillator.shared_clock == bool(shared))) {
        oscillator.shared_clock = bool(shared);
        scripts.SetScopeModulation(scope_trace_, scope_parameter_, oscillator);
        return;
      }
  }
  const float step = std::clamp((height_ - dock - 326.f) / 2, 20.f, 38.f);
  const int limit = std::max(std::abs(field.low), std::abs(field.high));
  const int speed_position = ScopeSpeedToSlider(oscillator.SpeedHundredths());
  auto speed_text = std::to_string(std::abs(oscillator.SpeedHundredths()) / 100);
  const int fraction = std::abs(oscillator.SpeedHundredths()) % 100;
  if (fraction) {
    speed_text += "." + std::string(fraction < 10 ? "0" : "") + std::to_string(fraction);
    if (speed_text.back() == '0') speed_text.pop_back();
  }
  if (oscillator.SpeedHundredths() < 0) speed_text = "-" + speed_text;
  if (auto value = LiveSlider(press, x, 300, "Speed", -308, 307, speed_position, true,
                              Drag::ScopeModSlider, scope_mod_slider_, 0, speed_text.c_str())) {
    oscillator.SetSpeedHundredths(ScopeSpeedFromSlider(*value));
    scripts.SetScopeModulation(scope_trace_, scope_parameter_, oscillator);
  }
  const char* names[] = {"Amount", "Phase deg"};
  const int low[] = {-limit, 0}, high[] = {limit, 359};
  int* values[] = {&oscillator.amplitude, &oscillator.phase_offset};
  for (int i = 0; i < 2; ++i)
    if (auto value = LiveSlider(press, x, 300 + step * (i + 1), names[i], low[i], high[i], *values[i], true,
                                Drag::ScopeModSlider, scope_mod_slider_, i + 1)) {
      *values[i] = *value;
      scripts.SetScopeModulation(scope_trace_, scope_parameter_, oscillator);
    }
}

void Controls::OpenWaves(WavePage page) {
  if (!scripts.OpenWaveforms()) {
    panel_ = Panel::Scripts;
    return;
  }
  panel_ = Panel::Waves;
  wave_page_ = page;
  route_picker_ = RoutePicker::Closed;
}

SDL_FRect Controls::WaveDrawBox() const {
  return {width_ - PanelWidth() + 16, 135, PanelWidth() - 32, std::clamp(height_ - dock - 266, 104.f, 230.f)};
}

void Controls::DrawWaveGraph(SDL_FRect box, int wave, bool playhead) {
  Fill(box, field);
  auto px = [&](int i) { return box.x + i * (box.w - 1) / 255.f; };
  auto py = [&](int v) { return box.y + (127 - v) * (box.h - 1) / 255.f; };
  for (int i = 64; i < 256; i += 64) Line(px(i), box.y, px(i), box.y + box.h - 1, dock_bg);
  Line(box.x, py(0), box.x + box.w - 1, py(0), edge);
  const auto& samples = scripts.ScopeWave(wave);
  for (int i = 1; i < 256; ++i) Line(px(i - 1), py(samples[i - 1]), px(i), py(samples[i]), accent);
  if (playhead) {
    int index = scripts.Clock(wave).SampleIndex();
    Line(px(index), box.y, px(index), box.y + box.h - 1, muted);
    Dot(renderer_, px(index), py(samples[index]), 3, points[2]);
  }
}

void Controls::PaintWave(float x, float y, bool first) {
  auto box = WaveDrawBox();
  SDL_Point sample{int(std::lround(255 * std::clamp((x - box.x) / (box.w - 1), 0.f, 1.f))),
                   127 - int(std::lround(255 * std::clamp((y - box.y) / (box.h - 1), 0.f, 1.f)))};
  if (!first && sample.x != last_sample_.x) {
    int step = sample.x > last_sample_.x ? 1 : -1;
    for (int i = last_sample_.x + step; i != sample.x; i += step) {
      float t = float(i - last_sample_.x) / (sample.x - last_sample_.x);
      scripts.SetWaveSample(wave_slot_, i,
                            int(std::lround(std::lerp(float(last_sample_.y), float(sample.y), t))));
    }
  }
  scripts.SetWaveSample(wave_slot_, sample.x, sample.y);
  last_sample_ = sample;
}

void Controls::SetWaveSlider(int slider, int value) {
  const auto& c = scripts.Clock(wave_slot_);
  switch (slider) {
    case Period:
      scripts.SetClockPeriod(wave_slot_, value);
      return;
    case Multiplier:
      scripts.SetClockMultiplier(wave_slot_, value);
      return;
    case Phase:
      scripts.SetClockPhase(wave_slot_, value);
      return;
    case RangeStart:
      scripts.SetClockRange(wave_slot_, std::min(value, c.end), c.end);
      return;
    case RangeEnd:
      scripts.SetClockRange(wave_slot_, c.start, std::max(c.start, value));
      return;
  }
  int destination = WaveDestination();
  if (destination < 0) return;
  auto& r = scripts.OscRoute(destination);
  switch (slider) {
    case Constant:
      r.constant = value;
      break;
    case Shift:
      r.logic = (r.logic & ~15) | value;
      break;
    case Amplitude:
      r.muted = value == 0;
      if (value) {
        int magnitude = (value * 256 + 50) / 100;
        r.scale = r.scale < 0 ? -magnitude : magnitude;
      }
      break;
  }
}

int Controls::WaveDestination() const {
  auto connected = [&](int destination) {
    const auto& route = scripts.OscRoute(destination);
    return route.base && route.wave == wave_slot_ - 1;
  };
  int last = last_wave_destination_[wave_slot_ - 1];
  if (connected(last)) return last;
  for (int i = 0; i < std::size(destinations); ++i)
    if (connected(i)) return i;
  return -1;
}

bool Controls::PickWaveDestination(const SDL_FPoint* press, float x, int current) {
  if (!press) Text(x, 117, "Destination", 13, muted);
  if (LiveButton(press, {x + 82, 113, 151, 25}, current < 0 ? "Choose..." : destinations[current],
                 route_picker_ == RoutePicker::Destination)) {
    route_picker_ = route_picker_ == RoutePicker::Destination ? RoutePicker::Closed : RoutePicker::Destination;
    return true;
  }
  if (LiveButton(press, {x + 237, 113, 75, 25}, "Add route", route_picker_ == RoutePicker::Add, current >= 0)) {
    route_picker_ = route_picker_ == RoutePicker::Add ? RoutePicker::Closed : RoutePicker::Add;
    return true;
  }
  if (route_picker_ == RoutePicker::Closed) return false;
  for (int i = 0; i < std::size(destinations); ++i) {
    auto& route = scripts.OscRoute(i);
    char title[48];
    if (route.base)
      std::snprintf(title, sizeof(title), "%s  [W%d]", destinations[i], route.wave + 1);
    else
      std::snprintf(title, sizeof(title), "%s", destinations[i]);
    bool available = !route.base || (route.wave == wave_slot_ - 1 && route_picker_ != RoutePicker::Add);
    if (!LiveButton(press, {x + (i % 2) * 158.f, 147 + (i / 2) * 31.f, 154, 25}, title, i == current,
                    available)) continue;
    if (!route.base) {
      if (current >= 0 && route_picker_ == RoutePicker::Destination) {
        auto& previous = scripts.OscRoute(current);
        route = previous;
        previous.base = 0;
      } else {
        route.wave = wave_slot_ - 1;
        // Absolute cursor positions start at the matching mouse axis. Offsets use a constant base.
        route.base = i == 0 || i == 4 ? 1 : i == 1 || i == 5 ? 2 : 4;
      }
    }
    last_wave_destination_[wave_slot_ - 1] = i;
    route_picker_ = RoutePicker::Closed;
    return true;
  }
  return true;
}

void Controls::WavePanel(const SDL_FPoint* press) {
  const float x = width_ - PanelWidth() + 16;
  auto button = [&](float dx, float y, float w, const char* label, bool selected = false,
                    bool enabled = true) {
    return LiveButton(press, {x + dx, y, w, 25}, label, selected, enabled);
  };
  auto label = [&](float dx, float y, const char* s) {
    if (!press) Text(x + dx, y, s, 13, muted);
  };
  auto slider = [&](int id, float y, int value) {
    const auto& s = wave_sliders[id];
    if (auto edit =
            LiveSlider(press, x, y, s.label, s.low, s.high, value, false, Drag::WaveSlider, wave_slider_, id))
      SetWaveSlider(id, *edit);
  };
  bool preview_wave = wave_page_ == WavePage::Draw;
  if (button(200, 14, 79, preview_wave ? "Try in scope" : "Sillyscope")) {
    OpenScope();
    if (preview_wave && panel_ == Panel::Scope) {
      if (!scripts.ScopeValue(scope_trace_, ScopeField::Enabled)) {
        scripts.SetScopeValue(scope_trace_, ScopeField::Enabled, 1);
        scripts.SetScopeValue(scope_trace_, ScopeField::Laser, 1);
      }
      if (scripts.ScopeValue(scope_trace_, ScopeField::XWave) != wave_slot_)
        scripts.SetScopeValue(scope_trace_, ScopeField::XWave, wave_slot_);
    }
    return;
  }
  constexpr const char* pages[] = {"Draw wave", "Clock", "FX routing"};
  for (int i = 0; i < 3; ++i)
    if (button(i * 105.f, 48, 101, pages[i], wave_page_ == WavePage(i))) {
      wave_page_ = WavePage(i);
      route_picker_ = RoutePicker::Closed;
      return;
    }
  label(0, 87, "Wave");
  for (int i = 0; i < 8; ++i) {
    char number[]{char('1' + i), 0};
    if (button(47 + i * 33.f, 83, 29, number, i == wave_slot_ - 1)) {
      wave_slot_ = i + 1;
      route_picker_ = RoutePicker::Closed;
      return;
    }
  }
  if (wave_page_ == WavePage::Draw) {
    label(0, 112, "Drag to draw one cycle");
    auto box = WaveDrawBox();
    if (!press) DrawWaveGraph(box, wave_slot_, false);
    if (press && Inside(press->x, press->y, box)) {
      drag_ = Drag::WaveDraw;
      PaintWave(press->x, press->y, true);
      return;
    }
    float y = box.y + box.h + 8;
    label(0, y, "Replace shape");
    constexpr const char* shapes[] = {"Sine",   "Triangle", "Saw up",    "Saw down",
                                      "Square", "Pulse",    "Rectified", "Harmonic"};
    for (int i = 0; i < 8; ++i)
      if (button((i % 4) * 79.f, y + 22 + (i / 4) * 29, 75, shapes[i]))
        scripts.SetWaveShape(wave_slot_, KmlPlayer::Shape(i));
    for (int i = 0; i < 2; ++i) {
      if (button(i * 96.f, y + 83, 92, i ? "Save bank..." : "Open bank...", false, !dialog_.valid())) {
        picking_waves_ = true;
        saving_ = i != 0;
        wave_status_ = "";
        dialog_ = ChoosePatchFile(SDL_GetRenderWindow(renderer_), saving_, wave_path_, true);
      }
    }
    label(195, y + 87, wave_status_);
    return;
  }
  if (wave_page_ == WavePage::Clock) {
    const auto& c = scripts.Clock(wave_slot_);
    if (!press) DrawWaveGraph({x, 119, 312, 48}, wave_slot_, true);
    constexpr const char* modes[] = {"Loop", "Bounce", "One-shot"};
    for (int i = 0; i < 3; ++i)
      if (button(i * 79.f, 175, 75, modes[i], i == std::min(2, c.mode))) scripts.SetClockMode(wave_slot_, i);
    if (button(237, 175, 75, c.mode >= 2 ? "Trigger" : "Restart")) scripts.TriggerClock(wave_slot_);
    slider(Period, 208, c.period);
    slider(Multiplier, 236, c.multiplier);
    slider(Phase, 264, c.phase);
    slider(RangeStart, 292, c.start);
    slider(RangeEnd, 320, c.end);
    char status[80];
    if (c.mode < 2 && c.end > c.start) {
      int steps = c.mode == 1 ? 2 * (c.end - c.start) : c.end - c.start + 1;
      double hz = c.multiplier / (Gesture::tick * c.period * steps);
      std::snprintf(status, sizeof(status), "%.2f Hz    Sample %d    Output %d", hz, c.SampleIndex(), c.value);
    } else
      std::snprintf(status, sizeof(status), "%s    Sample %d    Output %d",
                    c.gated ? "Waiting for gate" : "Running", c.SampleIndex(), c.value);
    label(0, 348, status);
    return;
  }
  const int destination = WaveDestination();
  if (PickWaveDestination(press, x, destination) || destination < 0) return;
  auto& route = scripts.OscRoute(destination);
  int base = (route.base & 1) ? 1 : (route.base & 2) ? 2 : 3;
  constexpr const char* bases[] = {"Off", "Mouse X", "Mouse Y", "Constant"};
  label(0, 152, "Base");
  for (int i = 0; i < 4; ++i)
    if (button(47 + i * 67.f, 147, 63, bases[i], i == base)) route.base = i == 3 ? 4 : i;
  if (base == 3) slider(Constant, 181, route.constant);
  int flags = route.logic >> 8;
  int operation = (flags & 4) ? 3 : (flags & 2) ? 2 : (flags & 1) ? 1 : 0;
  constexpr const char* operations[] = {"Raw", "Shift left", "Shift right", "Invert"};
  for (int i = 0; i < 4; ++i)
    if (button(i * 79.f, 212, 75, operations[i], i == operation))
      route.logic = (route.logic & 15) | ((i == 3 ? 4 : i) << 8);
  if (operation == 1 || operation == 2) slider(Shift, 245, route.logic & 15);
  int percent = (std::abs(route.SignedScale()) * 100 + 128) / 256;
  slider(Amplitude, 274, route.muted ? 0 : std::max(1, percent));
  label(0, 346, "0% holds the base position");
  if (button(214, 341, 98, "Reverse", route.scale < 0))
    route.scale = std::min(32767, -route.SignedScale());
  const auto& clock = scripts.Clock(route.wave + 1);
  if (button(214, 313, 98, clock.mode >= 2 ? "Trigger" : "Restart")) scripts.TriggerClock(route.wave + 1);
  char output[64];
  const char* state = clock.gated ? "Waiting for trigger" : clock.mode == 0 ? "Looping" :
                      clock.mode == 1 ? "Bouncing" : "One-shot";
  std::snprintf(output, sizeof(output), "%s    Output %d", state, scripts.RouteOutput(destination));
  label(0, 318, output);
}

bool Controls::CaptureVideo() {
  if (panel_ != Panel::Video) return false;
  video_.RequestCapture();
  return true;
}
bool Controls::EditorConsumesPointer(float x, float y) const {
  if (visible_ && panel_ == Panel::Waves)
    return drag_ == Drag::WaveDraw || drag_ == Drag::WaveSlider || !Inside(x, y, Canvas());
  return panel_ == Panel::Video &&
         (video_.CurrentView() != VideoSequencer::View::Live || !Inside(x, y, Canvas()));
}

void Controls::CompositeVideo(int width, int height, double now) {
  if (panel_ != Panel::Video) {
    video_.Live();
    return;
  }
  video_.Composite(renderer_, width, height, now);
}

void Controls::VideoPanel(const SDL_FPoint* press, double now) {
  const float x = width_ - PanelWidth() + 16;
  auto button = [&](float dx, float y, float w, const char* label, bool active = false, bool enabled = true) {
    return LiveButton(press, {x + dx, y, w, 27}, label, active, enabled);
  };
  const auto& frames = video_.Frames();
  const int count = int(frames.size()), selected = video_.Selected();
  const auto mode = video_.CurrentView();
  using enum VideoSequencer::View;
  if (button(0, 51, 135, "Capture live frame")) {
    video_.RequestCapture();
    return;
  }
  if (button(142, 51, 100, "Live canvas", mode == Live)) {
    video_.Live();
    return;
  }
  if (!press) {
#ifdef __APPLE__
    constexpr const char* shortcut = "Cmd+Return captures while painting.";
#else
    constexpr const char* shortcut = "Ctrl+Enter captures while painting.";
#endif
    if (video_.Error().empty())
      Text(x, 85, shortcut, 12, muted);
    else
      Text(x, 85, video_.Error().c_str(), 12, accent);
  }
  if (button(0, 118, 64, mode == Playing ? "Pause" : "Play", mode == Playing, count > 0)) {
    video_.TogglePlay(now);
    return;
  }
  if (button(70, 118, 63, "Loop", video_.Loop())) {
    video_.ToggleLoop();
    return;
  }
  if (button(168, 118, 27, "-", false, video_.Fps() > 1)) video_.ChangeRate(-1, now);
  if (button(281, 118, 27, "+", false, video_.Fps() < 50)) video_.ChangeRate(1, now);
  if (!press) {
    std::string speed = std::to_string(video_.Fps()) + " fps";
    Text(x + 206, 122, speed.c_str(), 14, ink);
    if (count == 0) Text(x, 172, "Capture the live canvas to start a sequence.", 14, muted);
  }
  if (!count) return;

  constexpr int across = 3;
  int first = std::min(selected / across * across, std::max(0, count - across));
  if (!press) {
    std::string position = "Sequence   " + std::to_string(selected + 1) + " / " + std::to_string(count);
    Text(x, 166, position.c_str(), 15, ink);
  }
  if (button(202, 160, 49, "Prev", false, selected > 0)) {
    video_.Select(selected - 1);
    return;
  }
  if (button(257, 160, 51, "Next", false, selected + 1 < count)) {
    video_.Select(selected + 1);
    return;
  }
  for (int i = first; i < std::min(count, first + across); ++i) {
    SDL_FRect cell{x + 105.f * (i - first), 198, 99, 85};
    if (press && Inside(press->x, press->y, cell)) {
      video_.Select(i);
      return;
    }
    if (press) continue;
    Fill(cell, dock_bg);
    SDL_FRect image{cell.x + 2, cell.y + 2, cell.w - 4, 57};
    Fill(image, field);
    VideoSequencer::DrawFrame(renderer_, frames[i], image);
    bool chosen = i == selected;
    std::string label = "Frame " + std::to_string(frames[i].number);
    Text(cell.x + 6, cell.y + 60, label.c_str(), 13, chosen ? accent : ink);
    if (chosen) Fill({cell.x, cell.y + cell.h - 2, cell.w, 2}, accent);
  }
  if (button(0, 299, 95, "Move earlier", false, selected > 0)) {
    video_.Move(-1);
    return;
  }
  if (button(101, 299, 91, "Move later", false, selected + 1 < count)) {
    video_.Move(1);
    return;
  }
  if (button(230, 299, 78, "Remove")) video_.Remove();
}

void Controls::OpenStarfield() {
  panel_ = scripts.OpenStarfield() ? Panel::Starfield : Panel::Scripts;
  if (scripts.Spin().degrees_per_second > 360) full_spin_range_ = true;
}

void Controls::MoveStarOrigin(float x, float y) {
  const auto canvas = Canvas();
  SDL_Point point{std::clamp(int(x * 320 / canvas.w), 0, 319), std::clamp(int(y * 200 / canvas.h), 0, 199)};
  auto emitter = scripts.Emitter();
  if (drag_ == Drag::StarExtent) {
    emitter.width = extent_size_.x + 2 * extent_edge_.x * (point.x - extent_start_.x);
    emitter.height = extent_size_.y + 2 * extent_edge_.y * (point.y - extent_start_.y);
  } else
    emitter.center = point;
  scripts.SetEmitter(emitter);
}

SDL_FRect Controls::EmitterBox(const StarEmitter& emitter) const {
  auto area = emitter.Bounds();
  auto canvas = Canvas();
  return {area.x * canvas.w / 320, area.y * canvas.h / 200, area.w * canvas.w / 320, area.h * canvas.h / 200};
}

void Controls::BeginEmitterDrag(float x, float y) {
  auto emitter = scripts.Emitter();
  if (emitter.follow_mouse) return;
  auto canvas = Canvas();
  auto box = EmitterBox(emitter);
  drag_ = Drag::StarOrigin;
  if (star_page_ == StarPage::Emitter && scripts.EmitterEdited() &&
      Inside(x, y, {box.x - 5, box.y - 5, box.w + 10, box.h + 10}) &&
      (std::abs(x - (emitter.center.x + .5f) * canvas.w / 320) > 5 ||
       std::abs(y - (emitter.center.y + .5f) * canvas.h / 200) > 5)) {
    auto edge = [](float pos, float start, float size) {
      if (std::abs(pos - start) <= 5) return -1;
      return std::abs(pos - (start + size)) <= 5 ? 1 : 0;
    };
    extent_edge_ = {emitter.width ? edge(x, box.x, box.w) : 0, emitter.height ? edge(y, box.y, box.h) : 0};
    if (extent_edge_.x || extent_edge_.y) {
      drag_ = Drag::StarExtent;
      extent_start_ = {int(x * 320 / canvas.w), int(y * 200 / canvas.h)};
      extent_size_ = {emitter.width, emitter.height};
    }
  }
  if (!scripts.EmitterEdited()) scripts.SetEmitter(StarEmitter{});
  MoveStarOrigin(x, y);
}

void Controls::EmitterPanel(const SDL_FPoint* press, float x) {
  auto emitter = scripts.Emitter();
  bool edited = scripts.EmitterEdited();
  auto button = [&](int dx, int y, int width, const char* name, bool active = false) {
    return LiveButton(press, {x + dx, float(y), float(width), 24}, name, active);
  };
  if (!press) {
    Text(x, 128, "Center", 13, muted);
    Text(x, 159, "Spread", 13, muted);
  }
  for (int i = 0; i < 2; ++i)
    if (button(59 + 124 * i, 123, 120, i ? "Follow mouse" : "Click to place", edited && emitter.follow_mouse == bool(i))) {
      if (!edited) emitter.width = emitter.height = 0;
      emitter.follow_mouse = i != 0;
      scripts.SetEmitter(emitter);
    }
  constexpr const char* names[] = {"Random", "Sweep", "Orbit"};
  for (int i = 0; i < 3; ++i)
    if (button(59 + 83 * i, 154, 79, names[i], edited && emitter.spread == StarSpread(i))) {
      emitter.spread = StarSpread(i);
      scripts.SetEmitter(emitter);
    }
  for (int axis = 0; axis < 2; ++axis)
    if (auto value = LiveSlider(press, x, 190.f + 28 * axis, axis ? "Height" : "Width", 0, axis ? 200 : 320,
                                axis ? emitter.height : emitter.width, edited, Drag::EmitterSlider, emitter_slider_, axis)) {
      (axis ? emitter.height : emitter.width) = *value;
      scripts.SetEmitter(emitter);
    }
  if (button(0, 248, 78, "Point")) {
    emitter.width = emitter.height = 0;
    scripts.SetEmitter(emitter);
  }
  if (button(83, 248, 98, "Full canvas")) {
    emitter.center = {160, 100};
    emitter.width = 320;
    emitter.height = 200;
    scripts.SetEmitter(emitter);
  }
  if (press) return;
  Text(x, 279, emitter.follow_mouse ? "Move over the canvas to steer the emitter." :
       "Click to place. Drag the edges to resize.", 13, muted);
  if (!edited) return;
  auto box = EmitterBox(emitter);
  auto canvas = Canvas();
  Colour(renderer_, muted);
  SDL_RenderRect(renderer_, &box);
  if (!emitter.follow_mouse) {
    auto handle = [&](float px, float py) {
      Fill({std::clamp(px - 2, 0.f, canvas.w - 4), std::clamp(py - 2, 0.f, canvas.h - 4), 4, 4}, muted);
    };
    if (emitter.width) {
      handle(box.x, box.y + box.h / 2);
      handle(box.x + box.w, box.y + box.h / 2);
    }
    if (emitter.height) {
      handle(box.x + box.w / 2, box.y);
      handle(box.x + box.w / 2, box.y + box.h);
    }
  }
  float cx = (emitter.center.x + .5f) * canvas.w / 320, cy = (emitter.center.y + .5f) * canvas.h / 200;
  Line(std::max(0.f, cx - 5), cy, std::min(canvas.w - 1, cx + 5), cy, accent);
  Line(cx, std::max(0.f, cy - 5), cx, std::min(canvas.h - 1, cy + 5), accent);
}

void Controls::MoveStarSlider(float x) {
  const auto& slider = star_sliders[star_slider_];
  if (slider.field == StarParam::Spin) {
    auto spin = scripts.Spin();
    spin.degrees_per_second = LiveSliderValue(x, width_ - PanelWidth() + 16, 0,
                                              full_spin_range_ ? StarSpin::max_speed : slider.high);
    scripts.SetSpin(spin);
    return;
  }
  scripts.SetStarValue(slider.field, LiveSliderValue(x, width_ - PanelWidth() + 16, slider.low, slider.high));
}

void Controls::StarPanel(const SDL_FPoint* press) {
  const float x = width_ - PanelWidth() + 16;
  if (LiveButton(press, {x + 192, 14, 74, 25}, "Examples")) {
    panel_ = Panel::Scripts;
    return;
  }
  if (LiveButton(press, {x, 49, 99, 26}, "Start emission", scripts.StarEmitting()))
    scripts.SetStarEmission(true);
  if (LiveButton(press, {x + 103, 49, 99, 26}, "Stop emission")) scripts.SetStarEmission(false);
  if (LiveButton(press, {x + 226, 49, 86, 26}, "Clear stars")) scripts.ClearStars();
  constexpr const char* pages[] = {"Emitter", "Motion", "Colour & trail"};
  for (int i = 0; i < 3; ++i)
    if (LiveButton(press, {x + i * 105, 87, 101, 26}, pages[i], star_page_ == StarPage(i)))
      star_page_ = StarPage(i);

  const float step = std::clamp((height_ - dock - 216.f) / 5, 26.f, 40.f);
  bool appearance = star_page_ == StarPage::Appearance;
  if (star_page_ == StarPage::Emitter) EmitterPanel(press, x);
  int first = appearance ? 5 : 0, end = appearance ? int(std::size(star_sliders)) : star_page_ == StarPage::Motion ? 5 : 0;
  for (int i = first; i < end; ++i) {
    const auto& slider = star_sliders[i];
    float y = 126.f + (i - first) * step;
    if (slider.field == StarParam::Spin) {
      auto spin = scripts.Spin();
      int high = full_spin_range_ ? StarSpin::max_speed : slider.high;
      if (auto speed = LiveSlider(press, x, y, slider.name, 0, high, spin.degrees_per_second,
                                  scripts.StarEdited(StarParam::Spin), Drag::StarSlider, star_slider_, i)) {
        scripts.SetSpin({*speed, spin.reverse});
        return;
      }
      if (LiveButton(press, {x, y + 26, 88, 24}, "Fine 360", !full_spin_range_)) {
        full_spin_range_ = false;
        if (spin.degrees_per_second > slider.high) scripts.SetSpin({slider.high, spin.reverse});
      }
      if (LiveButton(press, {x + 92, y + 26, 98, 24}, "Full 9000", full_spin_range_))
        full_spin_range_ = true;
      if (LiveButton(press, {x + 214, y + 26, 98, 24}, "Reverse", spin.reverse))
        scripts.SetSpin({spin.degrees_per_second, !spin.reverse});
      continue;
    }
    if (auto edit =
            LiveSlider(press, x, y, slider.name, slider.low, slider.high, scripts.StarValue(slider.field),
                       scripts.StarEdited(slider.field), Drag::StarSlider, star_slider_, i)) {
      scripts.SetStarValue(slider.field, *edit);
      return;
    }
  }
  if (appearance) {
    const auto colours = scripts.Displayed(palette.colours);
    for (int row = 0; row < 2; ++row) {
      StarParam field = row == 0 ? StarParam::FirstColour : StarParam::LastColour;
      float y = 137 + 3 * step + row * 32;
      if (!press)
        Text(x, y + 2, row == 0 ? "Colour from" : "Colour to", 14, scripts.StarEdited(field) ? accent : ink);
      for (int i = 0; i < 16; ++i) {
        SDL_FRect box{x + 88 + i * 14.f, y, 14, 23};
        if (press && Inside(press->x, press->y, box)) {
          scripts.SetStarValue(field, i);
          return;
        }
        if (!press) {
          Fill({box.x, y, 13, 18}, colours[i]);
          if (scripts.StarValue(field) == i) Fill({box.x, y + 20, 13, 3}, ink);
        }
      }
    }
  }
  float bottom = 173 + 5 * step;
  bool edited = scripts.HasStarEdits();
  if (LiveButton(press, {x, bottom, 95, 25}, "Follow KML", false, edited)) scripts.FollowStarfield();
  if (!press) Text(x + 103, bottom + 4, edited ? "Live starfield edits" : "Following KML", 12, muted);
  if (appearance) DotShapeButtons(press, x, bottom + 34, 5);
}

void Controls::DrawLevelThumbnail(const Patterns& patterns, int level, SDL_FRect bounds) {
  const float unit = std::min(bounds.w, bounds.h) / (2 * patterns.decay_radius + 1);
  for (const auto& p : patterns.decay) {
    if (p.level != level) continue;
    SDL_FRect box{bounds.x + bounds.w / 2 + (p.dx - p.width / 2) * unit,
                  bounds.y + bounds.h / 2 + (p.dy - p.height / 2) * unit, std::max(1.f, p.width * unit),
                  std::max(1.f, p.height * unit)},
        clipped;
    if (SDL_GetRectIntersectionFloat(&bounds, &box, &clipped)) Fill(clipped, palette.colours[p.colour]);
  }
}
void Controls::DrawLinePanel(const LinePattern& line) {
  const float x = width_ - side + 20;
  Text(x, 45, "Repeating mask", 14, muted);
  for (int i = 0; i < 16; ++i) {
    const float tx = x + (i % 8) * 26, ty = 68 + (i / 8) * 26;
    const int slot = line.mask[i];
    Fill({tx, ty, 24, 22}, slot < 0 ? field : palette.colours[slot]);
    if (slot < 0) Line(tx + 6, ty + 16, tx + 17, ty + 5, dim);
    if (i == line_slot_) Fill({tx, ty + 22, 24, 2}, accent);
  }
  char label[48];
  const int slot = line.mask[line_slot_];
  if (slot < 0)
    std::snprintf(label, sizeof(label), "Step %d    /    Gap", line_slot_ + 1);
  else
    std::snprintf(label, sizeof(label), "Step %d    /    Colour %02d", line_slot_ + 1, slot);
  Text(x, 124, label, 14, ink);
  Fill({x + 161, 120, 47, 24}, dock_bg);
  Text(x + 170, 123, "Gap", 13, slot < 0 ? accent : ink);
  for (int i = 0; i < 16; ++i) {
    Fill({x + 13 * i, 152, 13, 15}, palette.colours[i]);
    if (slot == i) Fill({x + 13 * i, 169, 13, 2}, accent);
  }
  Fill({x, 184, 100, 31}, dock_bg);
  Text(x + 12, 189, "Rotate left", 14, ink);
  Fill({x + 108, 184, 100, 31}, dock_bg);
  Text(x + 119, 189, "Rotate right", 14, ink);

  const int values[] = {line.length, line.trailback, delay_ticks};
  const char* names[] = {"Maximum length", "Endpoint", "Line hold"};
  for (int i = 0; i < 3; ++i) {
    const float top = 221 + 42 * i, track = top + 26;
    Text(x, top, names[i], 14, muted);
    if (i == 0)
      std::snprintf(label, sizeof(label), "%d pixels", values[i]);
    else if (i == 1 && !values[i])
      std::snprintf(label, sizeof(label), "Centre");
    else if (i == 1)
      std::snprintf(label, sizeof(label), "Trail %d ms", values[i] * 20);
    else
      std::snprintf(label, sizeof(label), "%d ms", values[i] * 20);
    Text(x + 121, top, label, 14, ink);
    const float fraction = float(values[i] - line_minimum[i]) / (line_maximum[i] - line_minimum[i]);
    DrawStepSlider(x, track, fraction);
  }
  DotShapeButtons(nullptr, x, 347, int(Effect::Line));
}

void Controls::AdjustLineSlider(float x, int nudge, LinePattern& line) {
  int* values[] = {&line.length, &line.trailback, &delay_ticks};
  int& value = *values[line_slider_];
  const int lo = line_minimum[line_slider_], hi = line_maximum[line_slider_];
  value = StepSliderValue(x, nudge, value, lo, hi);
}

int Controls::StepSliderValue(float x, int nudge, int value, int lo, int hi) const {
  if (nudge) return std::clamp(value + nudge, lo, hi);
  const float t = std::clamp((x - (width_ - side + 49)) / step_track_width, 0.f, 1.f);
  return lo + int(std::round(t * (hi - lo)));
}

void Controls::DrawStepSlider(float x, float track, float fraction) {
  Fill({x, track - 8, 20, 18}, dock_bg);
  Line(x + 6, track + 1, x + 14, track + 1, muted);
  Fill({x + 29, track, step_track_width, 3}, edge);
  Dot(renderer_, x + 29 + fraction * step_track_width, track + 1, 5, accent);
  Fill({x + 188, track - 8, 20, 18}, dock_bg);
  Line(x + 194, track + 1, x + 202, track + 1, muted);
  Line(x + 198, track - 3, x + 198, track + 5, muted);
}

void Controls::PressLinePanel(float x, float y, Patterns& patterns) {
  const float left = width_ - side + 20;
  auto& mask = patterns.line.mask;
  if (Inside(x, y, {left, 68, 208, 52})) {
    line_slot_ = int((x - left) / 26) + 8 * int((y - 68) / 26);
  } else if (Inside(x, y, {left + 161, 120, 47, 24})) {
    mask[line_slot_] = -1;
  } else if (Inside(x, y, {left, 150, 208, 23})) {
    mask[line_slot_] = int((x - left) / 13);
  } else if (Inside(x, y, {left, 184, 100, 31})) {
    std::rotate(mask.begin(), mask.begin() + 1, mask.end());
  } else if (Inside(x, y, {left + 108, 184, 100, 31})) {
    std::rotate(mask.begin(), mask.end() - 1, mask.end());
  } else {
    for (int i = 0; i < 3; ++i) {
      const float track = 247 + 42 * i;
      if (!Inside(x, y, {left, track - 10, 208, 22})) continue;
      line_slider_ = i;
      if (x < left + 23)
        AdjustLineSlider(x, -1, patterns.line);
      else if (x >= left + 185)
        AdjustLineSlider(x, 1, patterns.line);
      else {
        drag_ = Drag::LineSlider;
        AdjustLineSlider(x, 0, patterns.line);
      }
      return;
    }
  }
}
void Controls::AdjustTiming(float x, int nudge, bool rest) {
  int& value = rest ? timing.off_ticks : timing.on_ticks;
  const int next = StepSliderValue(x, nudge, value, 0, StrokeTiming::kMaxTicks);
  if (value != next) {
    value = next;
    timing.enabled = true;
  }
}

void Controls::DrawTimingPanel(const Gesture& gesture) {
  const float x = width_ - side + 20;
  const char* modes[] = {"Continuous", "Timed"};
  for (int i = 0; i < 2; ++i) {
    float tx = x + 106 * i;
    bool selected = timing.enabled == bool(i);
    Fill({tx, 54, 101, 33}, selected ? edge : dock_bg);
    Text(tx + 10, 60, modes[i], 15, selected ? ink : muted);
    if (selected) Fill({tx, 85, 101, 2}, accent);
  }
  char label[48];
  for (int i = 0; i < 2; ++i) {
    const int value = i == 0 ? timing.on_ticks : timing.off_ticks;
    const float top = 110 + 60 * i;
    Text(x, top, i == 0 ? "Paint" : "Rest", 15, ink);
    std::snprintf(label, sizeof(label), "%d %s / %d ms", value, value == 1 ? "tick" : "ticks", value * 20);
    Text(x + 95, top, label, 13, muted);
    DrawStepSlider(x, top + 28, float(value) / StrokeTiming::kMaxTicks);
  }
  const bool continuous = !timing.enabled || timing.off_ticks == 0;
  const int count = continuous ? 1 : timing.on_ticks + timing.off_ticks;
  if (continuous)
    std::snprintf(label, sizeof(label), "One pattern every 20 ms");
  else if (timing.on_ticks == 0)
    std::snprintf(label, sizeof(label), "Rest only");
  else
    std::snprintf(label, sizeof(label), "Cycle   /   %d ms", count * 20);
  Text(x, 240, label, 15, ink);
  const float cell = (side - 40) / count;
  for (int i = 0; i < count; ++i) {
    const float gap = std::min(2.f, cell * .15f);
    Fill({x + cell * i, 268, cell - gap, 19}, timing.Emits(i) ? accent : edge);
  }
  if (auto sample = gesture.CurrentSample()) {
    float tx = x + cell * (*sample % count);
    Fill({tx, 290, std::max(2.f, cell - 1), 3}, ink);
  }
  Text(x, 310, "Each tick lasts 20 ms.", 13, muted);
  Text(x, 330, "Press B to switch modes.", 13, muted);
}

bool Controls::EditingPostSymmetry() const { return panel_ == Panel::Symmetry && post_symmetry_; }

SymmetryStage Controls::DockSymmetry() const {
  return scripts.UsingScopeSymmetry() ? scripts.PlotSymmetry(EditingPostSymmetry())
                                      : SymmetryStage{symmetry_mask, mirror};
}

void Controls::SetDockSymmetry(SymmetryStage stage) {
  bool post = scripts.UsingScopeSymmetry() && EditingPostSymmetry();
  if (scripts.UsingScopeSymmetry()) {
    auto previous = scripts.PlotSymmetry(post);
    if (before_edit_ && previous != stage)
      before_edit_->plot_edit = PlotSymmetryEdit{scripts.BankRevision(), post, previous};
    scripts.SetPlotSymmetry(post, stage);
  }
  if (!post) {
    symmetry_mask = stage.mask;
    mirror = stage.enabled;
  }
}

void Controls::ToggleSymmetry() {
  auto stage = DockSymmetry();
  SetDockSymmetry({stage.mask, !stage.enabled});
}

void Controls::DrawSymmetryPanel() {
  const float x = width_ - side + 20;
  const auto stage = DockSymmetry();
  if (scripts.UsingScopeSymmetry()) {
    LiveButton(nullptr, {x, 47, 65, 24}, "Pre-sym", !post_symmetry_);
    LiveButton(nullptr, {x + 69, 47, 76, 24}, "Post-sym", post_symmetry_);
    LiveButton(nullptr, {x + 152, 47, 56, 24}, stage.enabled ? "On" : "Off", stage.enabled);
  } else
    Text(x, 50, "Click a point to toggle its copy", 14, ink);
  Fill({x, 79, 208, 146}, field);
  Line(x + 104, 79, x + 104, 225, edge);
  Line(x, 152, x + 208, 152, edge);
  for (int i = 0; i < 8; ++i) {
    auto rect = SymmetryTarget(x, i);
    const bool selected = stage.mask & (1 << i);
    Dot(renderer_, rect.x + 12, rect.y + 12, 7, selected ? (stage.enabled ? accent : muted) : edge);
    if (!selected) Dot(renderer_, rect.x + 12, rect.y + 12, 4, field);
    if (i == 0) {
      Colour(renderer_, muted);
      SDL_RenderRect(renderer_, &rect);
    }
  }
  Text(x, 229, "Square marks the pointer", 13, muted);
  for (int i = 0; i < int(symmetry_presets.size()); ++i) {
    const auto rect = PresetButton(x, i);
    const bool selected =
        symmetry_presets[i].mask == stage.mask && (stage.enabled || scripts.UsingScopeSymmetry());
    Fill(rect, selected ? edge : dock_bg);
    Text(rect.x + 6, rect.y + 5, symmetry_presets[i].name, 14, selected ? accent : ink);
  }
}

void Controls::PressSymmetryPanel(float x, float y) {
  const float start = width_ - side + 20;
  const auto stage = DockSymmetry();
  if (scripts.UsingScopeSymmetry()) {
    if (Inside(x, y, {start, 47, 65, 24})) {
      post_symmetry_ = false;
      return;
    }
    if (Inside(x, y, {start + 69, 47, 76, 24})) {
      post_symmetry_ = true;
      return;
    }
    if (Inside(x, y, {start + 152, 47, 56, 24})) {
      ToggleSymmetry();
      return;
    }
  }
  bool enabled = !scripts.UsingScopeSymmetry() || stage.enabled;
  for (int i = 0; i < 8; ++i) {
    if (Inside(x, y, SymmetryTarget(start, i))) {
      SetDockSymmetry({stage.mask ^ (1 << i), enabled});
      return;
    }
  }
  for (int i = 0; i < int(symmetry_presets.size()); ++i) {
    if (Inside(x, y, PresetButton(start, i))) {
      SetDockSymmetry({symmetry_presets[i].mask, enabled});
      return;
    }
  }
}

void Controls::DrawRotationTools(const Patterns& patterns) {
  const auto g = Grid();
  const float x = width_ - side + 20, y = g.y + g.h + 8;
  auto button = [&](float row, int i, int count, const char* label, SDL_Color colour, bool selected = false) {
    auto bounds = RotationButton(x, row, i, count);
    Fill(bounds, selected ? edge : dock_bg);
    Text(bounds.x + 6, bounds.y + 5, label, 13, colour);
  };
  const bool decay = effect == Effect::Decay;
  if (decay) {
    char level[20];
    std::snprintf(level, sizeof(level), "Level %d", level_ + 1);
    button(45, 0, 2, level, rotate_all_levels_ ? ink : accent, !rotate_all_levels_);
    button(45, 1, 2, "All levels", rotate_all_levels_ ? accent : ink, rotate_all_levels_);
  } else {
    const char* targets[] = {"Positions", "Velocities", "Both"};
    for (int i = 0; i < 3; ++i) {
      const bool selected = rotation_target_ == static_cast<RotationTarget>(i);
      button(45, i, 3, targets[i], selected ? accent : ink, selected);
    }
  }
  const bool pivot_enabled = decay || rotation_target_ != RotationTarget::Velocities;
  if (pivot_enabled) {
    const auto pivot = decay ? decay_pivot_ : rotation_pivot_;
    const float span =
        decay ? float(2 * patterns.decay_radius + 1) : g.w / OriginUnit(g.w, patterns.expandor_radius);
    const float px = g.x + g.w * (.5f + pivot.x / span);
    const float py = g.y + g.h * (.5f + pivot.y / span);
    Line(px - 6, py, px + 6, py, ink);
    Line(px, py - 6, px, py + 6, ink);
  }
  Text(x, y, "Turn angle in degrees", 14, muted);
  const char* angles[] = {"22.5", "45", "90", "180"};
  for (int i = 0; i < 4; ++i) {
    const bool selected = rotation_step_ == (1 << i);
    button(y + 22, i, 4, angles[i], selected ? accent : ink, selected);
  }
  const bool has_marks =
      decay ? std::any_of(patterns.decay.begin(), patterns.decay.end(),
                          [&](const auto& mark) { return rotate_all_levels_ || mark.level == level_; })
            : !patterns.expandor.empty();
  const auto turn_colour = has_marks ? ink : dim;
  button(y + 58, 0, 2, "Turn left", turn_colour);
  button(y + 58, 1, 2, "Turn right", turn_colour);
  button(y + 96, 0, 2, "Centre pivot", pivot_enabled ? ink : dim);
  button(y + 96, 1, 2, decay ? "Edit marks" : "Edit points", ink);
  if (rotation_result_ == RotationResult::OutsideGrid) {
    Text(x, y + 131, decay ? "Turn puts a mark off the grid" : "Turn exceeds the pattern limits", 13,
         points[2]);
  } else if (rotation_result_ == RotationResult::SharedCell) {
    Text(x, y + 131, "Two marks would share a cell", 13, points[2]);
  } else if (!has_marks) {
    Text(x, y + 131, "No marks to rotate", 13, muted);
  } else if (pivot_enabled) {
    Text(x, y + 131, "Click the grid to set the pivot", 13, muted);
  }
}

void Controls::PressRotation(float x, float y, Patterns& patterns) {
  const auto g = Grid();
  const float start = width_ - side + 20, row = g.y + g.h + 8;
  const bool decay = effect == Effect::Decay;
  rotation_result_ = RotationResult::Applied;
  if (decay) {
    for (int i = 0; i < 2; ++i)
      if (Inside(x, y, RotationButton(start, 45, i, 2))) rotate_all_levels_ = i == 1;
  } else {
    for (int i = 0; i < 3; ++i)
      if (Inside(x, y, RotationButton(start, 45, i, 3))) rotation_target_ = static_cast<RotationTarget>(i);
  }
  for (int i = 0; i < 4; ++i)
    if (Inside(x, y, RotationButton(start, row + 22, i, 4))) rotation_step_ = 1 << i;
  const bool pivot_enabled = decay || rotation_target_ != RotationTarget::Velocities;
  auto& pivot = decay ? decay_pivot_ : rotation_pivot_;
  const int radius = decay ? patterns.decay_radius : patterns.expandor_radius;
  if (Inside(x, y, g) && pivot_enabled) {
    if (decay) {
      pivot = {int((x - g.x) * (radius * 2 + 1) / g.w) - radius,
               int((y - g.y) * (radius * 2 + 1) / g.h) - radius};
    } else {
      pivot.x = std::clamp(int(std::lround((x - g.x - g.w / 2) / OriginUnit(g.w, radius))), -radius, radius);
      pivot.y = std::clamp(int(std::lround((y - g.y - g.h / 2) / OriginUnit(g.h, radius))), -radius, radius);
    }
  }
  for (int i = 0; i < 2; ++i) {
    if (!Inside(x, y, RotationButton(start, row + 58, i, 2))) continue;
    const int step = i ? rotation_step_ : -rotation_step_;
    if (decay) {
      const int selected = SelectedDecayMark(patterns);
      rotation_result_ = patterns.RotateDecay(step, pivot.x, pivot.y,
                                              rotate_all_levels_ ? std::nullopt : std::optional{level_});
      if (selected >= 0 && rotation_result_ == RotationResult::Applied) {
        const auto& mark = patterns.decay[selected];
        decay_cell_ = {DecayCell(mark.dx), DecayCell(mark.dy)};
      }
    } else if (!patterns.RotateExpandor(step, rotation_target_, pivot.x, pivot.y)) {
      rotation_result_ = RotationResult::OutsideGrid;
    }
  }
  if (Inside(x, y, RotationButton(start, row + 96, 0, 2)) && pivot_enabled) pivot = {};
  if (Inside(x, y, RotationButton(start, row + 96, 1, 2))) panel_ = Panel::Pattern;
}

namespace {
SDL_FRect BankAction(float x, int action) {
  return {x + (action % 2) * 106, 75.f + (action / 2) * 35, 101, 30};
}
SDL_FRect BankTile(float x, int index) {
  return {x + (index % 4) * 53, 154.f + (index % 16 / 4) * 41, 49, 37};
}
SDL_FRect BankPageButton(float x, int direction) { return {x + (direction > 0 ? 139 : 0), 328, 69, 28}; }
}  // namespace

void Controls::DrawSlot(const DecayPattern& pattern, SDL_FRect area, const PaletteColours& shown) {
  // An overview only has a few hundred pixels, even for a bank of dense patterns.
  const auto stride = std::max<std::size_t>(1, (pattern.decay.size() + 95) / 96);
  for (std::size_t i = 0; i < pattern.decay.size(); i += stride) {
    const auto& mark = pattern.decay[i];
    Fill({area.x + (mark.dx + pattern.decay_radius) * (area.w - 2) / (2 * pattern.decay_radius),
          area.y + (mark.dy + pattern.decay_radius) * (area.h - 2) / (2 * pattern.decay_radius), 2, 2},
         shown[mark.colour]);
  }
}

void Controls::DrawSlot(const ExpandorPattern& pattern, SDL_FRect area, const PaletteColours& shown) {
  for (const auto& point : pattern.expandor) {
    const float x = area.x + area.w * (.5f + point.dx / (2 * pattern.expandor_radius + 4)),
                y = area.y + area.h * (.5f + point.dy / (2 * pattern.expandor_radius + 4));
    Line(x, y, std::clamp(x + point.vx * 2, area.x, area.x + area.w - 1),
         std::clamp(y + point.vy * 2, area.y, area.y + area.h - 1), shown[point.colour]);
    Fill({x, y, 2, 2}, shown[point.colour]);
  }
}

void Controls::DrawSlot(const LineDefinition& pattern, SDL_FRect area, const PaletteColours& shown) {
  const float step = area.w / 16;
  for (int i = 0; i < 16; ++i) {
    int colour = pattern.line.mask[i];
    if (colour >= 0) Fill({area.x + i * step, area.y + area.h / 2 - 3, step, 6}, shown[colour]);
  }
}

void Controls::DrawBank(const Patterns& patterns, const PaletteColours& shown) {
  const float x = width_ - side + 20;
  Patterns::Visit(patterns, effect, [&](const auto& bank) {
    const int count = bank.Count(), pages = (count + 15) / 16;
    const char* names[] = {"Decay", "Expandor", "Line"};
    char label[48];
    std::snprintf(label, sizeof(label), "%s    %d / %d", names[static_cast<int>(effect)], bank.selected + 1,
                  count);
    Text(x, 47, label, 16, ink);
    const char* actions[] = {"New blank", "Duplicate", "Edit pattern", "Remove"};
    for (int i = 0; i < 4; ++i) {
      auto b = BankAction(x, i);
      const bool enabled = i < 2 ? count < kPatternSlots : i == 2 || count > 1;
      Fill(b, dock_bg);
      Text(b.x + 8, b.y + 5, actions[i], 14, enabled ? ink : dim);
    }
    for (int i = bank_page_ * 16; i < std::min(count, (bank_page_ + 1) * 16); ++i) {
      const auto b = BankTile(x, i);
      const bool active = i == bank.selected;
      Fill(b, active ? edge : dock_bg);
      std::snprintf(label, sizeof(label), "%d", i + 1);
      Text(b.x + 3, b.y, label, 11, active ? accent : muted);
      DrawSlot(bank.At(i), {b.x + 4, b.y + 13, b.w - 8, b.h - 17}, shown);
      if (active) Fill({b.x, b.y + b.h - 2, b.w, 2}, accent);
    }
    if (pages > 1) {
      for (int direction : {-1, 1}) {
        auto b = BankPageButton(x, direction);
        Fill(b, dock_bg);
        const int target = bank_page_ + direction;
        Text(b.x + 8, b.y + 5, direction < 0 ? "Previous" : "Next", 13,
             target >= 0 && target < pages ? ink : dim);
      }
      std::snprintf(label, sizeof(label), "%d / %d", bank_page_ + 1, pages);
      Text(x + 89, 333, label, 13, muted);
    }
  });
}

void Controls::PressBank(float x, float y, Patterns& patterns) {
  const float start = width_ - side + 20;
  Patterns::Visit(patterns, effect, [&](auto& bank) {
    const int count = bank.Count();
    for (int i = bank_page_ * 16; i < std::min(count, (bank_page_ + 1) * 16); ++i) {
      if (!Inside(x, y, BankTile(start, i)) || i == bank.selected) continue;
      bank.SelectSlot(i);
      SlotChanged(i);
      return;
    }
    for (int i = 0; i < 4; ++i) {
      if (!Inside(x, y, BankAction(start, i))) continue;
      if (i == 2)
        panel_ = Panel::Pattern;
      else if (i == 3)
        bank.RemoveSelected();
      else
        bank.Append(i == 1);
      if (count != bank.Count()) SlotChanged(bank.selected);
      return;
    }
    for (int direction : {-1, 1})
      if (Inside(x, y, BankPageButton(start, direction)))
        bank_page_ = std::clamp(bank_page_ + direction, 0, (count - 1) / 16);
  });
}

void Controls::DrawPanel(const Patterns& patterns, const Gesture& gesture, const PaletteColours& shown) {
  const float left = width_ - PanelWidth(), x = left + 20;
  Fill({left, 0, PanelWidth(), height_ - dock}, panel_bg);
  Line(left, 0, left, height_ - dock, edge);
  const bool decay = effect == Effect::Decay;
  Text(x, 13,
       panel_ == Panel::Bank          ? "Bank"
       : panel_ == Panel::Rotation    ? "Rotate"
       : panel_ == Panel::Symmetry    ? "Symmetry"
       : panel_ == Panel::Timing      ? "Timing"
       : panel_ == Panel::Levels      ? "Levels"
       : panel_ == Panel::Scripts     ? "Scripts & Examples"
       : panel_ == Panel::DotStyle ? "Dot settings"
       : panel_ == Panel::Tools ? "Tools"
       : panel_ == Panel::Scope       ? "Sillyscope"
       : panel_ == Panel::Starfield   ? "Starfield"
       : panel_ == Panel::Video       ? "Video Sequencer"
       : panel_ == Panel::Waves       ? (wave_page_ == WavePage::Draw ? "Waveform Builder" : "Oscillator FX")
       : panel_ == Panel::Files       ? "Files"
       : panel_ == Panel::Palette     ? "Palette"
       : effect == Effect::Line       ? "Line"
       : decay                        ? "Decay"
                                      : "Expandor",
       panel_ == Panel::Symmetry ? 20 : 23, ink);
  if (decay && panel_ == Panel::Pattern) Text(left + 79, 18, "Levels", 13, accent);
  if (PanelHasUndo()) {
    Text(width_ - 123, 18, "Undo", 13, undo_.empty() ? dim : ink);
    Text(width_ - 83, 18, "Redo", 13, redo_.empty() ? dim : ink);
  }
  Line(width_ - 32, 22, width_ - 22, 32, muted);
  Line(width_ - 22, 22, width_ - 32, 32, muted);
  const auto g = Grid();
  if (panel_ == Panel::Waves) {
    WavePanel(nullptr);
    return;
  }
  if (panel_ == Panel::Video) {
    VideoPanel(nullptr, 0);
    return;
  }
  if (panel_ == Panel::Starfield) {
    StarPanel(nullptr);
    return;
  }
  if (panel_ == Panel::Scope) {
    ScopePanel(nullptr);
    return;
  }
  if (panel_ == Panel::Bank) {
    DrawBank(patterns, shown);
    return;
  }
  if (panel_ == Panel::Symmetry) {
    DrawSymmetryPanel();
    return;
  }
  if (panel_ == Panel::Timing) {
    DrawTimingPanel(gesture);
    return;
  }
  if (panel_ == Panel::Levels) {
    char label[32];
    std::snprintf(label, sizeof(label), "Decay level %d of %d", level_ + 1, patterns.decay_levels);
    Text(x, 51, label, 14, muted);
    for (int i = 0; i < patterns.decay_levels; ++i) {
      const float tx = x + (i % 4) * 53, ty = 82 + (i / 4) * 41;
      Fill({tx, ty, 49, 37}, i == level_ ? edge : dock_bg);
      std::snprintf(label, sizeof(label), "%d", i + 1);
      Text(tx + 3, ty + 1, label, 11, muted);
      DrawLevelThumbnail(patterns, i, {tx + 11, ty + 3, 35, 31});
      if (i == level_) Fill({tx, ty + 35, 49, 2}, accent);
    }
    const bool room = patterns.decay_levels < Patterns::kMaxDecayLevels;
    const char* actions[] = {"Insert blank", "Duplicate", "Remove", "Edit marks"};
    for (int i = 0; i < 4; ++i) {
      const float tx = x + (i % 2) * 106, ty = 256 + (i / 2) * 42;
      Fill({tx, ty, 101, 35}, dock_bg);
      const bool enabled = i < 2 ? room : i == 2 ? patterns.decay_levels > 1 : true;
      Text(tx + 10, ty + 7, actions[i], 15, enabled ? ink : dim);
    }
    return;
  }
  if (panel_ == Panel::Scripts) {
    ScriptPanel(left, nullptr, nullptr);
    return;
  }
  if (panel_ == Panel::DotStyle) {
    DotStylePanel(nullptr);
    return;
  }
  if (panel_ == Panel::Tools) {
    ToolMenu(nullptr);
    return;
  }
  if (panel_ == Panel::Files) {
    FilePanel(nullptr, nullptr);
    return;
  }
  if (panel_ == Panel::Palette) {
    const float sw = (side - 40) / 15;
    char label[40];
    const auto c = palette.colours[colour_];
    std::snprintf(label, sizeof(label), "%02d    #%02X%02X%02X", colour_, c.r, c.g, c.b);
    Text(x, 49, gradient_armed_ ? "Pick end colour" : label, 14, ink);
    Fill({x + 112, 45, 96, 24}, dock_bg);
    Text(x + 121, 47, gradient_armed_ ? "Cancel" : "Fill gradient", 14, gradient_armed_ ? accent : ink);
    for (int i = 1; i <= 15; ++i) {
      const float start = x + (i - 1) * sw;
      Fill({start, 74, sw + .4f, 23}, palette.colours[i]);
      if (i == colour_) Fill({start, 100, sw, 3}, ink);
    }
    const int channels[] = {c.r, c.g, c.b};
    const char* names[] = {"R", "G", "B"};
    for (int i = 0; i < 3; ++i) {
      float y = 125.f + i * 27;
      Text(x, y - 10, names[i], 13, muted);
      Fill({x + 22, y, side - 100, 3}, edge);
      Dot(renderer_, x + 22 + (side - 100) * channels[i] / 255.f, y + 1, 5, ink);
      std::snprintf(label, sizeof(label), "%d", channels[i]);
      Text(width_ - 47, y - 10, label, 13, ink);
    }
    const auto& range = palette.ranges[active_range_];
    Text(x, 201, "Cycle range", 14, muted);
    const char* tabs[] = {"A", "B", "C", "D"};
    constexpr SDL_Color range_colours[] = {
        {249, 213, 119, 255}, {244, 147, 157, 255}, {127, 224, 168, 255}, {147, 185, 255, 255}};
    for (int i = 0; i < 4; ++i) {
      const float tx = x + 84 + 31 * i;
      Fill({tx, 197, 28, 24}, active_range_ == i ? edge : dock_bg);
      Text(tx + 9, 199, tabs[i], 14, range_colours[i]);
      if (i == active_range_) Fill({tx, 219, 28, 2}, range_colours[i]);
    }
    for (int i = 1; i <= 15; ++i) Fill({x + (i - 1) * sw, 228, sw + .4f, 18}, shown[i]);
    // Keep all active spans visible while editing one, including overlapping spans.
    for (int i = 0; i < 4; ++i) {
      const auto& span = palette.ranges[i];
      if (span.running || i == active_range_)
        Fill({x + (span.first - 1) * sw, 248.f + 3 * i, span.Length() * sw, 2}, range_colours[i]);
    }
    std::snprintf(label, sizeof(label), "Cycle speed     %d steps/s", range.speed);
    Text(x, 263, label, 14, muted);
    Fill({x, 291, side - 40, 3}, edge);
    Dot(renderer_, x + (side - 40) * (range.speed - 1) / 23, 292, 5, accent);
    std::snprintf(label, sizeof(label), "%s %c", range.running ? "Pause" : "Play", 'A' + active_range_);
    const char* actions[] = {label, range.direction == 1 ? "Forward" : "Reverse",
                             cycle ? "Pause all" : "Play all"};
    for (int i = 0; i < 3; ++i) {
      Fill({x + 71 * i, 317, 66, 34}, dock_bg);
      Text(x + 6 + 71 * i, 324, actions[i], 13, ink);
    }
    Text(x, 353, "Drag the lower swatches to set the span", 12, muted);
    return;
  }
  if (effect == Effect::Line) {
    DrawLinePanel(patterns.line);
    return;
  }
  const int point_count = static_cast<int>(patterns.expandor.size());
  if (decay && panel_ != Panel::Rotation) {
    Text(x, 41, "Click to toggle marks", 13, muted);
    Text(x, 58, "Right-click to edit", 13, muted);
    const auto button = PointAction(x, 3);
    Fill(button, dock_bg);
    Text(button.x + 6, button.y + 5, "Rotate", 13, ink);
  } else if (panel_ != Panel::Rotation) {
    for (int i = 0; i < 4; ++i) {
      const auto button = PointAction(x, i);
      Fill(button, dock_bg);
      Text(button.x + 6, button.y + 5, point_actions[i], 13, PointActionEnabled(i, point_count) ? ink : dim);
    }
  }
  Fill(g, field);
  const float cx = g.x + g.w / 2, cy = g.y + g.h / 2;
  const int divisions = decay                       ? 2 * patterns.decay_radius + 1
                        : panel_ == Panel::Rotation ? 2 * patterns.expandor_radius + 2
                                                    : 8;
  for (int i = 0; i <= divisions; i += std::max(1, divisions / 25)) {
    float t = float(i) / divisions;
    Line(g.x + t * g.w, g.y, g.x + t * g.w, g.y + g.h, dock_bg);
    Line(g.x, g.y + t * g.h, g.x + g.w, g.y + t * g.h, dock_bg);
  }
  if (!decay) {
    Line(cx, g.y, cx, g.y + g.h, edge);
    Line(g.x, cy, g.x + g.w, cy, edge);
    for (int offset = 1; offset <= point_count; ++offset) {
      // Draw the selected handles last so a duplicate can be dragged away from its source.
      const int i = (point_ + offset) % point_count;
      auto a = Origin(patterns.expandor[i], patterns.expandor_radius),
           b = Tip(patterns.expandor[i], patterns.expandor_radius);
      const auto c = points[i % 4];
      Line(a.x, a.y, b.x, b.y, c);
      Fill({a.x - 4, a.y - 4, 8, 8}, c);
      Fill({a.x - 2, a.y - 2, 4, 4}, field);
      const float len = std::hypot(b.x - a.x, b.y - a.y);
      if (len > 5) {
        const float ux = (b.x - a.x) / len, uy = (b.y - a.y) / len;
        Line(b.x, b.y, b.x - 9 * ux + 4 * uy, b.y - 9 * uy - 4 * ux, c);
        Line(b.x, b.y, b.x - 9 * ux - 4 * uy, b.y - 9 * uy + 4 * ux, c);
      }
      if (len > 1) Dot(renderer_, b.x, b.y, i == point_ ? 5 : 4, c);
    }
  } else {
    const float unit = g.w / (2 * patterns.decay_radius + 1);
    for (const auto& p : patterns.decay) {
      if (panel_ == Panel::Rotation ? (!rotate_all_levels_ && p.level != level_) : p.level > level_) continue;
      SDL_FRect box{cx + (p.dx - p.width / 2) * unit, cy + (p.dy - p.height / 2) * unit, p.width * unit,
                    p.height * unit},
          clipped;
      if (!SDL_GetRectIntersectionFloat(&box, &g, &clipped)) continue;
      auto c = shown[panel_ == Panel::Rotation ? p.colour : (p.colour - (level_ - p.level)) & 15];
      if (panel_ != Panel::Rotation && p.level < level_) {
        c.r /= 2;
        c.g /= 2;
        c.b /= 2;
      }
      Fill(clipped, c);
    }
    // Centres stay visible when marks overlap or use the background colour.
    for (const auto& p : patterns.decay)
      if (p.level == level_ || (panel_ == Panel::Rotation && rotate_all_levels_))
        Dot(renderer_, cx + p.dx * unit, cy + p.dy * unit, 1, muted);
    if (panel_ != Panel::Rotation && SelectedDecayMark(patterns) >= 0) {
      SDL_FRect cell{cx + (decay_cell_.x - .5f) * unit, cy + (decay_cell_.y - .5f) * unit, unit, unit};
      Colour(renderer_, ink);
      SDL_RenderRect(renderer_, &cell);
    }
  }
  if (panel_ == Panel::Rotation) {
    DrawRotationTools(patterns);
    return;
  }
  const auto tabs = MakeTabs(g, decay ? level_ : point_, decay ? patterns.decay_levels : point_count, decay);
  const float tabw = tabs.TabWidth(), ty = tabs.row.y;
  if (tabs.page_button) {
    Text(tabs.row.x + 4, ty + 3, "<", 16, tabs.first > 0 ? ink : dim);
    Text(tabs.row.x + tabs.row.w - 14, ty + 3, ">", 16, tabs.first + tabs.count < point_count ? ink : dim);
  }
  if (!decay && !point_count) Text(x, ty + 4, "Add a point to start this pattern", 13, muted);
  for (int i = 0; i < tabs.count; ++i) {
    const int index = tabs.first + i;
    const bool selected = index == (decay ? level_ : point_);
    const float tx = tabs.row.x + tabs.page_button + tabw * i;
    Fill({tx, ty, tabw - 2, 26}, selected ? edge : dock_bg);
    if (decay) {
      DrawLevelThumbnail(patterns, index, {tx + 2, ty + 2, tabw - 6, 21});
    } else {
      char number[8];
      std::snprintf(number, sizeof(number), "%d", index + 1);
      Text(tx + 6, ty + 4, number, 13, selected ? ink : muted);
      Dot(renderer_, tx + tabw - 10, ty + 13, 4, points[index % 4]);
    }
    if (selected) Fill({tx, ty + 24, tabw - 2, 2}, accent);
  }
  const float sy = SliderY();
  Text(x, sy - 27, "Smoothing delay", 14, muted);
  char value[16];
  std::snprintf(value, sizeof(value), "%d ms", delay_ticks * 20);
  Text(width_ - 67, sy - 27, value, 14, ink);
  Fill({x, sy, side - 40, 3}, edge);
  float knob = x + (side - 40) * (delay_ticks - 1) / 11;
  Fill({x, sy, knob - x, 3}, accent);
  Dot(renderer_, knob, sy + 1, 6, accent);
  DotShapeButtons(nullptr, x, sy + 106, int(effect));
  const int mark = decay ? SelectedDecayMark(patterns) : -1;
  if (decay && mark < 0) {
    Text(x, sy + 14, "Select a mark to edit its colour and size", 12, muted);
    return;
  }
  if (decay || point_count) {
    const int slot = decay ? patterns.decay[mark].colour : patterns.expandor[point_].colour;
    std::snprintf(value, sizeof(value), "Slot %02d", slot);
    Text(x, sy + 14, "Point start colour", 14, muted);
    Text(width_ - 67, sy + 14, value, 14, ink);
    const float sw = (side - 40) / 16;
    for (int i = 0; i < 16; ++i) Fill({x + i * sw, sy + 36, sw + .25f, 15}, palette.colours[i]);
    Fill({x + slot * sw, sy + 53, sw, 2}, accent);
  }
  if (decay) {
    for (int i = 0; i < 2; ++i) {
      const float start = x + i * 110;
      const auto& p = patterns.decay[mark];
      const float size = i == 0 ? p.width : p.height;
      const int max_size = i == 0 ? 8 : 100;
      std::snprintf(value, sizeof(value), "%s  %g", i == 0 ? "Width" : "Height", double(size));
      Text(start, sy + 62, value, 14, muted);
      Fill({start, sy + 89, 98, 3}, edge);
      Dot(renderer_, start + 98 * (size - 1) / (max_size - 1), sy + 90, 5, accent);
    }
  } else {
    Text(x, sy + 62, "Pattern lifetime", 14, muted);
    std::snprintf(value, sizeof(value), "%d steps", patterns.expandor_lifetime);
    Text(width_ - 76, sy + 62, value, 14, ink);
    Fill({x, sy + 89, side - 40, 3}, edge);
    Dot(renderer_, x + (side - 40) * (patterns.expandor_lifetime - 1) / (Patterns::kMaxExpandorLifetime - 1),
        sy + 90, 6, accent);
  }
}

void Controls::Draw(const Patterns& patterns, const Gesture& gesture, const PaletteColours& shown,
                    bool fullscreen) {
  if (!visible_) return;
  if (panel_ != Panel::None) DrawPanel(patterns, gesture, shown);
  const float y = height_ - dock;
  Fill({0, y, width_, dock}, dock_bg);
  Line(0, y, width_, y, edge);
  const char* labels[Count] = {
      "Pattern", "Palette", "Symmetry", "Gesture", "Tools", "Scripts & Examples", "Files", "Display"};
  for (int i = 0; i < Count; ++i) {
    auto b = DockItem(i);
    if (i) Line(b.x, y + 10, b.x, y + dock - 10, edge);
    if (i == Tools || i == Scripts || i == Files) {
      const bool active =
          i == Tools ? (panel_ == Panel::Tools || panel_ == Panel::Scope ||
                              panel_ == Panel::Starfield || panel_ == Panel::Waves || panel_ == Panel::Video)
          : i == Scripts   ? panel_ == Panel::Scripts
                           : panel_ == Panel::Files;
      const auto colour = active ? accent : ink;
      if (i == Scripts && b.w < 137) {
        Text(b.x + 10, y + 12, "Scripts &", 15, colour);
        Text(b.x + 10, y + 32, "Examples", 15, colour);
      } else {
        Text(b.x + 10, y + 23, labels[i], 15, colour);
      }
      if (active) Fill({b.x + 10, y + 55, b.w - 20, 2}, accent);
      continue;
    }
    Text(b.x + 12, y + 7, labels[i], 12, muted);
    if (i == Pattern) {
      const float tx = b.x + b.w - 74;
      char label[20];
      const int selected = Patterns::Visit(patterns, effect, [](const auto& bank) { return bank.selected; });
      std::snprintf(label, sizeof(label), "Bank  %02d", selected + 1);
      Fill({tx, y + 3, 68, 21}, panel_ == Panel::Bank ? edge : field);
      Text(tx + 5, y + 5, label, 12, panel_ == Panel::Bank ? accent : ink);
    }
    if (i == Mirror) {
      const float tx = b.x + b.w - 37;
      Fill({tx, y + 3, 32, 21}, panel_ == Panel::Symmetry ? edge : field);
      Text(tx + 5, y + 5, "Edit", 12, panel_ == Panel::Symmetry ? accent : ink);
    }
    if (i == Loop) {
      const float tx = b.x + b.w - 52;
      Fill({tx, y + 3, 46, 21}, panel_ == Panel::Timing ? edge : field);
      Text(tx + 5, y + 5, "Timing", 12, panel_ == Panel::Timing ? accent : ink);
    }
    const float x = b.x + 12;
    if (i == Pattern) {
      const char* names[] = {"Decay", "Expandor", "Line"};
      const float offsets[] = {.05f, .36f, .77f};
      const float widths[] = {36, 58, 25};
      for (int n = 0; n < 3; ++n) {
        const bool selected = static_cast<int>(effect) == n;
        const float tx = b.x + b.w * offsets[n];
        Text(tx, y + 29, names[n], 15, selected ? accent : muted);
        if (selected) Fill({tx, y + 54, widths[n], 2}, accent);
      }
    } else if (i == Palette) {
      const float sw = (b.w - 26) / 15;
      for (int j = 0; j < 15; ++j) Fill({x + j * sw, y + 34, sw + .4f, 12}, shown[j + 1]);
    } else {
      const auto stage = DockSymmetry();
      const char* value = i == Mirror   ? (stage.enabled ? SymmetryName(stage.mask) : "Off")
                          : i == Screen ? (fullscreen ? "Windowed" : "Fullscreen")
                                        : (gesture.Recording() ? "Recording"
                                           : gesture.Looping() ? "Stop loop"
                                                               : "Loop last");
      Text(x, y + 29, value, 16,
           i == Loop && gesture.Empty()     ? dim
           : i == Loop && gesture.Looping() ? accent
                                            : ink);
    }
  }
  if (help || (gesture.Empty() && panel_ != Panel::Scope && panel_ != Panel::Starfield &&
               panel_ != Panel::Video && panel_ != Panel::Waves)) {
    Text(18, 14, "Hold left mouse to paint", 16, muted);
    if (help) {
      Text(18, 40, "1 / 2 / 3   Pattern       L   Loop       M   Mirror", 14, muted);
      Text(18, 60, "B   Burst on/off       T   Timing       C   Cycle colours", 14, muted);
      Text(18, 80, "Space   Clear       Tab   Hide UI       F11   Fullscreen       Esc   Quit", 14, muted);
      Text(18, 100, "[ / ]   Previous / next pattern in bank", 14, muted);
    }
  }
}

bool Controls::Press(float x, float y, Patterns& patterns, Gesture& gesture, double now, SDL_Window* window) {
  bool filling_gradient = std::exchange(gradient_armed_, false);
  if (panel_ == Panel::Video && video_.CurrentView() != VideoSequencer::View::Live && Inside(x, y, Canvas()))
    return true;
  if (EditingStars() && Inside(x, y, Canvas())) {
    BeginEmitterDrag(x, y);
    return true;
  }
  if (!visible_ || Inside(x, y, Canvas())) return false;
  if (PanelHasUndo() && Inside(x, y, {width_ - 131, 8, 87, 38})) {
    UndoRedo(patterns, x >= width_ - 91);
    return true;
  }
  BeginEdit(patterns);
  for (int i = 0; i < Count; ++i) {
    const auto b = DockItem(i);
    if (!Inside(x, y, b)) continue;
    switch (i) {
      case Pattern:
        if (Inside(x, y, {b.x + b.w - 77, b.y, 77, 27})) {
          bank_page_ = Patterns::Visit(patterns, effect, [](const auto& bank) { return bank.selected / 16; });
          panel_ = panel_ == Panel::Bank ? Panel::Pattern : Panel::Bank;
        } else
          Select(x < b.x + .33f * b.w   ? Effect::Decay
                 : x < b.x + .74f * b.w ? Effect::Expandor
                                        : Effect::Line);
        break;
      case Palette:
        panel_ = panel_ == Panel::Palette ? Panel::None : Panel::Palette;
        break;
      case Mirror:
        if (Inside(x, y, {b.x + b.w - 40, b.y, 40, 27})) {
          post_symmetry_ = false;
          panel_ = panel_ == Panel::Symmetry ? Panel::None : Panel::Symmetry;
        } else
          ToggleSymmetry();
        break;
      case Loop:
        if (Inside(x, y, {b.x + b.w - 55, b.y, 55, 27}))
          ToggleTiming();
        else
          gesture.Toggle(now);
        break;
      case Tools:
        panel_ = panel_ == Panel::Tools ? Panel::None : Panel::Tools;
        break;
      case Scripts:
        panel_ = panel_ == Panel::Scripts ? Panel::None : Panel::Scripts;
        if (panel_ == Panel::Scripts && scripts.name.empty()) scripts.LoadExample(0);
        break;
      case Files:
        panel_ = panel_ == Panel::Files ? Panel::None : Panel::Files;
        break;
      case Screen:
        SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
        break;
    }
    return true;
  }
  const float left = width_ - PanelWidth();
  if (Inside(x, y, {width_ - 44, 8, 40, 40})) {
    panel_ = Panel::None;
    return true;
  }
  if (panel_ == Panel::Waves) {
    SDL_FPoint press{x, y};
    WavePanel(&press);
    return true;
  }
  if (panel_ == Panel::Scope) {
    SDL_FPoint press{x, y};
    ScopePanel(&press);
    return true;
  }
  if (panel_ == Panel::Video) {
    SDL_FPoint press{x, y};
    VideoPanel(&press, now);
    return true;
  }
  if (panel_ == Panel::Starfield) {
    SDL_FPoint press{x, y};
    StarPanel(&press);
    return true;
  }
  if (panel_ == Panel::Pattern && effect == Effect::Decay && Inside(x, y, {left + 74, 8, 42, 35})) {
    panel_ = Panel::Levels;
    return true;
  }
  if (panel_ == Panel::Symmetry) {
    PressSymmetryPanel(x, y);
    return true;
  }
  if (panel_ == Panel::Rotation) {
    PressRotation(x, y, patterns);
    return true;
  }
  if (panel_ == Panel::Bank) {
    PressBank(x, y, patterns);
    return true;
  }
  if (panel_ == Panel::Timing) {
    const float start = left + 20;
    if (Inside(x, y, {start, 54, 101, 33}))
      timing.enabled = false;
    else if (Inside(x, y, {start + 106, 54, 101, 33}))
      timing.enabled = true;
    else
      for (int i = 0; i < 2; ++i) {
        if (!Inside(x, y, {start, 128.f + 60 * i, 208, 22})) continue;
        int nudge = x < start + 23 ? -1 : x >= start + 185 ? 1 : 0;
        if (!nudge) drag_ = i == 0 ? Drag::PaintTime : Drag::RestTime;
        AdjustTiming(x, nudge, i == 1);
        break;
      }
    return true;
  }
  if (panel_ == Panel::Levels) {
    const float start = left + 20;
    for (int i = 0; i < patterns.decay_levels; ++i) {
      if (Inside(x, y, {start + (i % 4) * 53, 82.f + (i / 4) * 41, 49, 37})) level_ = i;
    }
    if (Inside(x, y, {start, 256, 101, 35}) || Inside(x, y, {start + 106, 256, 101, 35})) {
      if (patterns.InsertDecayLevel(level_, x >= start + 106)) ++level_;
    } else if (Inside(x, y, {start, 298, 101, 35})) {
      if (patterns.RemoveDecayLevel(level_)) level_ = std::min(level_, patterns.decay_levels - 1);
    } else if (Inside(x, y, {start + 106, 298, 101, 35}))
      panel_ = Panel::Pattern;
    return true;
  }
  if (panel_ == Panel::Scripts) {
    SDL_FPoint press{x, y};
    ScriptPanel(left, &press, window);
    return true;
  }
  if (panel_ == Panel::DotStyle) {
    SDL_FPoint press{x, y};
    DotStylePanel(&press);
    return true;
  }
  if (panel_ == Panel::Files || panel_ == Panel::Tools) {
    SDL_FPoint press{x, y};
    if (panel_ == Panel::Files)
      FilePanel(&press, window);
    else
      ToolMenu(&press);
    return true;
  }
  if (panel_ == Panel::Palette) {
    const float start = left + 20;
    auto slot = [&] { return std::clamp(1 + int((x - start) * 15 / (side - 40)), 1, 15); };
    if (Inside(x, y, {start + 112, 45, 96, 24})) {
      gradient_armed_ = !filling_gradient;
    } else if (Inside(x, y, {start, 72, side - 40, 32})) {
      if (filling_gradient) palette.FillGradient(colour_, slot());
      colour_ = slot();
    } else if (Inside(x, y, {start + 14, 112, side - 84, 81})) {
      channel_ = std::clamp(int((y - 112) / 27), 0, 2);
      drag_ = Drag::Channel;
    } else if (Inside(x, y, {start + 84, 195, 124, 28})) {
      active_range_ = int((x - start - 84) / 31);
    } else if (Inside(x, y, {start, 225, side - 40, 35})) {
      range_anchor_ = slot();
      drag_ = Drag::Range;
    } else if (Inside(x, y, {start - 5, 280, side - 30, 24})) {
      drag_ = Drag::Speed;
    } else if (Inside(x, y, {start, 317, 66, 34})) {
      auto& r = palette.ranges[active_range_];
      r.running = !r.running;
    } else if (Inside(x, y, {start + 71, 317, 66, 34})) {
      auto& r = palette.ranges[active_range_];
      r.direction = -r.direction;
    } else if (Inside(x, y, {start + 142, 317, 66, 34})) {
      cycle = !cycle;
    }
    Move(x, y, patterns);
    return true;
  }
  if (effect == Effect::Line) {
    SDL_FPoint press{x, y};
    DotShapeButtons(&press, left + 20, 347, int(effect));
    PressLinePanel(x, y, patterns);
    return true;
  }
  if (Inside(x, y, {left + 20, SliderY() + 106, side - 40, 25})) {
    SDL_FPoint press{x, y};
    DotShapeButtons(&press, left + 20, SliderY() + 106, int(effect));
    return true;
  }
  auto g = Grid();
  const bool decay = effect == Effect::Decay;
  const int point_count = static_cast<int>(patterns.expandor.size());
  if (Inside(x, y, PointAction(left + 20, 3)) && (decay || point_count)) {
    rotation_result_ = RotationResult::Applied;
    panel_ = Panel::Rotation;
    return true;
  }
  if (!decay) {
    for (int i = 0; i < 3; ++i) {
      if (!Inside(x, y, PointAction(left + 20, i))) continue;
      if (!PointActionEnabled(i, point_count)) return true;
      auto& list = patterns.expandor;
      if (i == 2) {
        list.erase(list.begin() + point_);
        point_ = std::max(0, std::min(point_, point_count - 2));
      } else {
        const MovingPoint next = i == 0 ? MovingPoint{0, 0, 1, -1, 15} : list[point_];
        point_ = point_count ? point_ + 1 : 0;
        list.insert(list.begin() + point_, next);
      }
      return true;
    }
  }
  const auto tabs = MakeTabs(g, decay ? level_ : point_, decay ? patterns.decay_levels : point_count, decay);
  if (Inside(x, y, tabs.row) && tabs.count) {
    if (x < tabs.row.x + tabs.page_button) {
      if (tabs.first > 0) point_ = tabs.first - 1;
    } else if (x >= tabs.row.x + tabs.row.w - tabs.page_button) {
      if (tabs.first + tabs.count < point_count) point_ = tabs.first + tabs.count;
    } else {
      const int tab = std::min(tabs.count - 1, int((x - tabs.row.x - tabs.page_button) / tabs.TabWidth()));
      (decay ? level_ : point_) = tabs.first + tab;
    }
  } else if (Inside(x, y, {left + 12, SliderY() - 10, side - 24, 24})) {
    drag_ = Drag::Delay;
    Move(x, y, patterns);
  } else if (Inside(x, y, {left + 20, SliderY() + 33, side - 40, 24})) {
    const int slot = std::clamp(int((x - left - 20) * 16 / (side - 40)), 0, 15);
    if (!decay && point_count)
      patterns.expandor[point_].colour = slot;
    else if (decay) {
      if (int mark = SelectedDecayMark(patterns); mark >= 0) patterns.decay[mark].colour = slot;
    }
  } else if (decay && Inside(x, y, {left + 15, SliderY() + 80, side - 30, 22})) {
    drag_ = x < left + 125 ? Drag::MarkWidth : Drag::MarkHeight;
    Move(x, y, patterns);
  } else if (!decay && Inside(x, y, {left + 12, SliderY() + 80, side - 24, 22})) {
    drag_ = Drag::Lifetime;
    Move(x, y, patterns);
  } else if (Inside(x, y, g)) {
    if (decay) {
      PickDecayMark(x, y, patterns.decay_radius);
      const int mark = SelectedDecayMark(patterns);
      if (mark >= 0)
        patterns.decay.erase(patterns.decay.begin() + mark);
      else
        patterns.decay.push_back(
            {level_, float(decay_cell_.x), float(decay_cell_.y), 1, 1, (15 - level_) & 15});
    } else if (point_count) {
      float nearest = 12;
      drag_ = Drag::Vector;
      grab_ = {};
      for (int offset = 0, first = point_; offset < point_count; ++offset) {
        const int i = (first + offset) % point_count;
        const auto& point = patterns.expandor[i];
        for (auto handle : {Drag::Origin, Drag::Vector}) {
          const auto at = handle == Drag::Vector ? Tip(point, patterns.expandor_radius)
                                                 : Origin(point, patterns.expandor_radius);
          float distance = std::hypot(at.x - x, at.y - y);
          if (distance < nearest) {
            nearest = distance;
            point_ = i;
            drag_ = handle;
            grab_ = {at.x - x, at.y - y};
          }
        }
      }
      // A handle press just selects it. Clicking empty space sets the chosen point's velocity.
      if (nearest == 12) Move(x, y, patterns);
    }
  }
  return true;
}
void Controls::Move(float x, float y, Patterns& patterns) {
  if (drag_ == Drag::WaveSlider) {
    const auto& s = wave_sliders[wave_slider_];
    SetWaveSlider(wave_slider_, LiveSliderValue(x, width_ - PanelWidth() + 16, s.low, s.high));
    return;
  }
  if (drag_ == Drag::WaveDraw) {
    PaintWave(x, y, false);
    return;
  }
  if (drag_ == Drag::StarOrigin || drag_ == Drag::StarExtent) {
    MoveStarOrigin(x, y);
    return;
  }
  if (drag_ == Drag::EmitterSlider) {
    auto emitter = scripts.Emitter();
    int value = LiveSliderValue(x, width_ - PanelWidth() + 16, 0, emitter_slider_ ? 200 : 320);
    (emitter_slider_ ? emitter.height : emitter.width) = value;
    scripts.SetEmitter(emitter);
    return;
  }
  if (drag_ == Drag::None && scripts.EmitterFollowsMouse() && Inside(x, y, Canvas()) &&
      !EditorConsumesPointer(x, y)) MoveStarOrigin(x, y);
  if (drag_ == Drag::StarSlider) {
    MoveStarSlider(x);
    return;
  }
  if (drag_ == Drag::DotSlider) {
    int value = LiveSliderValue(x, width_ - PanelWidth() + 16, dot_slider_ == 0 ? 1 : 0,
                                dot_slider_ == 0 ? 16 : 100);
    (dot_slider_ == 0 ? dot_sizes : dot_softness)[dot_tool_] = value;
    return;
  }
  if (drag_ == Drag::ScopeModSlider) {
    MoveScopeModulation(x);
    return;
  }
  if (drag_ == Drag::ScopeSlider) {
    MoveScopeSlider(x);
    return;
  }
  const float start = width_ - side + 20;
  if (drag_ == Drag::PaintTime || drag_ == Drag::RestTime) {
    AdjustTiming(x, 0, drag_ == Drag::RestTime);
  } else if (drag_ == Drag::LineSlider) {
    AdjustLineSlider(x, 0, patterns.line);
  } else if (drag_ == Drag::MarkWidth || drag_ == Drag::MarkHeight) {
    const int mark = SelectedDecayMark(patterns);
    if (mark < 0) return;
    const bool width = drag_ == Drag::MarkWidth;
    const float t = std::clamp((x - start - (width ? 0 : 110)) / 98, 0.f, 1.f);
    (width ? patterns.decay[mark].width : patterns.decay[mark].height) = 1 + std::round(t * (width ? 7 : 99));
  } else if (drag_ == Drag::Range) {
    const int end = std::clamp(1 + int((x - start) * 15 / (side - 40)), 1, 15);
    palette.ranges[active_range_].first = std::min(range_anchor_, end);
    palette.ranges[active_range_].last = std::max(range_anchor_, end);
  } else if (drag_ == Drag::Channel) {
    auto& c = palette.colours[colour_];
    Uint8& component = channel_ == 0 ? c.r : channel_ == 1 ? c.g : c.b;
    component = Uint8(std::round(255 * std::clamp((x - start - 22) / (side - 100), 0.f, 1.f)));
  } else if (drag_ == Drag::Speed) {
    palette.ranges[active_range_].speed =
        1 + int(std::round(23 * std::clamp((x - start) / (side - 40), 0.f, 1.f)));
  } else if (drag_ == Drag::Delay) {
    float t = std::clamp((x - width_ + side - 20) / (side - 40), 0.f, 1.f);
    delay_ticks = 1 + int(std::round(t * 11));
  } else if (drag_ == Drag::Lifetime) {
    const float t = std::clamp((x - start) / (side - 40), 0.f, 1.f);
    patterns.expandor_lifetime = 1 + int(std::round(t * (Patterns::kMaxExpandorLifetime - 1)));
  } else if (drag_ == Drag::Origin) {
    const auto g = Grid();
    const int radius = patterns.expandor_radius;
    auto& p = patterns.expandor[point_];
    p.dx = std::clamp((x + grab_.x - g.x - g.w / 2) / OriginUnit(g.w, radius), -float(radius), float(radius));
    p.dy = std::clamp((y + grab_.y - g.y - g.h / 2) / OriginUnit(g.h, radius), -float(radius), float(radius));
  } else if (drag_ == Drag::Vector) {
    auto g = Grid();
    const int radius = patterns.expandor_radius;
    auto& p = patterns.expandor[point_];
    auto origin = Origin(p, radius);
    p.vx = std::clamp((std::clamp(x + grab_.x, g.x + 5, g.x + g.w - 5) - origin.x) * (radius * 2 + 1) / g.w,
                      -13.f, 13.f);
    p.vy = std::clamp((std::clamp(y + grab_.y, g.y + 5, g.y + g.h - 5) - origin.y) * (radius * 2 + 1) / g.h,
                      -13.f, 13.f);
  }
}
}  // namespace trip_native

#pragma once

#include "gesture.h"
#include "patch.h"
#include "pattern.h"
#include <SDL3/SDL.h>
#include <array>
#include <deque>
#include <optional>

namespace trip_native {

struct PaletteSettings {
  std::array<SDL_Color, 16> colours = {{
      {0, 0, 0, 255},
      {31, 18, 83, 255},
      {63, 30, 143, 255},
      {95, 46, 207, 255},
      {95, 92, 255, 255},
      {45, 153, 246, 255},
      {35, 202, 224, 255},
      {85, 240, 198, 255},
      {178, 255, 183, 255},
      {255, 246, 184, 255},
      {255, 201, 120, 255},
      {255, 139, 89, 255},
      {250, 80, 125, 255},
      {212, 62, 172, 255},
      {175, 93, 225, 255},
      {255, 229, 255, 255},
  }};

  int first = 1, last = 15, speed = 6;
  bool operator==(const PaletteSettings& other) const;
  void FillGradient(int start, int end);
  int Length() const { return last - first + 1; }
  SDL_Color At(int slot, int phase) const {
    if (slot >= first && slot <= last) slot = first + (slot - first + phase) % Length();
    return colours[slot];
  }
};

struct InstrumentSettings {
  PaletteSettings palette;
  Effect effect = Effect::Expandor;
  bool mirror = true, cycle = true;
  int direction = 1, delay_ticks = 4;
  bool operator==(const InstrumentSettings&) const = default;
};

class Controls : public InstrumentSettings {
 public:
  explicit Controls(SDL_Renderer* renderer);
  ~Controls();
  void BrowsePatch(SDL_Window* window, bool save);
  void FinishPatch(Patterns& patterns, double& phase);
  void Resize(float width, float height);
  void Draw(const Patterns& patterns, const Gesture& gesture, int phase, bool fullscreen);
  bool Press(float x, float y, Patterns& patterns, Gesture& gesture, double now, SDL_Window* window);
  void PickDecayMark(float x, float y);
  void Move(float x, float y, Patterns& patterns);
  void Release() { drag_ = Drag::None; }
  void Select(Effect selected);
  void ToggleUI();
  SDL_FRect Canvas() const;
  bool help = false;
  void BeginEdit(const Patterns& patterns);
  void EndEdit(const Patterns& patterns);
  void ResetHistory();
  void UndoRedo(Patterns& patterns, bool redo);

 private:
  struct EditState {
    PatternDefinitions patterns;
    InstrumentSettings settings;
    int level;
  };
  std::optional<EditState> before_edit_;
  std::deque<EditState> undo_, redo_;
  enum class Panel { None, Pattern, Palette, Files, Levels };
  enum class Drag {
    None,
    LineSlider,
    MarkWidth,
    MarkHeight,
    Origin,
    Vector,
    Lifetime,
    Delay,
    Channel,
    Range,
    Speed
  };
  void Text(float x, float y, const char* value, float size, SDL_Color colour);
  void Fill(SDL_FRect rect, SDL_Color colour);
  void Line(float x, float y, float end_x, float end_y, SDL_Color colour);
  void DrawLinePanel(const LinePattern& line);
  void PressLinePanel(float x, float y, Patterns& patterns);
  void AdjustLineSlider(float x, int nudge, LinePattern& line);
  void DrawPanel(const Patterns& patterns, int phase);
  void DrawLevelThumbnail(const Patterns& patterns, int level, SDL_FRect bounds);
  SDL_FPoint Origin(const MovingPoint& point) const;
  SDL_FPoint Tip(const MovingPoint& point) const;
  SDL_FRect Grid() const;
  int SelectedDecayMark(const Patterns& patterns) const;
  SDL_FRect DockItem(int index) const;
  float SliderY() const;
  std::future<PatchSelection> dialog_;
  std::filesystem::path patch_path_;
  bool saving_ = false;
  const char* patch_status_ = "";
  SDL_Renderer* renderer_;
  SDL_Texture* font_ = nullptr;
  std::array<int, 95> advances_{};
  float width_ = 0, height_ = 0;
  bool visible_ = true;
  Panel panel_ = Panel::Pattern;
  Drag drag_ = Drag::None;
  bool gradient_armed_ = false;
  int colour_ = 1, channel_ = 0, range_anchor_ = 1;
  int line_slot_ = 0, line_slider_ = 0;
  int point_ = 0, level_ = 0;
  SDL_Point decay_cell_{};
  SDL_FPoint grab_{};
};
}  // namespace trip_native

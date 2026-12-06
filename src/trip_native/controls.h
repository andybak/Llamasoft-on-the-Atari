#pragma once

#include "gesture.h"
#include "kml_player.h"
#include "patch.h"
#include "pattern.h"
#include "symmetry.h"
#include "video_sequencer.h"
#include <SDL3/SDL.h>
#include <array>
#include <deque>
#include <optional>

namespace trip_native {

struct InstrumentSettings {
  PaletteSettings palette;
  StrokeTiming timing;
  Effect effect = Effect::Expandor;
  bool mirror = true, cycle = true;
  int symmetry_mask = kFourWay;
  int ActiveSymmetry() const { return mirror ? symmetry_mask : 1; }
  int delay_ticks = 4;
  std::array<int, 6> dot_sizes{1, 1, 1, 1, 1, 1};
  std::array<int, 6> dot_softness{100, 100, 100, 100, 100, 100};
  std::array<DotShape, 6> dot_shapes{}; // Decay, Expandor, Line, Scope 1, Scope 2, Stars.
  bool operator==(const InstrumentSettings&) const = default;
};

class Controls : public InstrumentSettings {
 public:
  explicit Controls(SDL_Renderer* renderer);
  ~Controls();
  KmlPlayer scripts;
  void BrowsePatch(SDL_Window* window, bool save);
  void FinishPatch(Patterns& patterns, PalettePhases& phases);
  void Resize(float width, float height);
  void Draw(const Patterns& patterns, const Gesture& gesture, const PaletteColours& shown, bool fullscreen);
  bool Press(float x, float y, Patterns& patterns, Gesture& gesture, double now, SDL_Window* window);
  void PickDecayMark(float x, float y, int radius);
  void Move(float x, float y, Patterns& patterns);
  void Release() { drag_ = Drag::None; }
  void Select(Effect selected);
  void StepSlot(Patterns& patterns, int step);
  void ToggleUI();
  void ToggleTiming();
  void ToggleSymmetry();
  SDL_FRect Canvas() const;
  bool EditingStars() const { return visible_ && panel_ == Panel::Starfield; }
  bool CaptureVideo();
  bool EditorConsumesPointer(float x, float y) const;
  void CompositeVideo(int width, int height, double now);
  bool help = false;
  void BeginEdit(const Patterns& patterns);
  void EndEdit(const Patterns& patterns);
  void ResetHistory();
  void UndoRedo(Patterns& patterns, bool redo);

 private:
  struct PlotSymmetryEdit {
    unsigned bank;
    bool post;
    SymmetryStage previous;
  };
  struct EditState {
    PatternDefinitions patterns;
    InstrumentSettings settings;
    int level, point;
    SDL_Point decay_cell;
    std::optional<PlotSymmetryEdit> plot_edit = std::nullopt;
  };
  std::optional<EditState> before_edit_;
  std::deque<EditState> undo_, redo_;
  enum class Panel {
    None,
    Pattern,
    Palette,
    Files,
    Tools,
    DotStyle,
    Levels,
    Timing,
    Symmetry,
    Rotation,
    Bank,
    Scripts,
    Scope,
    Starfield,
    Video,
    Waves
  };
  enum class Drag {
    None,
    LineSlider,
    PaintTime,
    RestTime,
    MarkWidth,
    MarkHeight,
    Origin,
    Vector,
    Lifetime,
    Delay,
    Channel,
    Range,
    Speed,
    ScopeSlider,
    ScopeModSlider,
    DotSlider,
    StarSlider,
    StarOrigin,
    StarExtent,
    EmitterSlider,
    WaveDraw,
    WaveSlider
  };
  void Text(float x, float y, const char* value, float size, SDL_Color colour);
  void Fill(SDL_FRect rect, SDL_Color colour);
  void Line(float x, float y, float end_x, float end_y, SDL_Color colour);
  void DrawLinePanel(const LinePattern& line);
  void PressLinePanel(float x, float y, Patterns& patterns);
  void AdjustLineSlider(float x, int nudge, LinePattern& line);
  void DrawPanel(const Patterns& patterns, const Gesture& gesture, const PaletteColours& shown);
  void DrawBank(const Patterns& patterns, const PaletteColours& shown);
  void PressBank(float x, float y, Patterns& patterns);
  void SlotChanged(int selected);
  void DrawSlot(const DecayPattern& pattern, SDL_FRect area, const PaletteColours& shown);
  void DrawSlot(const ExpandorPattern& pattern, SDL_FRect area, const PaletteColours& shown);
  void DrawSlot(const LineDefinition& pattern, SDL_FRect area, const PaletteColours& shown);
  void DrawTimingPanel(const Gesture& gesture);
  bool post_symmetry_ = false;
  bool EditingPostSymmetry() const;
  SymmetryStage DockSymmetry() const;
  void SetDockSymmetry(SymmetryStage stage);
  void DrawSymmetryPanel();
  void PressSymmetryPanel(float x, float y);
  void DrawRotationTools(const Patterns& patterns);
  void PressRotation(float x, float y, Patterns& patterns);
  void DrawStepSlider(float x, float track, float fraction);
  int StepSliderValue(float x, int nudge, int value, int lo, int hi) const;
  void AdjustTiming(float x, int nudge, bool rest);
  void DrawLevelThumbnail(const Patterns& patterns, int level, SDL_FRect bounds);
  SDL_FPoint Origin(const MovingPoint& point, int radius) const;
  SDL_FPoint Tip(const MovingPoint& point, int radius) const;
  SDL_FRect Grid() const;
  int SelectedDecayMark(const Patterns& patterns) const;
  SDL_FRect DockItem(int index) const;
  float SliderY() const;
  std::future<PatchSelection> dialog_;
  std::filesystem::path patch_path_;
  std::filesystem::path wave_path_;
  const char* wave_status_ = "";
  bool picking_waves_ = false;
  bool saving_ = false;
  const char* patch_status_ = "";
  SDL_Renderer* renderer_;
  SDL_Texture* font_ = nullptr;
  std::array<int, 95> advances_{};
  float width_ = 0, height_ = 0;
  bool visible_ = true;
  Panel panel_ = Panel::Pattern;
  Drag drag_ = Drag::None;
  int active_range_ = 0;
  bool gradient_armed_ = false;
  int colour_ = 1, channel_ = 0, range_anchor_ = 1;
  int line_slot_ = 0, line_slider_ = 0;
  int point_ = 0, level_ = 0;
  int bank_page_ = 0, script_page_ = 0;
  float PanelWidth() const;
  bool PanelHasUndo() const;
  using PreviewTexture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;
  std::map<int, PreviewTexture> thumbnails_;
  unsigned gallery_revision_ = 0, pending_revision_ = 0;
  int pending_thumbnail_ = -1;
  std::future<KmlThumbnail> pending_preview_;
  std::stop_source preview_stop_;
  void DrawThumbnail(const KmlBinding& binding, SDL_FRect bounds);
  void ToolMenu(const SDL_FPoint* press);
  void FilePanel(const SDL_FPoint* press, SDL_Window* window);
  void ScriptPanel(float left, const SDL_FPoint* press, SDL_Window* window);
  void VideoPanel(const SDL_FPoint* press, double now);
  VideoSequencer video_;
  enum class WavePage { Draw, Clock, Routing };
  WavePage wave_page_ = WavePage::Draw;
  enum class RoutePicker { Closed, Destination, Add };
  RoutePicker route_picker_ = RoutePicker::Closed;
  int wave_slot_ = 1, wave_slider_ = 0;
  std::array<int, 8> last_wave_destination_{};
  SDL_Point last_sample_{};
  void OpenWaves(WavePage page);
  void WavePanel(const SDL_FPoint* press);
  int WaveDestination() const;
  bool PickWaveDestination(const SDL_FPoint* press, float x, int current);
  void DrawWaveGraph(SDL_FRect box, int wave, bool playhead);
  SDL_FRect WaveDrawBox() const;
  void PaintWave(float x, float y, bool first);
  void SetWaveSlider(int slider, int value);
  void OpenScope();
  void DotStylePanel(const SDL_FPoint* press);
  Panel dot_parent_ = Panel::Pattern;
  int dot_tool_ = 0, dot_slider_ = 0;
  void DotShapeButtons(const SDL_FPoint* press, float x, float y, int tool);
  void ScopePanel(const SDL_FPoint* press);
  void ScopeModulationPanel(const SDL_FPoint* press);
  void MoveScopeModulation(float x);
  void OpenStarfield();
  void StarPanel(const SDL_FPoint* press);
  void MoveStarSlider(float x);
  void MoveStarOrigin(float x, float y);
  void BeginEmitterDrag(float x, float y);
  void EmitterPanel(const SDL_FPoint* press, float x);
  SDL_FRect EmitterBox(const StarEmitter& emitter) const;
  bool LiveButton(const SDL_FPoint* press, SDL_FRect box, const char* label, bool active = false,
                  bool enabled = true);
  std::optional<int> LiveSlider(const SDL_FPoint* press, float x, float y, const char* name, int low,
                                int high, int value, bool edited, Drag drag, int& selected, int index,
                                const char* display = nullptr);
  enum class StarPage { Emitter, Motion, Appearance };
  StarPage star_page_ = StarPage::Emitter;
  bool full_spin_range_ = false;
  int emitter_slider_ = 0;
  SDL_Point extent_edge_{}, extent_start_{}, extent_size_{};
  int star_slider_ = 0;
  void MoveScopeSlider(float x);
  int scope_trace_ = 0, scope_slider_ = 0;
  int scope_page_ = 0, scope_parameter_ = 2, scope_mod_slider_ = 0;
  bool scope_parameter_picker_ = false;
  SDL_Point rotation_pivot_{};
  SDL_Point decay_pivot_{};
  bool rotate_all_levels_ = true;
  RotationTarget rotation_target_ = RotationTarget::Both;
  int rotation_step_ = 1;
  RotationResult rotation_result_ = RotationResult::Applied;
  SDL_Point decay_cell_{};
  SDL_FPoint grab_{};
};
}  // namespace trip_native

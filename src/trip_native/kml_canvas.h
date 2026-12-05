#pragma once
#include "kml.h"
#include "dot_stamp.h"
#include "palette.h"
#include <map>
#include <memory>

namespace trip_native {
// VSEQ pages use canvas pixels. Untouched 64x64 tiles occupy no pixel storage and
// snapshots share tiles until a draw changes one of the pages.
class KmlCanvas {
 public:
  void Resize(int width, int height);
  void Reset();
  void Draw(KmlOp op, const KmlArgs& v);
  int Peek(int x, int y) const;
  void Clear();
  void Select(int page);
  void Display(int page);
  void BeginEffects();
  void EffectRect(float x, float y, float w, float h, int colour);
  void SymmetricEffectRect(SDL_FRect rect, int colour, int mask);
  void EffectDot(SDL_FRect rect, int colour, DotShape shape, int mask = 1, float softness = 100);
  void EffectLine(float x, float y, float u, float v, int colour);
  void Snapshot(int destination, bool merge);
  void Slice(const KmlArgs& v);
  using Map = std::map<int, SDL_Point>;
  void Morph(int source, int first, int count, const Map* start, const Map* end);
  void Picture(int source, bool foreground, bool immediate = true);
  void Present(SDL_Renderer* renderer, const PaletteColours& colours);
  void WritePixels(void* pixels, int pitch, const PaletteColours& colours) const;
  void Image(int page, std::span<const uint8_t> indices, bool merge);
  int logical() const { return logical_; }
  int displayed() const { return display_; }

 private:
  using Tile = std::array<uint8_t, 4096>;
  using Page = std::map<int, std::shared_ptr<Tile>>;
  std::map<int, Page> pages_;
  struct Effect {
    enum class Kind { Rectangle, Line, Dot } kind;
    SDL_FRect rect;
    int colour;
    DotShape shape = DotShape::Square;
    float softness = 100;
    SDL_FPoint end{};
  };
  std::vector<Effect> effect_commands_;
  mutable bool effects_rasterized_ = true;
  void RasterizeEffects() const;
  void RasterRect(SDL_FRect rect, int colour) const;
  void RasterDotEffect(SDL_FRect rect, int colour, DotShape shape, float softness) const;
  void WriteBasePixels(void* pixels, int pitch, const PaletteColours& colours) const;
  using Blend = std::array<float, 17>; // Palette weights and uncovered background.
  mutable std::map<std::pair<int, int>, Blend> soft_pixels_;
  SDL_Color BlendColour(const Blend& blend, SDL_Color background, const PaletteColours& palette) const;
  mutable Page effects_;  // Zero is transparent. Stored palette indices are biased by one.
  void Flatten(Page& page) const;
  int width_ = 0, height_ = 0, logical_ = -1, display_ = -1, picture_ = -1;
  bool foreground_ = false, dirty_ = true;
  PaletteColours previous_{};
  mutable PaletteColours rendered_palette_{};
  std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture_{nullptr, SDL_DestroyTexture};
  static int Key(int x, int y) { return (y >> 6) * 65536 + (x >> 6); }
  static int Index(int x, int y) { return (y & 63) * 64 + (x & 63); }
  static uint8_t Pixel(const Page& page, int x, int y);
  void Span(Page& page, int y, int x1, int x2, uint8_t colour) const;
  void CopyRow(const Page& src, Page& dst, int sx, int sy, int dx, int dy, int count);
  void Line(Page& page, double x1, double y1, double x2, double y2, uint8_t colour) const;
};
}  // namespace trip_native

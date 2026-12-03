#pragma once
#include "kml.h"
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
  void Snapshot(int destination, bool merge);
  void Slice(const KmlArgs& v);
  void Picture(int source, bool foreground);
  void Present(SDL_Renderer* renderer, const PaletteColours& colours);
  void Image(int page, std::span<const uint8_t> indices, bool merge);
  int logical() const { return logical_; }
  int displayed() const { return display_; }

 private:
  using Tile = std::array<uint8_t, 4096>;
  using Page = std::map<int, std::shared_ptr<Tile>>;
  std::map<int, Page> pages_;
  int width_ = 0, height_ = 0, logical_ = -1, display_ = -1, picture_ = -1;
  bool foreground_ = false, dirty_ = true;
  PaletteColours previous_{};
  std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture_{nullptr, SDL_DestroyTexture};
  static int Key(int x, int y) { return (y >> 6) * 65536 + (x >> 6); }
  static int Index(int x, int y) { return (y & 63) * 64 + (x & 63); }
  static uint8_t Pixel(const Page& page, int x, int y);
  void Span(Page& page, int y, int x1, int x2, uint8_t colour);
  void Line(Page& page, double x1, double y1, double x2, double y2, uint8_t colour);
};
}  // namespace trip_native

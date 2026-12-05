#include "kml_canvas.h"
#include "symmetry.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace trip_native {
using enum KmlOp;
uint8_t KmlCanvas::Pixel(const Page& page, int x, int y) {
  auto it = page.find(Key(x, y));
  return it == page.end() ? 0 : (*it->second)[Index(x, y)];
}
void KmlCanvas::Span(Page& page, int y, int x1, int x2, uint8_t colour) {
  if (y < 0 || y >= height_) return;
  x1 = std::max(0, x1);
  x2 = std::min(width_ - 1, x2);
  while (x1 <= x2) {
    int key = Key(x1, y), n = std::min(64 - (x1 & 63), x2 - x1 + 1);
    if (&page == &effects_ && !soft_pixels_.empty())
      for (int x = x1; x < x1 + n; ++x) soft_pixels_.erase({x, y});
    if (colour || page.contains(key)) {
      auto& tile = page[key];
      if (!tile)
        tile = std::make_shared<Tile>();
      else if (tile.use_count() > 1)
        tile = std::make_shared<Tile>(*tile);
      std::fill_n(tile->begin() + Index(x1, y), n, colour);
    }
    x1 += n;
  }
}
void KmlCanvas::Line(Page& page, double x, double y, double u, double v, uint8_t colour) {
  double t0 = 0, t1 = 1, dx = u - x, dy = v - y;
  auto clip = [&](double p, double q) {
    if (p == 0) return q >= 0;
    if (p < 0)
      t0 = std::max(t0, q / p);
    else
      t1 = std::min(t1, q / p);
    return t0 <= t1;
  };
  if (!clip(-dx, x) || !clip(dx, width_ - 1 - x) || !clip(-dy, y) || !clip(dy, height_ - 1 - y)) return;
  int a = int(std::round(x + t0 * dx)), b = int(std::round(y + t0 * dy));
  int c = int(std::round(x + t1 * dx)), d = int(std::round(y + t1 * dy));
  if (b == d) {
    Span(page, b, std::min(a, c), std::max(a, c), colour);
    return;
  }
  int w = std::abs(c - a), h = -std::abs(d - b), err = w + h, sx = a < c ? 1 : -1, sy = b < d ? 1 : -1;
  for (;;) {
    Span(page, b, a, a, colour);
    if (a == c && b == d) break;
    int e = 2 * err;
    if (e >= h) {
      err += h;
      a += sx;
    }
    if (e <= w) {
      err += w;
      b += sy;
    }
  }
}
void KmlCanvas::Reset() {
  pages_.clear();
  effects_.clear();
  soft_pixels_.clear();
  logical_ = display_ = picture_ = -1;
  dirty_ = true;
}
void KmlCanvas::Resize(int w, int h) {
  if (w <= 0 || h <= 0 || (w == width_ && h == height_)) return;
  int oldW = width_, oldH = height_;
  BeginEffects();
  auto old = std::move(pages_);
  pages_.clear();
  width_ = w;
  height_ = h;
  for (const auto& [id, src] : old) {
    if (src.empty()) continue;
    auto& dst = pages_[id];
    for (int y = 0; y < h; ++y) {
      int oy = int(int64_t(y) * oldH / h);
      for (int x = 0; x < w;) {
        auto c = Pixel(src, int(int64_t(x) * oldW / w), oy);
        int end = x + 1;
        while (end < w && Pixel(src, int(int64_t(end) * oldW / w), oy) == c) ++end;
        if (c) Span(dst, y, x, end - 1, c);
        x = end;
      }
    }
  }
  texture_.reset();
  dirty_ = true;
}
void KmlCanvas::Flatten(Page& dst) const {
  std::vector<std::pair<std::pair<int, int>, uint8_t>> quantized;
  for (const auto& [position, blend] : soft_pixels_) {
    auto [x, y] = position;
    auto colour = BlendColour(blend, rendered_palette_[Pixel(dst, x, y)], rendered_palette_);
    int best = 0, distance = 3 * 256 * 256;
    for (int i = 0; i < 16; ++i) {
      int r = colour.r - rendered_palette_[i].r, g = colour.g - rendered_palette_[i].g, b = colour.b - rendered_palette_[i].b;
      int candidate = r * r + g * g + b * b;
      if (candidate < distance) {
        distance = candidate;
        best = i;
      }
    }
    quantized.push_back({position, uint8_t(best)});
  }
  for (const auto& [key, overlay] : effects_) {
    auto& tile = dst[key];
    if (!tile)
      tile = std::make_shared<Tile>();
    else if (tile.use_count() > 1)
      tile = std::make_shared<Tile>(*tile);
    for (size_t i = 0; i < tile->size(); ++i)
      if ((*overlay)[i]) (*tile)[i] = (*overlay)[i] - 1;
  }
  for (const auto& [position, colour] : quantized) {
    auto [x, y] = position;
    (*dst[Key(x, y)])[Index(x, y)] = colour;
  }
}
void KmlCanvas::BeginEffects() {
  if (!effects_.empty()) {
    effects_.clear();
    soft_pixels_.clear();
    dirty_ = true;
  }
}
void KmlCanvas::EffectRect(float x, float y, float w, float h, int colour) {
  if (x + w <= 0 || y + h <= 0 || x >= width_ || y >= height_) return;
  int left = int(std::floor(x)), right = int(std::ceil(x + w)) - 1;
  for (int row = std::max(0, int(std::floor(y))); row < std::min(height_, int(std::ceil(y + h))); ++row)
    Span(effects_, row, left, right, 1 + (colour & 15));
  dirty_ = true;
}
void KmlCanvas::SymmetricEffectRect(SDL_FRect rect, int colour, int mask) {
  std::array<SDL_FRect, 8> copies;
  int count = SymmetryCopies(rect, width_, height_, mask, copies);
  for (int i = 0; i < count; ++i) {
    const auto& r = copies[i];
    EffectRect(r.x, r.y, r.w, r.h, colour);
  }
}
SDL_Color KmlCanvas::BlendColour(const Blend& blend, SDL_Color background,
                                 const PaletteColours& palette) const {
  float r = background.r * blend[16], g = background.g * blend[16], b = background.b * blend[16];
  for (int i = 0; i < 16; ++i) {
    r += palette[i].r * blend[i];
    g += palette[i].g * blend[i];
    b += palette[i].b * blend[i];
  }
  return {Uint8(std::clamp(std::round(r), 0.f, 255.f)),
          Uint8(std::clamp(std::round(g), 0.f, 255.f)),
          Uint8(std::clamp(std::round(b), 0.f, 255.f)), 255};
}
void KmlCanvas::EffectDot(SDL_FRect rect, int colour, DotShape shape, int mask, float softness) {
  std::array<SDL_FRect, 8> copies;
  int count = SymmetryCopies(rect, width_, height_, mask, copies);
  for (int i = 0; i < count; ++i) {
    if (shape == DotShape::Square) {
      const auto& r = copies[i];
      EffectRect(r.x, r.y, r.w, r.h, colour);
      continue;
    }
    RasterDot(copies[i], shape, width_, height_, [&](int x, int y, float coverage) {
      if (coverage >= 1) {
        Span(effects_, y, x, x, 1 + (colour & 15));
        return;
      }
      auto [entry, added] = soft_pixels_.try_emplace({x, y});
      auto blend = entry->second;
      if (added) {
        const int previous = Pixel(effects_, x, y);
        blend[previous ? previous - 1 : 16] = 1;
      }
      for (auto& weight : blend) weight *= 1 - coverage;
      blend[colour & 15] += coverage;
      // Keep an indexed representation for PEEK and the original 16-colour frame formats.
      Span(effects_, y, x, x, 1 + (colour & 15));
      soft_pixels_[{x, y}] = blend;
    }, softness);
  }
  dirty_ = true;
}
void KmlCanvas::EffectLine(float x, float y, float u, float v, int colour) {
  Line(effects_, x, y, u, v, 1 + (colour & 15));
  dirty_ = true;
}
void KmlCanvas::Select(int page) {
  if (page < -1 || page >= 256 || page == logical_) return;
  Flatten(pages_[logical_]);
  BeginEffects();
  logical_ = page;
}
void KmlCanvas::Display(int page) {
  if (page >= -1 && page < 256) {
    display_ = page;
    dirty_ = true;
  }
}
void KmlCanvas::Picture(int source, bool foreground, bool immediate) {
  if (source >= -1 && source < 256) {
    if (immediate) {
      if (source < 0)
        pages_[-1].clear();
      else
        pages_[-1] = pages_[source];
    }
    picture_ = source;
    foreground_ = foreground;
    dirty_ = true;
  }
}
void KmlCanvas::Clear() {
  BeginEffects();
  pages_[logical_].clear();
  dirty_ = true;
}
int KmlCanvas::Peek(int x, int y) const {
  if (x < 0 || y < 0 || x >= 320 || y >= 200 || !width_) return 0;
  int px = int(std::round(x * (width_ - 1) / 319.0)), py = int(std::round(y * (height_ - 1) / 199.0));
  if (auto c = Pixel(effects_, px, py)) return c - 1;
  auto it = pages_.find(logical_);
  return it == pages_.end() ? 0 : Pixel(it->second, px, py);
}
void KmlCanvas::Draw(KmlOp op, const KmlArgs& a) {
  if (!width_) return;
  auto& page = pages_[logical_];
  dirty_ = true;
  double sx = (width_ - 1) / 319.0, sy = (height_ - 1) / 199.0;
  int x = int(std::round(sx * a[0])), y = int(std::round(sy * a[1]));
  int u = int(std::round(sx * a[2])), v = int(std::round(sy * a[3]));
  uint8_t c = a[op == PLOT ? 2 : op == TRIANGLE ? 6 : 4] & 15;
  if (op == PLOT) {
    if (logical_ == -1 && picture_ >= 0 && x >= 0 && y >= 0 && x < width_ && y < height_) {
      auto back = Pixel(pages_[picture_], x, y);
      if (back && (foreground_ || !c)) c = back;
    }
    Span(page, y, x, x, c);
    return;
  }
  if (op == ALINE) {
    Line(page, x, y, u, v, c);
    return;
  }
  if (op == BLOCK || op == BOX) {
    if (u < x) std::swap(x, u);
    if (v < y) std::swap(y, v);
    for (int i = std::max(0, y); i <= std::min(height_ - 1, v); ++i)
      if (op == BLOCK || i == y || i == v)
        Span(page, i, x, u, c);
      else {
        Span(page, i, x, x, c);
        Span(page, i, u, u, c);
      }
  } else if (op == ELLIPSE) {
    u = std::abs(u);
    v = std::abs(v);
    for (int i = std::max(0, y - v); i <= std::min(height_ - 1, y + v); ++i) {
      double t = v ? double(i - y) / v : 0;
      int radius = int(std::round(u * std::sqrt(std::max(0., 1 - t * t))));
      Span(page, i, x - radius, x + radius, c);
    }
  } else if (op == TRIANGLE) {
    int xs[] = {x, u, int(std::round(a[4] * sx))}, ys[] = {y, v, int(std::round(a[5] * sy))};
    for (int row = std::max(0, std::min({ys[0], ys[1], ys[2]}));
         row <= std::min(height_ - 1, std::max({ys[0], ys[1], ys[2]})); ++row) {
      double left = width_, right = -1;
      for (int i = 0; i < 3; ++i) {
        int j = (i + 1) % 3;
        if (ys[i] == ys[j] || row < std::min(ys[i], ys[j]) || row > std::max(ys[i], ys[j])) continue;
        double hit = xs[i] + (row - ys[i]) * double(xs[j] - xs[i]) / (ys[j] - ys[i]);
        left = std::min(left, hit);
        right = std::max(right, hit);
      }
      Span(page, row, int(std::ceil(left)), int(std::floor(right)), c);
    }
  }
}
void KmlCanvas::Snapshot(int destination, bool merge) {
  if (destination < 0 || destination >= 256) return;
  auto& dst = pages_[destination];
  auto src = pages_[logical_];
  Flatten(src);
  if (!merge)
    dst = src;
  else
    for (const auto& [key, tile] : src) {
      auto& d = dst[key];
      if (!d) {
        d = tile;
        continue;
      }
      d = std::make_shared<Tile>(*d);
      for (size_t i = 0; i < tile->size(); ++i)
        if ((*tile)[i]) (*d)[i] = (*tile)[i];
    }
  dirty_ = true;
}
void KmlCanvas::CopyRow(const Page& src, Page& dst, int sx, int sy, int dx, int dy, int count) {
  while (count > 0) {
    int n = std::min({count, 64 - (sx & 63), 64 - (dx & 63)});
    auto source = src.find(Key(sx, sy));
    auto target = dst.find(Key(dx, dy));
    if (source != src.end() || target != dst.end()) {
      auto& tile = dst[Key(dx, dy)];
      if (!tile)
        tile = std::make_shared<Tile>();
      else if (tile.use_count() > 1)
        tile = std::make_shared<Tile>(*tile);
      auto output = tile->begin() + Index(dx, dy);
      if (source == src.end())
        std::fill_n(output, n, 0);
      else
        std::copy_n(source->second->begin() + Index(sx, sy), n, output);
    }
    count -= n;
    sx += n;
    dx += n;
  }
}
void KmlCanvas::Morph(int source, int first, int count, const Map* start, const Map* end) {
  if (!width_ || source < 0 || source >= 256 || first < 0 || first >= 256) return;
  Page image = pages_[source];
  if (source == logical_) Flatten(image);
  auto position = [](const Map* map, int i) {
    if (map) {
      auto it = map->find(i);
      if (it != map->end()) return it->second;
    }
    return SDL_Point{i % 320, i / 320};
  };
  count = std::min(count, 256 - first);
  for (int frame = 0; frame < count; ++frame) {
    auto& dst = pages_[first + frame];
    dst.clear();
    if (image.empty()) continue;
    if (!start && !end) {
      dst = image;
      continue;
    }
    for (int i = 0; i < 64000; ++i) {
      auto a = position(start, i), b = position(end, i);
      int x = a.x + (b.x - a.x) * frame / std::max(1, count - 1),
          y = a.y + (b.y - a.y) * frame / std::max(1, count - 1);
      if (x < 0 || x >= 320 || y < 0 || y >= 200) continue;
      int sx = (i % 320) * width_ / 320, sy = (i / 320) * height_ / 200, dx = x * width_ / 320,
          dy = y * height_ / 200;
      int w = std::min((i % 320 + 1) * width_ / 320 - sx, width_ - dx),
          h = std::min((i / 320 + 1) * height_ / 200 - sy, height_ - dy);
      for (int row = 0; row < h; ++row) CopyRow(image, dst, sx, sy + row, dx, dy + row, w);
    }
  }
  dirty_ = true;
}
void KmlCanvas::Slice(const KmlArgs& a) {
  if (a[0] < -1 || a[0] >= 256 || a[2] < -1 || a[2] >= 256 || a[4] <= 0 || !height_) return;
  int y0 = std::max(0, int(std::ceil(a[1] * height_ / 200.))),
      end = std::min(height_, int(std::ceil((a[1] + a[4]) * height_ / 200.)));
  auto sources = pages_;
  Flatten(sources[logical_]);  // Preserve source pixels when source and destination overlap.
  auto& dst = pages_[a[0]];
  for (int y = y0; y < end; ++y) {
    int off = y + int(std::round((a[3] - a[1]) * height_ / 200.));
    if (off < 0) continue;
    auto it = sources.find(a[2] + off / height_);
    int sy = off % height_;
    if (it != sources.end())
      CopyRow(it->second, dst, 0, sy, 0, y, width_);
    else
      Span(dst, y, 0, width_ - 1, 0);
  }
  dirty_ = true;
}
void KmlCanvas::Image(int id, std::span<const uint8_t> pixels, bool merge) {
  if (id < -1 || id >= 256 || pixels.size() != 64000) return;
  auto& dst = pages_[id];
  if (!merge) dst.clear();
  for (int y = 0; y < height_; ++y) {
    auto row = pixels.subspan(int64_t(y) * 200 / height_ * 320, 320);
    for (int x = 0; x < 320;) {
      auto c = row[x];
      int end = x + 1;
      while (end < 320 && row[end] == c) ++end;
      if (c) Span(dst, y, (x * width_ + 319) / 320, (end * width_ + 319) / 320 - 1, c);
      x = end;
    }
  }
  dirty_ = true;
}
void KmlCanvas::WritePixels(void* ptr, int pitch, const PaletteColours& pal) const {
  rendered_palette_ = pal;
  static const Page empty;
  auto found = pages_.find(display_);
  const auto& page = found == pages_.end() ? empty : found->second;
  for (int y = 0; y < height_; ++y) {
    auto row = reinterpret_cast<SDL_Color*>(static_cast<uint8_t*>(ptr) + size_t(y) * pitch);
    for (int x = 0; x < width_; x += 64) {
      int key = Key(x, y), n = std::min(64, width_ - x), offset = Index(x, y);
      auto base = page.find(key);
      const uint8_t* line = base == page.end() ? nullptr : base->second->data() + offset;
      auto overlay = display_ == logical_ ? effects_.find(key) : effects_.end();
      if (overlay == effects_.end()) {
        if (!line)
          std::fill_n(row + x, n, pal[0]);
        else
          for (int i = 0; i < n; ++i) row[x + i] = pal[line[i]];
      } else {
        const auto* animated = overlay->second->data() + offset;
        for (int i = 0; i < n; ++i) row[x + i] = pal[animated[i] ? animated[i] - 1 : line ? line[i] : 0];
      }
    }
  }
  if (display_ == logical_)
    for (const auto& [position, blend] : soft_pixels_) {
      auto [x, y] = position;
      auto row = reinterpret_cast<SDL_Color*>(static_cast<uint8_t*>(ptr) + size_t(y) * pitch);
      row[x] = BlendColour(blend, pal[Pixel(page, x, y)], pal);
    }
}
void KmlCanvas::Present(SDL_Renderer* r, const PaletteColours& pal) {
  if (!width_ || !height_) return;
  if (!texture_) {
    texture_.reset(
        SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, width_, height_));
    if (!texture_) return;
    dirty_ = true;
  }
  if (dirty_ || std::memcmp(pal.data(), previous_.data(), sizeof(previous_))) {
    void* ptr = nullptr;
    int pitch = 0;
    if (!SDL_LockTexture(texture_.get(), nullptr, &ptr, &pitch)) return;
    WritePixels(ptr, pitch, pal);
    SDL_UnlockTexture(texture_.get());
    previous_ = pal;
    dirty_ = false;
  }
  SDL_FRect dst{0, 0, float(width_), float(height_)};
  SDL_RenderTexture(r, texture_.get(), nullptr, &dst);
}
}  // namespace trip_native

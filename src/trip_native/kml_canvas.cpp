#include "kml_canvas.h"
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
  logical_ = display_ = picture_ = -1;
  dirty_ = true;
}
void KmlCanvas::Resize(int w, int h) {
  if (w <= 0 || h <= 0 || (w == width_ && h == height_)) return;
  int oldW = width_, oldH = height_;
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
void KmlCanvas::Select(int page) {
  if (page >= -1 && page < 256) logical_ = page;
}
void KmlCanvas::Display(int page) {
  if (page >= -1 && page < 256) {
    display_ = page;
    dirty_ = true;
  }
}
void KmlCanvas::Picture(int source, bool foreground) {
  if (source >= -1 && source < 256) {
    picture_ = source;
    foreground_ = foreground;
    dirty_ = true;
  }
}
void KmlCanvas::Clear() {
  pages_[logical_].clear();
  dirty_ = true;
}
int KmlCanvas::Peek(int x, int y) const {
  auto it = pages_.find(logical_);
  if (it == pages_.end() || x < 0 || y < 0 || x >= 320 || y >= 200) return 0;
  return Pixel(it->second, int(std::round(x * (width_ - 1) / 319.0)),
               int(std::round(y * (height_ - 1) / 199.0)));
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
  const auto& src = pages_[-1];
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
void KmlCanvas::Slice(const KmlArgs& a) {
  if (a[0] < -1 || a[0] >= 256 || a[2] < -1 || a[2] >= 256 || a[4] <= 0 || !height_) return;
  int y0 = std::max(0, int(std::ceil(a[1] * height_ / 200.))),
      end = std::min(height_, int(std::ceil((a[1] + a[4]) * height_ / 200.)));
  auto sources = pages_;  // Preserve source pixels when source and destination overlap.
  auto& dst = pages_[a[0]];
  for (int y = y0; y < end; ++y) {
    int off = y + int(std::round((a[3] - a[1]) * height_ / 200.));
    if (off < 0) continue;
    auto it = sources.find(a[2] + off / height_);
    int sy = off % height_;
    for (int x = 0; x < width_;) {
      uint8_t c = it == sources.end() ? 0 : Pixel(it->second, x, sy);
      int n = x + 1;
      while (n < width_ && (it == sources.end() || Pixel(it->second, n, sy) == c)) ++n;
      Span(dst, y, x, n - 1, c);
      x = n;
    }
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
    auto& page = pages_[display_];
    auto picture = display_ == -1 && picture_ >= 0 ? &pages_[picture_] : nullptr;
    for (int y = 0; y < height_; ++y) {
      auto row = reinterpret_cast<SDL_Color*>(static_cast<uint8_t*>(ptr) + size_t(y) * pitch);
      for (int x = 0; x < width_; x += 64) {
        auto it = page.find(Key(x, y));
        const uint8_t* line = it == page.end() ? nullptr : it->second->data() + Index(x, y);
        const uint8_t* back = nullptr;
        if (picture) {
          auto im = picture->find(Key(x, y));
          if (im != picture->end()) back = im->second->data() + Index(x, y);
        }
        int n = std::min(64, width_ - x);
        if (!line && !back)
          std::fill_n(row + x, n, pal[0]);
        else
          for (int i = 0; i < n; ++i) {
            int c = line ? line[i] : 0;
            if (back && (!c || (foreground_ && back[i]))) c = back[i];
            row[x + i] = pal[c];
          }
      }
    }
    SDL_UnlockTexture(texture_.get());
    previous_ = pal;
    dirty_ = false;
  }
  SDL_FRect dst{0, 0, float(width_), float(height_)};
  SDL_RenderTexture(r, texture_.get(), nullptr, &dst);
}
}  // namespace trip_native

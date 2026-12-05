#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include <map>

namespace trip_native {
enum class DotShape { Square, Circle, SoftCircle };

inline float DotOpacity(float radius, float softness) {
  float feather = std::clamp(softness, 0.f, 100.f) / 100;
  if (feather == 0) return radius <= 1 ? 1.f : 0.f;
  float t = std::clamp((1 - radius) / feather, 0.f, 1.f);
  return t * t * (3 - 2 * t);
}

// Sizes remain bounding-box dimensions, including for elliptical marks.
template <class Paint>
void RasterDot(SDL_FRect rect, DotShape shape, int width, int height, Paint paint, float softness = 100) {
  if (rect.w <= 0 || rect.h <= 0) return;
  int left = std::max(0, int(std::floor(rect.x)));
  int top = std::max(0, int(std::floor(rect.y)));
  int right = std::min(width, int(std::ceil(rect.x + rect.w)));
  int bottom = std::min(height, int(std::ceil(rect.y + rect.h)));
  for (int y = top; y < bottom; ++y)
    for (int x = left; x < right; ++x) {
      float dx = (x + .5f - rect.x) * 2 / rect.w - 1;
      float dy = (y + .5f - rect.y) * 2 / rect.h - 1;
      float radius = std::sqrt(dx * dx + dy * dy);
      float coverage = shape == DotShape::Square ? 1.f
                       : shape == DotShape::Circle
                           ? std::clamp((1 - radius) * std::min(rect.w, rect.h) / 2 + .5f, 0.f, 1.f)
                           : DotOpacity(radius, softness);
      if (coverage > 0) paint(x, y, coverage);
    }
}

inline void DrawDot(SDL_Renderer* renderer, SDL_FRect rect, SDL_Color colour, DotShape shape, float softness = 100) {
  if (shape == DotShape::Square) {
    SDL_SetRenderDrawColor(renderer, colour.r, colour.g, colour.b, 255);
    SDL_RenderFillRect(renderer, &rect);
    return;
  }
  SDL_BlendMode previous;
  SDL_GetRenderDrawBlendMode(renderer, &previous);
  SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
  // Cache unit geometry by shape and softness. Stamp size and colour only transform vertices.
  struct Mesh {
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
  };
  static thread_local std::map<std::pair<DotShape, float>, Mesh> meshes;
  auto [entry, added] = meshes.try_emplace({shape, softness});
  auto& mesh = entry->second;
  if (added) {
    constexpr int segments = 48;
    const bool feathered = shape == DotShape::SoftCircle && softness > 0;
    const float feather = std::clamp(softness, 0.f, 100.f) / 100;
    const int rings = feathered ? 13 : 1;
    mesh.vertices.reserve(1 + rings * segments);
    mesh.indices.reserve(segments * (3 + (rings - 1) * 6));
    mesh.vertices.push_back({{0, 0}, {1, 1, 1, 1}, {0, 0}});
    for (int ring = 1; ring <= rings; ++ring) {
      float radius = feathered ? 1 - feather + feather * float(ring - 1) / (rings - 1) : 1;
      float alpha = shape == DotShape::SoftCircle ? DotOpacity(radius, softness) : 1.f;
      for (int i = 0; i < segments; ++i) {
        float angle = float(i) * 6.28318530718f / segments;
        mesh.vertices.push_back({{std::cos(angle) * radius, std::sin(angle) * radius},
                                 {1, 1, 1, alpha}, {0, 0}});
        int current = 1 + (ring - 1) * segments + i;
        int next = 1 + (ring - 1) * segments + (i + 1) % segments;
        if (ring == 1) mesh.indices.insert(mesh.indices.end(), {0, current, next});
        else {
          int inner = current - segments, inner_next = next - segments;
          mesh.indices.insert(mesh.indices.end(), {inner, current, next, inner, next, inner_next});
        }
      }
    }
  }
  static thread_local std::vector<SDL_Vertex> vertices;
  vertices.resize(mesh.vertices.size());
  const float cx = rect.x + rect.w / 2, cy = rect.y + rect.h / 2;
  for (size_t i = 0; i < vertices.size(); ++i) {
    const auto& unit = mesh.vertices[i];
    vertices[i] = {{cx + unit.position.x * rect.w / 2, cy + unit.position.y * rect.h / 2},
                   {colour.r / 255.f, colour.g / 255.f, colour.b / 255.f, unit.color.a}, {0, 0}};
  }
  SDL_RenderGeometry(renderer, nullptr, vertices.data(), int(vertices.size()), mesh.indices.data(), int(mesh.indices.size()));
  SDL_SetRenderDrawBlendMode(renderer, previous);
}
}  // namespace trip_native

#include "video_sequencer.h"

#include <algorithm>
#include <cmath>

namespace trip_native {
void VideoSequencer::RequestCapture() {
  Live();
  capture_ = true;
}
void VideoSequencer::Live() {
  view_ = View::Live;
  capture_ = false;
}
void VideoSequencer::Select(int index) {
  if (index < 0 || index >= int(frames_.size())) return;
  selected_ = index;
  view_ = View::Still;
  capture_ = false;
}
void VideoSequencer::Move(int direction) {
  int destination = selected_ + direction;
  if (selected_ < 0 || destination < 0 || destination >= int(frames_.size())) return;
  std::swap(frames_[selected_], frames_[destination]);
  Select(destination);
}
void VideoSequencer::Remove() {
  if (selected_ < 0) return;
  frames_.erase(frames_.begin() + selected_);
  selected_ = std::min(selected_, int(frames_.size()) - 1);
  if (frames_.empty())
    Live();
  else
    Select(selected_);
}
void VideoSequencer::TogglePlay(double now) {
  if (frames_.empty()) return;
  if (view_ == View::Playing) {
    Advance(now);
    view_ = View::Still;
    return;
  }
  if (view_ == View::Live || (!loop_ && selected_ == int(frames_.size()) - 1)) selected_ = 0;
  capture_ = false;
  view_ = View::Playing;
  frame_start_ = now;
}
void VideoSequencer::Advance(double now) {
  if (view_ != View::Playing) return;
  double steps = std::floor(std::max(0.0, now - frame_start_) * fps_);
  if (steps < 1) return;
  int count = int(frames_.size());
  if (!loop_ && steps >= count - selected_) {
    selected_ = count - 1;
    view_ = View::Still;
  } else {
    selected_ = (selected_ + int(std::fmod(steps, double(count)))) % count;
  }
  frame_start_ += steps / fps_;
}
void VideoSequencer::ChangeRate(int delta, double now) {
  Advance(now);
  int next = std::clamp(fps_ + delta, 1, 50);
  if (view_ == View::Playing) frame_start_ = now - (now - frame_start_) * fps_ / next;
  fps_ = next;
}
void VideoSequencer::DrawFrame(SDL_Renderer* renderer, const Frame& frame, SDL_FRect bounds) {
  auto* texture = frame.texture.get();
  float scale = std::min(bounds.w / texture->w, bounds.h / texture->h);
  float w = texture->w * scale, h = texture->h * scale;
  SDL_FRect dst{bounds.x + (bounds.w - w) / 2, bounds.y + (bounds.h - h) / 2, w, h};
  SDL_RenderTexture(renderer, texture, nullptr, &dst);
}
void VideoSequencer::Composite(SDL_Renderer* renderer, int width, int height, double now) {
  if (width < 1 || height < 1) return;
  // Both native brushes and KML have drawn at output resolution. Read back only
  // on a user capture, before the dock, hints and editor chrome are drawn.
  if (capture_) {
    capture_ = false;
    SDL_Rect area{0, 0, width, height};
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> pixels(SDL_RenderReadPixels(renderer, &area),
                                                                       SDL_DestroySurface);
    Frame frame{{pixels ? SDL_CreateTextureFromSurface(renderer, pixels.get()) : nullptr, SDL_DestroyTexture},
                next_number_};
    if (!frame.texture) {
      error_ = "Could not capture this frame";
      return;
    }
    SDL_SetTextureBlendMode(frame.texture.get(), SDL_BLENDMODE_NONE);
    frames_.push_back(std::move(frame));
    ++next_number_;
    selected_ = int(frames_.size()) - 1;
    error_.clear();
  }
  Advance(now);
  if (view_ == View::Live) return;
  SDL_FRect canvas{0, 0, float(width), float(height)};
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
  SDL_RenderFillRect(renderer, &canvas);
  DrawFrame(renderer, frames_[selected_], canvas);
}
}  // namespace trip_native

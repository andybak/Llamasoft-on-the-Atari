#pragma once

#include <SDL3/SDL.h>
#include <memory>
#include <string>
#include <vector>

namespace trip_native {
// Captures are independent of KML's working pages. Each frame retains the
// displayed palette, overlays and pixel dimensions from the instant of capture.
class VideoSequencer {
 public:
  enum class View { Live, Still, Playing };
  struct Frame {
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture;
    int number;
  };
  const std::vector<Frame>& Frames() const { return frames_; }
  int Selected() const { return selected_; }
  View CurrentView() const { return view_; }
  int Fps() const { return fps_; }
  bool Loop() const { return loop_; }
  const std::string& Error() const { return error_; }

  void RequestCapture();
  void Live();
  void Select(int index);
  void Move(int direction);
  void Remove();
  void TogglePlay(double now);
  void ToggleLoop() { loop_ = !loop_; }
  void ChangeRate(int delta, double now);
  void Composite(SDL_Renderer* renderer, int width, int height, double now);
  static void DrawFrame(SDL_Renderer* renderer, const Frame& frame, SDL_FRect bounds);

 private:
  void Advance(double now);
  std::vector<Frame> frames_;
  int selected_ = -1, next_number_ = 1, fps_ = 10;
  View view_ = View::Live;
  bool capture_ = false, loop_ = true;
  double frame_start_ = 0;
  std::string error_;
};
}  // namespace trip_native

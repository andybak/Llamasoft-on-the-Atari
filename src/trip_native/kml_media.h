#pragma once
#include "palette.h"
#include <filesystem>
#include <map>
#include <span>
#include <vector>

namespace trip_native {
struct KmlPicture {
  PaletteColours palette{};
  std::vector<uint8_t> pixels;
};
struct KmlSequenceEvent {
  uint32_t time;
  int program, channel, force;
};
struct KmlGlobal {
  int paint = 1, rest = 0, trailback = 64;
  std::vector<SDL_Rect> windows{{10, 10, 140, 80}, {170, 10, 140, 80}, {10, 110, 300, 80}};
};
struct KmlMedia {
  std::string bank, next, patterns, palettes, waves;
  std::vector<KmlPicture> frames;
  std::vector<std::map<int, SDL_Point>> maps;
  std::array<KmlGlobal, 16> globals;
  std::vector<KmlSequenceEvent> sequence;
  std::vector<uint8_t> stash;
  // Macro-load records are indexed by file type and contain Atari drive/path/name fields.
  bool ReadMacro(const std::filesystem::path& directory, std::span<const uint8_t> records,
                 std::string& error);
  bool Unpack(int frame, KmlPicture& out) const;
};
}  // namespace trip_native

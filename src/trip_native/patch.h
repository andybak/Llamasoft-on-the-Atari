#pragma once

#include <SDL3/SDL.h>
#include <filesystem>
#include <future>
#include <string>

namespace trip_native {
class Controls;
class Patterns;

struct PatchSelection {
  std::filesystem::path path;
  bool failed = false;
};

std::future<PatchSelection> ChoosePatchFile(SDL_Window* window, bool save, std::filesystem::path initial);
bool SavePatch(const std::filesystem::path& path, const Controls& controls, const Patterns& patterns,
               double phase);
bool LoadPatch(const std::filesystem::path& path, Controls& controls, Patterns& patterns, double& phase);
}  // namespace trip_native

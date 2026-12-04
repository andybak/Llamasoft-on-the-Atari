#pragma once

#include "palette.h"
#include <filesystem>
#include <future>
#include <span>
#include <string>

namespace trip_native {
class Controls;
class Patterns;

struct PatchSelection {
  std::filesystem::path path;
  bool failed = false;
};

std::future<PatchSelection> ChoosePatchFile(SDL_Window* window, bool save, std::filesystem::path initial,
                                            bool wave_bank = false);
bool WriteBankFile(const std::filesystem::path& path, std::span<const uint8_t> bytes);
bool HasExtension(const std::filesystem::path& path, const char* extension);
bool SavePatch(const std::filesystem::path& path, const Controls& controls, const Patterns& patterns,
               const PalettePhases& phases);
bool LoadPatch(const std::filesystem::path& path, Controls& controls, Patterns& patterns,
               PalettePhases& phases);
}  // namespace trip_native

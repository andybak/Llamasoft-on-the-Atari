#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <filesystem>
#include <string_view>

namespace trip_native {
SDL_Texture* MakeMacFont(SDL_Renderer* renderer, std::array<int, 95>& advances, int cell, int columns);
bool WriteMacFile(const std::filesystem::path& path, std::string_view contents);
}  // namespace trip_native

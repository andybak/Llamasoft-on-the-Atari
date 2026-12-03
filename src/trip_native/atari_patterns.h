#pragma once

#include "pattern.h"
#include <filesystem>
#include <string_view>
#include <span>

namespace trip_native {
std::vector<uint8_t> ReadAtariAsset(const std::filesystem::path& dir, std::string_view lowercase_name);
bool DecodeAtariPatterns(std::span<const uint8_t> data, PatternDefinitions& patterns);
// Replace only the three banks after a complete, valid import.
bool LoadAtariPatterns(const std::filesystem::path& file, PatternDefinitions& patterns);
bool LoadStartupPatterns(const std::filesystem::path& executable_dir, PatternDefinitions& patterns);
}  // namespace trip_native

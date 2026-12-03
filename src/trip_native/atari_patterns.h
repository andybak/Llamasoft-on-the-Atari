#pragma once

#include "pattern.h"
#include <filesystem>

namespace trip_native {
// Replace only the three banks after a complete, valid import.
bool LoadAtariPatterns(const std::filesystem::path& file, PatternDefinitions& patterns);
bool LoadStartupPatterns(const std::filesystem::path& executable_dir, PatternDefinitions& patterns);
}  // namespace trip_native

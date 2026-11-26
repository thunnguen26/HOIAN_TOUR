#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace vlt {

bool writePng(const std::filesystem::path& path, int width, int height,
              const std::vector<std::uint8_t>& rgbaPixels);

}  // namespace vlt

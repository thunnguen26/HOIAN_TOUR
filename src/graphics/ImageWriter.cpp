#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include "graphics/ImageWriter.h"

#include <cstddef>

namespace vlt {

bool writePng(const std::filesystem::path& path, int width, int height,
              const std::vector<std::uint8_t>& rgbaPixels) {
    if (width <= 0 || height <= 0 ||
        rgbaPixels.size() != static_cast<std::size_t>(width) *
                                 static_cast<std::size_t>(height) * 4) {
        return false;
    }

    stbi_flip_vertically_on_write(1);
    const int written = stbi_write_png(
        path.string().c_str(), width, height, 4, rgbaPixels.data(), width * 4);
    stbi_flip_vertically_on_write(0);
    return written != 0;
}

}  // namespace vlt

#include "pixel_shuffle.hpp"

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace pixel_shuffle {

Image load_image(const std::filesystem::path& path) {
    const std::string filename = path.string();
    int width = 0;
    int height = 0;
    int source_channels = 0;

    using StbiImage = std::unique_ptr<stbi_uc, decltype(&stbi_image_free)>;
    StbiImage decoded(
        stbi_load(filename.c_str(), &width, &height, &source_channels, STBI_rgb_alpha),
        &stbi_image_free);

    if (!decoded) {
        const char* reason = stbi_failure_reason();
        throw std::runtime_error(
            "Cannot load image '" + filename + "': " +
            (reason != nullptr ? reason : "unknown stb_image error"));
    }
    if (width <= 0 || height <= 0) {
        throw std::runtime_error("Image has invalid dimensions");
    }

    const auto w = static_cast<std::size_t>(width);
    const auto h = static_cast<std::size_t>(height);
    const auto max_size = std::numeric_limits<std::size_t>::max();
    if (w > max_size / h || w * h > max_size / 4) {
        throw std::length_error("Image dimensions are too large");
    }

    const std::size_t bytes = w * h * 4;
    if (bytes > std::vector<std::uint8_t>().max_size()) {
        throw std::length_error("Image is too large for this system");
    }

    return Image{width, height, std::vector<std::uint8_t>(decoded.get(), decoded.get() + bytes)};
}

void save_png(const Image& image, const std::filesystem::path& path) {
    if (image.width <= 0 || image.height <= 0 ||
        image.width > std::numeric_limits<int>::max() / 4) {
        throw std::invalid_argument("Image dimensions are invalid for PNG output");
    }

    const std::size_t expected =
        static_cast<std::size_t>(image.width) *
        static_cast<std::size_t>(image.height) * 4;
    if (image.rgba.size() != expected) {
        throw std::invalid_argument("RGBA buffer size does not match image dimensions");
    }

    const std::string filename = path.string();
    if (stbi_write_png(
            filename.c_str(), image.width, image.height, STBI_rgb_alpha,
            image.rgba.data(), image.width * 4) == 0) {
        throw std::runtime_error("Cannot write PNG image: " + filename);
    }
}

}  // namespace pixel_shuffle
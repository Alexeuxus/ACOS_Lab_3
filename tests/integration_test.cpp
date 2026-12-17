#include "pixel_shuffle.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error("Test failed: " + message);
    }
}

pixel_shuffle::Image make_synthetic_image(int width, int height) {
    pixel_shuffle::Image img;
    img.width = width;
    img.height = height;
    img.rgba.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);

    for (std::size_t i = 0; i < img.pixel_count(); ++i) {
        img.rgba[i * 4 + 0] = static_cast<std::uint8_t>((i * 37) % 256);
        img.rgba[i * 4 + 1] = static_cast<std::uint8_t>((i * 73 + 11) % 256);
        img.rgba[i * 4 + 2] = static_cast<std::uint8_t>((i * 19 + 97) % 256);
        img.rgba[i * 4 + 3] = 255;
    }
    return img;
}

std::vector<std::uint32_t> extract_sorted_pixels(const pixel_shuffle::Image& img) {
    std::vector<std::uint32_t> packed;
    packed.reserve(img.pixel_count());
    for (std::size_t i = 0; i < img.pixel_count(); ++i) {
        const std::uint32_t px =
            (static_cast<std::uint32_t>(img.rgba[i * 4 + 0]) << 24) |
            (static_cast<std::uint32_t>(img.rgba[i * 4 + 1]) << 16) |
            (static_cast<std::uint32_t>(img.rgba[i * 4 + 2]) << 8) |
            static_cast<std::uint32_t>(img.rgba[i * 4 + 3]);
        packed.push_back(px);
    }
    std::sort(packed.begin(), packed.end());
    return packed;
}

void test_end_to_end_pipeline() {
    const int width = 64;
    const int height = 48;
    const std::uint64_t seed = 123456789ULL;

    const pixel_shuffle::Image original = make_synthetic_image(width, height);

    const pixel_shuffle::Image shuffled_single =
        pixel_shuffle::shuffle_image(original, /*workers=*/1, /*chunk_pixels=*/128, /*queue_capacity=*/2, seed);
    const pixel_shuffle::Image shuffled_multi =
        pixel_shuffle::shuffle_image(original, /*workers=*/4, /*chunk_pixels=*/128, /*queue_capacity=*/4, seed);

    require(shuffled_multi.width == width && shuffled_multi.height == height,
            "Output image dimensions must match input");
    require(shuffled_single.rgba == shuffled_multi.rgba,
            "Shuffle output must be deterministic across different worker counts");
    require(shuffled_multi.rgba != original.rgba,
            "Shuffled image must differ from original");

    require(extract_sorted_pixels(original) == extract_sorted_pixels(shuffled_multi),
            "Pixel multiset must be preserved after shuffling");

    const std::filesystem::path temp_dir = std::filesystem::temp_directory_path();
    const std::filesystem::path out_png = temp_dir / "pixel_shuffle_integration_test.png";
    std::filesystem::remove(out_png);

    pixel_shuffle::save_png(shuffled_multi, out_png);
    require(std::filesystem::exists(out_png), "Output PNG file was not created");

    const pixel_shuffle::Image reloaded = pixel_shuffle::load_image(out_png);
    std::filesystem::remove(out_png);

    require(reloaded.width == width && reloaded.height == height,
            "Reloaded PNG dimensions mismatch");
    require(reloaded.rgba == shuffled_multi.rgba,
            "Reloaded PNG pixel data differs from saved image");
}

}  // namespace

int main() {
    try {
        test_end_to_end_pipeline();
        std::cout << "Integration test passed!\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << ex.what() << '\n';
        return 1;
    }
}

#include "pixel_shuffle.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <limits>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>

namespace {

struct Options {
    std::filesystem::path input;
    std::filesystem::path output;
    std::size_t workers = 0;
    std::size_t chunk_pixels = 16'384;
    std::size_t queue_capacity = 0;
    std::optional<std::uint64_t> seed;
    bool help = false;
};

void print_usage(std::ostream& out, const char* program) {
    out << "Usage: " << program << " --input IMAGE --output IMAGE.png [options]\n\n"
        << "Options:\n"
        << "  --workers N          Consumer threads (default: hardware concurrency)\n"
        << "  --chunk-pixels N     Pixels per queued job (default: 16384)\n"
        << "  --queue-capacity N   Queued jobs (default: 2 * workers)\n"
        << "  --seed N             Random seed (default: generated at startup)\n"
        << "  --help               Show this help\n";
}

template <typename Integer>
Integer parse_integer(std::string_view text, std::string_view option, bool allow_zero = false) {
    Integer value{};
    const auto [end, error] =
        std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() ||
        (!allow_zero && value == 0)) {
        throw std::invalid_argument("Invalid value for " + std::string(option));
    }
    return value;
}

std::string value_after(int& index, int argc, char** argv, std::string_view option) {
    if (++index >= argc) {
        throw std::invalid_argument("Missing value after " + std::string(option));
    }
    return argv[index];
}

Options parse_options(int argc, char** argv) {
    Options result;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--help" || arg == "-h") {
            result.help = true;
            return result;
        } else if (arg == "--input" || arg == "-i") {
            result.input = value_after(i, argc, argv, arg);
        } else if (arg == "--output" || arg == "-o") {
            result.output = value_after(i, argc, argv, arg);
        } else if (arg == "--workers") {
            result.workers = parse_integer<std::size_t>(value_after(i, argc, argv, arg), arg);
        } else if (arg == "--chunk-pixels") {
            result.chunk_pixels =
                parse_integer<std::size_t>(value_after(i, argc, argv, arg), arg);
        } else if (arg == "--queue-capacity") {
            result.queue_capacity =
                parse_integer<std::size_t>(value_after(i, argc, argv, arg), arg);
        } else if (arg == "--seed") {
            result.seed = parse_integer<std::uint64_t>(
                value_after(i, argc, argv, arg), arg, true);
        } else {
            throw std::invalid_argument("Unknown option: " + std::string(arg));
        }
    }

    if (result.input.empty() || result.output.empty()) {
        throw std::invalid_argument("Both --input and --output are required");
    }

    std::string extension = result.output.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (extension != ".png") {
        throw std::invalid_argument("Output filename must end in .png");
    }
    return result;
}

std::uint64_t choose_seed(const std::optional<std::uint64_t>& requested) {
    if (requested) {
        return *requested;
    }
    std::random_device device;
    std::seed_seq sequence{device(), device(), device(), device()};
    return std::mt19937_64(sequence)();
}

std::size_t resolve_workers(std::size_t requested, std::size_t pixel_count) {
    if (requested == 0) {
        const unsigned int detected = std::thread::hardware_concurrency();
        requested = detected == 0 ? 1 : static_cast<std::size_t>(detected);
    }
    return std::min(requested, pixel_count);
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 1) {
            print_usage(std::cerr, argv[0]);
            return 2;
        }

        const Options options = parse_options(argc, argv);
        if (options.help) {
            print_usage(std::cout, argv[0]);
            return 0;
        }

        std::error_code file_error;
        if (std::filesystem::exists(options.output, file_error) && !file_error) {
            file_error.clear();
            if (std::filesystem::equivalent(options.input, options.output, file_error) &&
                !file_error) {
                throw std::invalid_argument("Input and output must be different files");
            }
        }

        const pixel_shuffle::Image input = pixel_shuffle::load_image(options.input);
        const std::size_t pixels = input.pixel_count();
        if (pixels == 0) {
            throw std::invalid_argument("Input image contains no pixels");
        }

        const std::size_t workers = resolve_workers(options.workers, pixels);
        const std::size_t default_capacity =
            workers > std::numeric_limits<std::size_t>::max() / 2
                ? workers
                : workers * 2;
        const std::size_t capacity =
            options.queue_capacity == 0 ? default_capacity : options.queue_capacity;
        const std::uint64_t seed = choose_seed(options.seed);

        const auto start = std::chrono::steady_clock::now();
        const pixel_shuffle::Image output = pixel_shuffle::shuffle_image(
            input, workers, options.chunk_pixels, capacity, seed);
        const auto stop = std::chrono::steady_clock::now();
        pixel_shuffle::save_png(output, options.output);

        const std::chrono::duration<double> elapsed = stop - start;
        std::cout << "Input: " << options.input << '\n'
                  << "Output: " << options.output << '\n'
                  << "Size: " << input.width << 'x' << input.height
                  << " (" << pixels << " pixels)\n"
                  << "Consumers: " << workers << '\n'
                  << "Chunk size: " << options.chunk_pixels << " pixels\n"
                  << "Queue capacity: " << capacity << '\n'
                  << "Seed: " << seed << '\n'
                  << "Shuffle time: " << elapsed.count() << " s\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}
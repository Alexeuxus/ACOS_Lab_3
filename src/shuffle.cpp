#include "pixel_shuffle.hpp"

#include <algorithm>
#include <exception>
#include <numeric>
#include <random>
#include <thread>

namespace pixel_shuffle {
namespace {

struct Chunk {
    std::size_t begin;
    std::size_t end;
};

}  // namespace

Image shuffle_image(
    const Image& input,
    std::size_t workers,
    std::size_t chunk_pixels,
    std::size_t queue_capacity,
    std::uint64_t seed) {
    if (input.width <= 0 || input.height <= 0 || input.rgba.empty() ||
        input.rgba.size() % 4 != 0) {
        throw std::invalid_argument("Input image has an invalid RGBA buffer");
    }
    if (workers == 0 || chunk_pixels == 0 || queue_capacity == 0) {
        throw std::invalid_argument("Workers, chunk size and queue capacity must be positive");
    }

    const std::size_t count = input.pixel_count();
    std::vector<std::size_t> permutation(count);
    std::iota(permutation.begin(), permutation.end(), std::size_t{0});

    std::mt19937_64 generator(seed);
    for (std::size_t remaining = count; remaining > 1; --remaining) {
        std::uniform_int_distribution<std::size_t> pick(0, remaining - 1);
        std::swap(permutation[remaining - 1], permutation[pick(generator)]);
    }

    Image output{input.width, input.height, std::vector<std::uint8_t>(input.rgba.size())};
    BlockingQueue<Chunk> queue(queue_capacity);
    std::mutex failure_mutex;
    std::exception_ptr failure;

    const auto report_failure = [&](std::exception_ptr error) {
        {
            std::lock_guard lock(failure_mutex);
            if (!failure) {
                failure = error;
            }
        }
        queue.close();
    };

    std::vector<std::thread> consumers;
    std::thread producer;
    try {
        consumers.reserve(workers);
        for (std::size_t i = 0; i < workers; ++i) {
            consumers.emplace_back([&] {
                try {
                    Chunk chunk{};
                    while (queue.pop(chunk)) {
                        for (std::size_t destination = chunk.begin;
                             destination < chunk.end;
                             ++destination) {
                            const std::size_t source = permutation[destination];
                            std::copy_n(
                                input.rgba.data() + source * 4,
                                4,
                                output.rgba.data() + destination * 4);
                        }
                    }
                } catch (...) {
                    report_failure(std::current_exception());
                }
            });
        }

        producer = std::thread([&] {
            try {
                for (std::size_t begin = 0; begin < count;) {
                    const std::size_t end = begin + std::min(chunk_pixels, count - begin);
                    if (!queue.push(Chunk{begin, end})) {
                        break;
                    }
                    begin = end;
                }
            } catch (...) {
                report_failure(std::current_exception());
            }
            queue.close();
        });
    } catch (...) {
        report_failure(std::current_exception());
    }

    if (producer.joinable()) {
        producer.join();
    }
    queue.close();
    for (std::thread& consumer : consumers) {
        if (consumer.joinable()) {
            consumer.join();
        }
    }

    if (failure) {
        std::rethrow_exception(failure);
    }
    return output;
}

}  // namespace pixel_shuffle
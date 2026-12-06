// Port of filtra_kernels/src/merge.rs

#include "merge.hpp"

#include "simd.hpp"

#include <vector>

namespace filtra_kernels {

void merge(std::span<const Source> inputs, const Target& dst) {
    std::vector<IntRect> rects;
    rects.reserve(inputs.size());
    for (const Source& input : inputs) {
        rects.push_back(input.rect());
    }
    std::vector<std::span<const uint8_t>> rows(inputs.size());
    std::vector<Source> rows_for_chunks;

    for_each_segment(dst, rects, [&](int32_t y, int32_t x0, int32_t x1,
                                    std::span<uint8_t> output) {
        // Inputs that don't cover the segment are transparent, which source over leaves out.
        size_t count = 0;
        for (size_t i = 0; i < inputs.size(); i += 1) {
            rows[i] = inputs[i].row_or_empty(y, x0, x1);
            if (!rows[i].empty()) {
                count += 1;
            }
        }

        if (count == 0) {
            std::fill(output.begin(), output.end(), uint8_t{0});
            return;
        }

        bool started = false;

        for (size_t i = 0; i < inputs.size(); i += 1) {
            if (rows[i].empty()) {
                continue;
            }

            if (!started) {
                std::memcpy(output.data(), rows[i].data(), output.size());
                started = true;
                continue;
            }

            const std::array<std::span<const uint8_t>, 1> chunks{rows[i]};
            for_each_chunk<1>(chunks, output,
                              [](size_t, const std::array<const uint8_t*, 1>& source,
                                 uint8_t* chunk) {
                                  const Wide backdrop = Wide::load(chunk);
                                  combine(Wide::load(source[0]), backdrop, source_over)
                                      .store(chunk);
                              });
        }
    });
}

} // namespace filtra_kernels

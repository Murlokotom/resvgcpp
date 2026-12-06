// Port of filtra_kernels/src/morphology.rs

#include "morphology.hpp"

#include "simd.hpp"

#include <cstring>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace filtra_kernels {
namespace {

constexpr size_t BAND = 8;

using filtra_types::MorphologyOperator;

/// The row of an intermediate image at vertical index `y`, or nothing when it is outside.
using RowFn = std::function<std::span<const uint8_t>(int64_t)>;

/// `a` and `b` combined with the operator, per byte.
template<bool DILATE>
u8x32 apply(const u8x32& a, const u8x32& b) {
    if constexpr (DILATE) {
        return max(a, b);
    } else {
        return min(a, b);
    }
}

void accumulate(bool dilate, std::optional<std::span<const uint8_t>> row, std::span<uint8_t> output) {
    const auto body = [](const std::array<const uint8_t*, 1>& chunks, uint8_t* out) {
        const u8x32 current = u8x32::from_slice(out);
        apply<true>(current, u8x32::from_slice(chunks[0])).store_slice(out);
    };
    const auto body_min = [](const std::array<const uint8_t*, 1>& chunks, uint8_t* out) {
        const u8x32 current = u8x32::from_slice(out);
        apply<false>(current, u8x32::from_slice(chunks[0])).store_slice(out);
    };

    const std::array<std::span<const uint8_t>, 1> inputs{
        row.has_value() ? *row : std::span<const uint8_t>{}};

    if (dilate) {
        for_each_chunk<1>(inputs, output,
                          [&](size_t, const std::array<const uint8_t*, 1>& chunks, uint8_t* out) {
                              body(chunks, out);
                          });
    } else {
        for_each_chunk<1>(inputs, output,
                          [&](size_t, const std::array<const uint8_t*, 1>& chunks, uint8_t* out) {
                              body_min(chunks, out);
                          });
    }
}

void min_max(bool dilate, std::optional<std::span<const uint8_t>> a,
             std::optional<std::span<const uint8_t>> b, std::span<uint8_t> output) {
    const std::array<std::span<const uint8_t>, 2> inputs{
        a.has_value() ? *a : std::span<const uint8_t>{},
        b.has_value() ? *b : std::span<const uint8_t>{}};

    const auto iterate = [&](auto&& body) {
        for_each_chunk<2>(inputs, output,
                          [&](size_t, const std::array<const uint8_t*, 2>& chunks, uint8_t* out) {
                              body(chunks, out);
                          });
    };

    if (dilate) {
        iterate([](const std::array<const uint8_t*, 2>& chunks, uint8_t* out) {
            apply<true>(u8x32::from_slice(chunks[0]), u8x32::from_slice(chunks[1]))
                .store_slice(out);
        });
    } else {
        iterate([](const std::array<const uint8_t*, 2>& chunks, uint8_t* out) {
            apply<false>(u8x32::from_slice(chunks[0]), u8x32::from_slice(chunks[1]))
                .store_slice(out);
        });
    }
}

void assign(std::optional<std::span<const uint8_t>> row, std::span<uint8_t> output) {
    if (row.has_value()) {
        std::memcpy(output.data(), row->data(), output.size());
    } else {
        std::fill(output.begin(), output.end(), uint8_t{0});
    }
}

/// One round of the 8x8 transpose: interleaves the low and high halves pairwise.
std::array<u32x8, 8> transpose8(const std::array<u32x8, 8>& vectors) {
    // Each round rotates the 6 bits of (vector, lane) by one, so three swap them.
    std::array<u32x8, 8> current = vectors;

    for (int round = 0; round < 3; round += 1) {
        std::array<u32x8, 8> next = current;

        for (size_t i = 0; i < 4; i += 1) {
            const auto [low, high] = interleave_u32x8(current[i], current[i + 4]);
            next[2 * i] = low;
            next[2 * i + 1] = high;
        }

        current = next;
    }

    return current;
}

void transpose(const std::array<std::optional<std::span<const uint8_t>>, BAND>& rows,
               std::span<uint8_t> columns) {
    const size_t width = columns.size() / (BAND * 4);
    const size_t full = width / BAND * BAND;

    for (size_t x = 0; x < full; x += BAND) {
        std::array<u32x8, BAND> vectors{};

        for (size_t k = 0; k < BAND; k += 1) {
            if (rows[k].has_value()) {
                vectors[k] = bitcast<u32x8>(u8x32::from_slice(rows[k]->data() + x * 4));
            }
        }

        const auto transposed = transpose8(vectors);

        for (size_t k = 0; k < BAND; k += 1) {
            bitcast<u8x32>(transposed[k]).store_slice(columns.data() + (x + k) * BAND * 4);
        }
    }

    for (size_t x = full; x < width; x += 1) {
        for (size_t k = 0; k < BAND; k += 1) {
            const std::optional<std::span<const uint8_t>> pixel =
                rows[k].has_value() ? std::optional(rows[k]->subspan(x * 4, 4)) : std::nullopt;

            assign(pixel, columns.subspan((x * BAND + k) * 4, 4));
        }
    }
}

void untranspose(std::span<const uint8_t> columns,
                 std::array<std::optional<std::span<uint8_t>>, BAND>& rows) {
    const size_t width = columns.size() / (BAND * 4);
    const size_t full = width / BAND * BAND;

    for (size_t x = 0; x < full; x += BAND) {
        std::array<u32x8, BAND> vectors{};

        for (size_t k = 0; k < BAND; k += 1) {
            vectors[k] = bitcast<u32x8>(u8x32::from_slice(columns.data() + (x + k) * BAND * 4));
        }

        const auto transposed = transpose8(vectors);

        for (size_t k = 0; k < BAND; k += 1) {
            if (rows[k].has_value()) {
                bitcast<u8x32>(transposed[k]).store_slice(rows[k]->data() + x * 4);
            }
        }
    }

    for (size_t x = full; x < width; x += 1) {
        for (size_t k = 0; k < BAND; k += 1) {
            if (rows[k].has_value()) {
                std::memcpy(rows[k]->data() + x * 4, columns.data() + (x * BAND + k) * 4, 4);
            }
        }
    }
}

/// van Herk/Gil-Werman over the rows that `outputs` covers.
void sliding(bool dilate, const RowFn& rows, std::pair<int64_t, int64_t> present, int64_t first,
             uint32_t r, size_t len, std::vector<uint8_t>& scratch,
             std::span<std::span<uint8_t>> outputs) {
    const int64_t window = 2 * static_cast<int64_t>(r) + 1;
    const auto row = [&](int64_t i) -> std::optional<std::span<const uint8_t>> {
        return (present.first <= i && i < present.second) ? std::optional(rows(i)) : std::nullopt;
    };
    size_t next_output = 0;
    int64_t block = first;

    while (next_output < outputs.size()) {
        const int64_t lo = block > present.first ? block : present.first;
        const int64_t hi = (block + window) < present.second ? (block + window) : present.second;
        const int64_t stored64 = hi - lo;
        const size_t stored = stored64 > 0 ? static_cast<size_t>(stored64) : 0;

        scratch.resize((stored + 1) * len, 0);

        uint8_t* const suffixes = scratch.data();
        uint8_t* const prefix = scratch.data() + stored * len;

        for (size_t k = stored; k > 0; k -= 1) {
            const size_t index = k - 1;
            uint8_t* const output = suffixes + index * len;
            const std::span<const uint8_t> current = rows(lo + static_cast<int64_t>(index));

            if (index + 1 < stored) {
                min_max(dilate, current,
                        std::span<const uint8_t>(suffixes + (index + 1) * len, len), {output, len});
            } else if (hi < block + window) {
                min_max(dilate, current, std::nullopt, {output, len});
            } else {
                std::memcpy(output, current.data(), len);
            }
        }

        const auto suffix = [&](int64_t i) -> std::optional<std::span<const uint8_t>> {
            const bool transparent = i >= hi || stored == 0 || (i < lo && !dilate);
            if (transparent) {
                return std::nullopt;
            }

            const int64_t start = i > lo ? i : lo;
            return std::span<const uint8_t>(
                suffixes + static_cast<size_t>(start - lo) * len, len);
        };

        std::fill(prefix, prefix + len, dilate ? uint8_t{0} : uint8_t{255});

        for (int64_t j = 0; j < window; j += 1) {
            if (next_output >= outputs.size()) {
                return;
            }

            if (j > 0) {
                accumulate(dilate, row(block + window + j - 1), {prefix, len});
            }

            min_max(dilate, suffix(block + j), std::span<const uint8_t>(prefix, len),
                    outputs[next_output]);
            next_output += 1;
        }

        block += window;
    }
}

void vertical(bool dilate, const Source& src, Target dst, uint32_t r,
              std::vector<uint8_t>& scratch) {
    const filtra_core::IntRect rect = dst.rect();
    const filtra_core::IntRect source = src.rect();
    const int64_t first = static_cast<int64_t>(rect.y0) - static_cast<int64_t>(r);

    const RowFn rows = [&](int64_t y) {
        const auto row = src.row(static_cast<int32_t>(y), rect.x0, rect.x1);
        return row.has_value() ? *row : std::span<const uint8_t>{};
    };
    const std::pair<int64_t, int64_t> present{source.y0, source.y1};
    const size_t len = static_cast<size_t>(rect.width()) * 4;

    Target target = dst;
    RowsMut row_iter = target.rows_mut();
    std::vector<std::span<uint8_t>> outputs;
    outputs.reserve(static_cast<size_t>(rect.height()));

    while (auto row = row_iter.next()) {
        outputs.push_back(row->bytes);
    }

    sliding(dilate, rows, present, first, r, len, scratch, outputs);
}

void horizontal(bool dilate, const Source& src, const Target& dst, uint32_t r,
                std::vector<uint8_t>& scratch) {
    const filtra_core::IntRect rect = dst.rect();
    const filtra_core::IntRect source = src.rect();
    const size_t width = static_cast<size_t>(rect.width());
    const int64_t first = static_cast<int64_t>(rect.x0) - static_cast<int64_t>(r);
    std::vector<uint8_t> columns(static_cast<size_t>(source.width()) * BAND * 4, 0);
    std::vector<uint8_t> results(width * BAND * 4, 0);
    std::vector<uint8_t> band_rows(BAND * 4, 0);

    Target target = dst;
    RowsMut row_iter = target.rows_mut();

    while (true) {
        std::array<std::optional<RowMut>, BAND> band;

        for (size_t k = 0; k < BAND; k += 1) {
            band[k] = row_iter.next();
        }

        if (!band[0].has_value()) {
            return;
        }

        const int32_t y = band[0]->y;
        std::array<std::optional<std::span<const uint8_t>>, BAND> inputs;

        for (size_t k = 0; k < BAND; k += 1) {
            if (band[k].has_value()) {
                const auto row = src.row(y + static_cast<int32_t>(k), source.x0, source.x1);
                inputs[k] = row.has_value() ? std::optional(*row) : std::nullopt;
            }
        }

        transpose(inputs, columns);

        const RowFn column = [&](int64_t x) {
            const size_t start = static_cast<size_t>(x - static_cast<int64_t>(source.x0)) * BAND * 4;
            return std::span<const uint8_t>(columns.data() + start, BAND * 4);
        };
        const std::pair<int64_t, int64_t> present{source.x0, source.x1};
        std::vector<std::span<uint8_t>> outputs;
        outputs.reserve(width);

        for (size_t x = 0; x < width; x += 1) {
            outputs.push_back(std::span<uint8_t>(results.data() + x * BAND * 4, BAND * 4));
        }

        sliding(dilate, column, present, first, r, BAND * 4, scratch, outputs);

        std::array<std::optional<std::span<uint8_t>>, BAND> output_rows;

        for (size_t k = 0; k < BAND; k += 1) {
            if (band[k].has_value()) {
                output_rows[k] = band[k]->bytes;
            }
        }

        untranspose(results, output_rows);
    }
}

} // namespace

void morphology(const Source& src, const Target& dst, MorphologyOperator operator_,
                const std::array<uint32_t, 2>& radius) {
    const uint32_t rx = radius[0];
    const uint32_t ry = radius[1];
    const bool dilate = operator_ == MorphologyOperator::Dilate;

    const filtra_core::IntRect rect = dst.rect();
    const filtra_core::IntRect source = src.rect();
    const int64_t x0 = std::max(static_cast<int64_t>(rect.x0) - static_cast<int64_t>(rx),
                                static_cast<int64_t>(source.x0));
    const int64_t x1 = std::min(static_cast<int64_t>(rect.x1) + static_cast<int64_t>(rx),
                                static_cast<int64_t>(source.x1));
    const int32_t x0_ = static_cast<int32_t>(x0);
    const int32_t x1_ = static_cast<int32_t>(x1 > x0 ? x1 : x0);
    const uint32_t width = static_cast<uint32_t>(x1_ - x0_);
    const uint32_t height = rect.height();
    std::vector<uint8_t> columns(static_cast<size_t>(width) * height * 4, 0);
    std::vector<uint8_t> scratch;

    const Target target = Target::new_(columns, width, height, x0_, rect.y0);
    vertical(dilate, src, target, ry, scratch);
    const Source source_ = Source::new_(columns, width, height, x0_, rect.y0);
    horizontal(dilate, source_, dst, rx, scratch);
}

} // namespace filtra_kernels

// Port of filtra_core/src/blur.rs

#pragma once

#include "rect.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace filtra_core {

/// Columns or rows from `.0` inclusive to `.1` exclusive.
struct Span {
    int64_t first = 0;
    int64_t second = 0;

    /// The span without pixels.
    static const Span EMPTY;

    /// The span from `start` to `end`.
    static Span new_(int64_t start, int64_t end) {
        return start < end ? Span{start, end} : EMPTY;
    }

    /// The number of pixels.
    size_t len() const { return static_cast<size_t>(second - first); }

    /// Whether the span has no pixels.
    bool is_empty() const { return first >= second; }

    /// Whether the span contains pixel `i`.
    bool contains(int64_t i) const { return first <= i && i < second; }

    /// The pixels in both spans.
    Span intersect(Span other) const {
        return new_(first > other.first ? first : other.first,
                    second < other.second ? second : other.second);
    }

    /// The span extended by `by` pixels on both sides.
    Span grow(int64_t by) const { return map([&](int64_t a, int64_t b) { return std::pair{a - by, b + by}; }); }

    /// The pixels that halving this span makes non-zero.
    Span halved() const {
        return map([](int64_t a, int64_t b) {
            return std::pair{div_euclid2(a - 1), div_euclid2(b) + 1};
        });
    }

    /// The pixels that doubling this span makes non-zero, and that halving reads for it.
    Span doubled() const { return map([](int64_t a, int64_t b) { return std::pair{2 * a - 1, 2 * b + 1}; }); }

    /// The coarser pixels that doubling into this span reads.
    Span doubling_reads() const {
        return map([](int64_t a, int64_t b) {
            return std::pair{div_euclid2(a) - 1, div_euclid2(b - 1) + 2};
        });
    }

    bool operator==(const Span&) const = default;

private:
    /// Euclidean division by two, which rounds towards negative infinity.
    static int64_t div_euclid2(int64_t v) noexcept { return v >> 1; }

    template<typename F>
    Span map(F f) const {
        if (is_empty()) {
            return EMPTY;
        }

        const auto [a, b] = f(first, second);
        return new_(a, b);
    }
};

/// The operation of a pass along one axis.
enum class Op {
    /// The pixels unchanged.
    Copy,
    /// [1, 3, 3, 1] / 8 to every other pixel.
    Halve,
    /// [1, 3] / 4 and [3, 1] / 4 between the pixels.
    Double,
    /// The Gaussian with the weights of the axis.
    Gauss,
};

/// One pass of a blur.
struct Pass {
    /// The operations along x and y.
    std::array<Op, 2> ops{};
    /// The pixels the pass computes along x and y.
    std::array<Span, 2> spans{};

    bool operator==(const Pass&) const = default;
};

/// A Gaussian blur as the passes that apply it.
struct Blur {
    enum class Kind {
        /// The input unchanged.
        Unchanged,
        /// A transparent result.
        Transparent,
        /// The input decimated.
        Decimated,
    };

    Kind kind = Kind::Unchanged;
    /// The passes in execution order (only for `Decimated`).
    std::vector<Pass> passes;
    /// The weights of the Gaussian along x and y from the centre outwards, in units of 2^-15.
    std::array<std::vector<uint16_t>, 2> weights;

    /// The blur of `source` into `target` with the standard deviations `std_dev` in pixels.
    static Blur new_(std::array<float, 2> std_dev, IntRect source, IntRect target);

    bool operator==(const Blur&) const = default;
};

/// The columns and rows of `rect`.
std::array<Span, 2> spans(IntRect rect);

} // namespace filtra_core

// Port of filtra_kernels/src/blur.rs

#include "blur.hpp"

#include "flood.hpp"
#include "mul_q15.hpp"
#include "offset.hpp"
#include "simd.hpp"

#include <cstring>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace filtra_kernels {
namespace {

using filtra_core::Blur;
using filtra_core::Span;
using filtra_core::spans;

constexpr size_t CHUNK = 8;
/// Transparent pixels on each side of every row of an intermediate image.
constexpr size_t PAD = 32;
constexpr size_t MAX_TAPS = 13;
/// The fractional bits of a horizontal Gaussian, which leave room for the sum of two of them.
constexpr uint32_t GAUSS_FRACTION = 6;

/// A chunk of horizontal results: an even and an odd [`Wide`] half.
using Chunk16 = std::array<uint16_t, 32>;
/// A chunk of output pixels.
using Chunk8 = std::array<uint8_t, 32>;

/// Euclidean remainder, which Rust's `rem_euclid` computes for a positive divisor.
int64_t euclid_rem(int64_t value, int64_t divisor) {
    const int64_t result = value % divisor;
    return result < 0 ? result + divisor : result;
}

/// Euclidean quotient, rounding towards negative infinity.
int64_t euclid_div(int64_t value, int64_t divisor) {
    const int64_t quotient = value / divisor;
    return (value % divisor != 0 && (value < 0) != (divisor < 0)) ? quotient - 1 : quotient;
}

/// An intermediate image on x × y with transparent padding.
struct Plane {
    Span x;
    Span y;
    size_t stride = 0;
    std::vector<uint8_t> data;

    static Plane new_(std::array<Span, 2> plane, std::vector<uint8_t> data) {
        const size_t stride = (plane[0].len() + 2 * PAD) * 4;
        data.resize(stride * plane[1].len(), 0);

        // Only the padding is cleared, as a pass writes every pixel in between.
        for (size_t start = 0; start + stride <= data.size(); start += stride) {
            std::fill(data.begin() + static_cast<std::ptrdiff_t>(start),
                      data.begin() + static_cast<std::ptrdiff_t>(start + PAD * 4), uint8_t{0});
            std::fill(data.begin() + static_cast<std::ptrdiff_t>(start + stride - PAD * 4),
                      data.begin() + static_cast<std::ptrdiff_t>(start + stride), uint8_t{0});
        }

        return Plane{plane[0], plane[1], stride, std::move(data)};
    }

    /// The padded row `y`, and the column of its first pixel.
    std::optional<std::pair<std::span<const uint8_t>, int64_t>> row(int64_t y) const {
        if (!this->y.contains(y)) {
            return std::nullopt;
        }

        const size_t start = static_cast<size_t>(y - this->y.first) * stride;
        return std::pair<std::span<const uint8_t>, int64_t>{
            std::span<const uint8_t>(data.data() + start, stride), x.first - static_cast<int64_t>(PAD)};
    }

    std::span<uint8_t> row_mut(int64_t y) {
        const size_t start = static_cast<size_t>(y - this->y.first) * stride + PAD * 4;
        return std::span<uint8_t>(data.data() + start, x.len() * 4);
    }
};

/// The input of a pass: the source or the plane of the pass before.
struct Input {
    std::variant<Source, const Plane*> v;

    std::optional<std::pair<std::span<const uint8_t>, int64_t>> plane_row(int64_t y) const {
        if (const Plane* const* plane = std::get_if<const Plane*>(&v)) {
            return (*plane)->row(y);
        }

        return std::nullopt;
    }
};

/// A horizontal or vertical step of a pass.
struct Op {
    enum class Kind {
        /// The pixels unchanged.
        Copy,
        /// [1, 3, 3, 1] / 8 to every other pixel.
        Halve,
        /// [1, 3] / 4 and [3, 1] / 4 between the pixels.
        Double,
        /// Symmetric weights in 15-bit fixed point, from the centre outwards.
        Gauss,
    };

    Kind kind = Kind::Copy;
    /// The weights of `Gauss`, from the centre outwards.
    const std::vector<uint16_t>* weights = nullptr;

    /// The fractional bits of the horizontal result.
    uint32_t fraction() const {
        switch (kind) {
            case Kind::Copy:
                return 0;
            case Kind::Halve:
                return 3;
            case Kind::Double:
                return 2;
            case Kind::Gauss:
                return GAUSS_FRACTION;
        }

        return 0;
    }

    /// The first input row and the number of rows that output row `y` reads.
    std::pair<int64_t, size_t> rows(int64_t y) const {
        switch (kind) {
            case Kind::Copy:
                return {y, 1};
            case Kind::Halve:
                return {2 * y - 1, 4};
            case Kind::Double:
                return {euclid_div(y, 2) - 1, 3};
            case Kind::Gauss:
                return {y - (static_cast<int64_t>(weights->size()) - 1),
                        2 * weights->size() - 1};
        }

        return {y, 1};
    }

    /// The input columns that the outputs from `x0` to `x1` read.
    Span reads(int64_t x0, int64_t x1) const {
        switch (kind) {
            case Kind::Copy:
                // The Rust code builds the span without normalizing it.
                return Span{x0, x1};
            case Kind::Halve:
                return Span{x0, x1}.doubled();
            case Kind::Double:
                return Span{x0 / 2 - 1, x1 / 2 + 1};
            case Kind::Gauss:
                return Span{x0, x1}.grow(static_cast<int64_t>(weights->size()) - 1);
        }

        return Span{x0, x1};
    }
};

/// The weights from the centre outwards in an array of the largest size, padded with zeros.
std::array<uint16_t, MAX_TAPS / 2 + 1> fixed_weights(const std::vector<uint16_t>& weights) {
    std::array<uint16_t, MAX_TAPS / 2 + 1> fixed{};

    for (size_t i = 0; i < fixed.size() && i < weights.size(); i += 1) {
        fixed[i] = weights[i];
    }

    return fixed;
}

u16x16 times3(const u16x16& v) { return v + (v << 1); }

u16x16 round_bits(const u16x16& v, uint32_t bits) {
    const uint16_t half = static_cast<uint16_t>((uint16_t{1} << bits) >> 1);
    return (v + u16x16::splat(half)) >> static_cast<int>(bits);
}

/// `v` times the Q15 `weight`, rounded.
u16x16 weighted(const u16x16& v, uint16_t weight) {
    return bitcast<u16x16>(mul_q15(bitcast<i16x16>(v), i16x16::splat(static_cast<int16_t>(weight))));
}

void store_wide(Chunk16& out, const Wide& wide) {
    wide.even.store_slice(out.data());
    wide.odd.store_slice(out.data() + 16);
}

/// The horizontal step for the chunks of `out` from column `first`.
void horizontal(const Op& op, std::optional<std::pair<std::span<const uint8_t>, int64_t>> row,
                int64_t first, std::span<Chunk16> out) {
    if (!row.has_value()) {
        for (Chunk16& chunk : out) {
            chunk.fill(0);
        }
        return;
    }

    const auto [row_bytes, origin] = *row;
    // Every chunk reads a fixed window of the row at fixed offsets.
    const Span reads = op.reads(first, first + static_cast<int64_t>(out.size() * CHUNK));
    const uint8_t* data =
        row_bytes.data() + static_cast<size_t>(reads.first - origin) * 4;

    switch (op.kind) {
        case Op::Kind::Copy: {
            for (size_t i = 0; i < out.size(); i += 1) {
                store_wide(out[i], Wide::from_pixels(u8x32::from_slice(data + i * CHUNK * 4)));
            }
            return;
        }
        case Op::Kind::Halve: {
            for (size_t i = 0; i < out.size(); i += 1) {
                const uint8_t* window = data + i * 2 * CHUNK * 4;
                const auto pixels = [&](size_t pixel) {
                    return bitcast<u32x8>(u8x32::from_slice(window + pixel * 4));
                };
                const auto [before_u32, even_u32] =
                    deinterleave_u32x8(pixels(0), pixels(CHUNK));
                const auto [odd_u32, after_u32] =
                    deinterleave_u32x8(pixels(2), pixels(CHUNK + 2));
                const Wide before = Wide::from_pixels(bitcast<u8x32>(before_u32));
                const Wide even = Wide::from_pixels(bitcast<u8x32>(even_u32));
                const Wide odd = Wide::from_pixels(bitcast<u8x32>(odd_u32));
                const Wide after = Wide::from_pixels(bitcast<u8x32>(after_u32));
                const auto taps = [](const u16x16& a, const u16x16& b, const u16x16& c,
                                     const u16x16& d) { return a + d + times3(b + c); };

                store_wide(out[i], Wide{taps(before.even, even.even, odd.even, after.even),
                                        taps(before.odd, even.odd, odd.odd, after.odd)});
            }
            return;
        }
        case Op::Kind::Double: {
            for (size_t i = 0; i + 1 < out.size(); i += 2) {
                const uint8_t* window = data + (i / 2) * CHUNK * 4;
                const auto wide = [&](size_t pixel) {
                    return Wide::from_pixels(u8x32::from_slice(window + pixel * 4));
                };
                const Wide left = wide(0);
                const Wide centre = wide(1);
                const Wide right = wide(2);
                const auto half = [](const u16x16& l, const u16x16& c, const u16x16& r) {
                    const u16x16 centre3 = times3(c);
                    const u32x8 even = bitcast<u32x8>(l + centre3);
                    const u32x8 odd = bitcast<u32x8>(r + centre3);
                    const auto [low, high] = interleave_u32x8(even, odd);
                    return std::pair<u16x16, u16x16>{bitcast<u16x16>(low),
                                                     bitcast<u16x16>(high)};
                };
                const auto [even_low, even_high] = half(left.even, centre.even, right.even);
                const auto [odd_low, odd_high] = half(left.odd, centre.odd, right.odd);

                store_wide(out[i], Wide{even_low, odd_low});
                store_wide(out[i + 1], Wide{even_high, odd_high});
            }
            return;
        }
        case Op::Kind::Gauss: {
            const size_t r = op.weights->size() - 1;
            const auto weights = fixed_weights(*op.weights);

            for (size_t i = 0; i < out.size(); i += 1) {
                const uint8_t* window = data + i * CHUNK * 4;
                const auto wide = [&](size_t pixel) {
                    return Wide::from_pixels(u8x32::from_slice(window + pixel * 4));
                };
                // Every product is rounded, so the pixels get fractional bits first to keep that
                // small.
                const auto term = [](const u16x16& v, uint16_t weight) {
                    return weighted(v << static_cast<int>(GAUSS_FRACTION), weight);
                };
                const Wide centre = wide(r);
                u16x16 even = term(centre.even, weights[0]);
                u16x16 odd = term(centre.odd, weights[0]);

                for (size_t k = 1; k <= r; k += 1) {
                    const Wide a = wide(r + k);
                    const Wide b = wide(r - k);
                    even += term(a.even + b.even, weights[k]);
                    odd += term(a.odd + b.odd, weights[k]);
                }

                store_wide(out[i], Wide{even, odd});
            }
            return;
        }
    }
}

/// The vertical step into the chunks of `out`, from horizontal results with `fraction` fractional
/// bits.
void vertical(const Op& op, uint32_t fraction,
              const std::vector<std::span<const Chunk16>>& rows, bool odd,
              std::span<Chunk8> out) {
    const auto even_odd = [](const Chunk16& chunk) {
        return std::pair<u16x16, u16x16>{u16x16::from_slice(chunk.data()),
                                         u16x16::from_slice(chunk.data() + 16)};
    };
    const auto store = [](Chunk8& chunk, const u16x16& even, const u16x16& od) {
        Wide{even, od}.store(chunk.data());
    };

    switch (op.kind) {
        case Op::Kind::Copy: {
            for (size_t i = 0; i < out.size(); i += 1) {
                const auto [even, od] = even_odd(rows[0][i]);
                store(out[i], round_bits(even, fraction), round_bits(od, fraction));
            }
            return;
        }
        case Op::Kind::Halve: {
            for (size_t i = 0; i < out.size(); i += 1) {
                const auto [a, b, c, d] = std::array{
                    even_odd(rows[0][i]), even_odd(rows[1][i]), even_odd(rows[2][i]),
                    even_odd(rows[3][i])};
                const auto taps = [&](const u16x16& ta, const u16x16& tb, const u16x16& tc,
                                      const u16x16& td) {
                    return round_bits(ta + td + times3(tb + tc), fraction + 3);
                };

                store(out[i], taps(a.first, b.first, c.first, d.first),
                      taps(a.second, b.second, c.second, d.second));
            }
            return;
        }
        case Op::Kind::Double: {
            // An even row is a quarter of the row above and three quarters of the one below
            // it, an odd row three quarters of that one and a quarter of the next.
            const std::span<const Chunk16> outer = odd ? rows[2] : rows[0];
            const std::span<const Chunk16> inner = rows[1];

            for (size_t i = 0; i < out.size(); i += 1) {
                const auto a = even_odd(outer[i]);
                const auto b = even_odd(inner[i]);
                const auto tap = [&](const u16x16& ta, const u16x16& tb) {
                    return round_bits(ta + times3(tb), fraction + 2);
                };

                store(out[i], tap(a.first, b.first), tap(a.second, b.second));
            }
            return;
        }
        case Op::Kind::Gauss: {
            const size_t r = op.weights->size() - 1;
            const auto weights = fixed_weights(*op.weights);
            const uint32_t scale = GAUSS_FRACTION - fraction;
            const auto load = [](const Chunk16& row, size_t half) {
                return u16x16::from_slice(row.data() + half * 16);
            };

            for (size_t chunk = 0; chunk < out.size(); chunk += 1) {
                const auto sum = [&](size_t half) {
                    u16x16 value =
                        weighted(load(rows[r][chunk], half) << static_cast<int>(scale),
                                 weights[0]);

                    for (size_t i = 0; i < r; i += 1) {
                        const u16x16 pair = load(rows[r - 1 - i][chunk], half) +
                                            load(rows[r + 1 + i][chunk], half);
                        value += weighted(pair << static_cast<int>(scale), weights[i + 1]);
                    }

                    return round_bits(value, GAUSS_FRACTION);
                };

                store(out[chunk], sum(0), sum(1));
            }
            return;
        }
    }
}

/// One pass: a horizontal step into 16-bit rows, then a vertical step that combines them.
class Pass {
public:
    Pass(Input input, std::array<Op, 2> ops, Span x)
        : input_(input), ops_(ops), x_(x) {
        // Doubling makes two outputs, an even and an odd one, per input pixel.
        if (ops_[0].kind == Op::Kind::Double) {
            first_ = euclid_div(x_.first, 2) * 2;
            group_ = 2;
        } else {
            first_ = x_.first;
            group_ = 1;
        }

        const size_t span = static_cast<size_t>(x_.second - first_);
        const size_t per_group = group_ * CHUNK;
        const size_t groups = (span + per_group - 1) / per_group;
        const size_t chunks = groups * group_;
        const size_t ring = ops_[1].rows(0).second;

        reads_ = ops_[0].reads(first_, first_ + static_cast<int64_t>(chunks * CHUNK));
        if (std::holds_alternative<Source>(input_.v)) {
            padded_.assign(reads_.len() * 4, 0);
        }

        rows_.assign(ring, std::vector<Chunk16>(chunks));
        held_.assign(ring, std::nullopt);
        staging_.assign(chunks, Chunk8{});
    }

    void row(int64_t y, std::span<uint8_t> out) { row_inner(y, out); }

private:
    void row_inner(int64_t y, std::span<uint8_t> out) {
        const auto [top, count] = ops_[1].rows(y);
        std::array<size_t, MAX_TAPS> slots{};

        for (size_t i = 0; i < count; i += 1) {
            slots[i] = horizontal_row(top + static_cast<int64_t>(i));
        }

        const bool odd = euclid_rem(y, 2) == 1;
        const uint32_t fraction = ops_[0].fraction();

        std::vector<std::span<const Chunk16>> rows;
        rows.reserve(count);

        for (size_t i = 0; i < count; i += 1) {
            rows.push_back(rows_[slots[i]]);
        }

        vertical(ops_[1], fraction, rows, odd, staging_);

        const size_t skip = static_cast<size_t>(x_.first - first_) * 4;
        std::memcpy(out.data(), reinterpret_cast<const uint8_t*>(staging_.data()) + skip,
                    out.size());
    }

    /// The ring slot that holds the horizontal result of input row `y`.
    size_t horizontal_row(int64_t y) {
        const size_t slot =
            static_cast<size_t>(euclid_rem(y, static_cast<int64_t>(rows_.size())));

        if (held_[slot] == std::optional<int64_t>(y)) {
            return slot;
        }

        std::optional<std::pair<std::span<const uint8_t>, int64_t>> row =
            input_.plane_row(y);

        if (!row.has_value() && std::holds_alternative<Source>(input_.v)) {
            const Source& src = std::get<Source>(input_.v);

            if (spans(src.rect())[1].contains(y)) {
                src.copy_row(y, reads_.first, padded_);
                row = std::pair<std::span<const uint8_t>, int64_t>{padded_, reads_.first};
            }
        }

        horizontal(ops_[0], row, first_, rows_[slot]);

        held_[slot] = y;
        return slot;
    }

    Input input_;
    std::array<Op, 2> ops_{};
    Span x_{};
    /// The column of the first horizontal result.
    int64_t first_ = 0;
    /// Two outputs per input pixel for `Double`.
    size_t group_ = 1;
    /// The input columns that the horizontal step reads.
    Span reads_{};
    /// A source row over `reads`, which may reach outside of it.
    std::vector<uint8_t> padded_;
    /// Horizontal results in a ring, with the input row each one holds.
    std::vector<std::vector<Chunk16>> rows_;
    std::vector<std::optional<int64_t>> held_;
    /// The vertical result of the chunks that don't fit the output whole.
    std::vector<Chunk8> staging_;
};

void fill_plane(Input input, std::array<Op, 2> ops, Plane& plane) {
    Pass pass(input, ops, plane.x);

    for (int64_t y = plane.y.first; y < plane.y.second; y += 1) {
        pass.row(y, plane.row_mut(y));
    }
}

void fill_target(Input input, std::array<Op, 2> ops, std::array<Span, 2> target,
                 const Target& dst) {
    const filtra_core::IntRect rect = dst.rect();
    Pass pass(input, ops, target[0]);
    const auto offset = [&](int64_t x) { return static_cast<size_t>(x - rect.x0) * 4; };
    const size_t start = offset(target[0].first);
    const size_t end = offset(target[0].second);
    const Span y = target[1];

    Target target_mut = dst;
    RowsMut rows = target_mut.rows_mut();

    while (std::optional<RowMut> row = rows.next()) {
        const int64_t row_y = row->y;

        if (!y.contains(row_y)) {
            std::fill(row->bytes.begin(), row->bytes.end(), uint8_t{0});
            continue;
        }

        std::fill(row->bytes.begin(),
                  row->bytes.begin() + static_cast<std::ptrdiff_t>(start), uint8_t{0});
        pass.row(row_y, row->bytes.subspan(start, end - start));
        std::fill(row->bytes.begin() + static_cast<std::ptrdiff_t>(end), row->bytes.end(),
                  uint8_t{0});
    }
}

void decimated(const Source& src, const Target& dst, const std::vector<filtra_core::Pass>& passes,
               const std::array<std::vector<uint16_t>, 2>& weights) {
    const auto ops_for = [&](const filtra_core::Pass& pass) {
        std::array<Op, 2> ops{};

        for (size_t a = 0; a < 2; a += 1) {
            switch (pass.ops[a]) {
                case filtra_core::Op::Copy:
                    ops[a] = Op{Op::Kind::Copy, nullptr};
                    break;
                case filtra_core::Op::Halve:
                    ops[a] = Op{Op::Kind::Halve, nullptr};
                    break;
                case filtra_core::Op::Double:
                    ops[a] = Op{Op::Kind::Double, nullptr};
                    break;
                case filtra_core::Op::Gauss:
                    ops[a] = Op{Op::Kind::Gauss, &weights[a]};
                    break;
            }
        }

        return ops;
    };

    const filtra_core::Pass& last = passes.back();
    std::optional<Plane> current;
    std::vector<uint8_t> spare;

    for (size_t i = 0; i + 1 < passes.size(); i += 1) {
        const filtra_core::Pass& pass = passes[i];
        Plane plane = Plane::new_(pass.spans, std::move(spare));
        spare.clear();

        Input input = current.has_value()
                          ? Input{&*current}
                          : Input{src};
        fill_plane(input, ops_for(pass), plane);

        if (current.has_value()) {
            spare = std::move(current->data);
        }

        current = std::move(plane);
    }

    Input input = current.has_value() ? Input{&*current} : Input{src};
    fill_target(input, ops_for(last), last.spans, dst);
}

} // namespace

void gaussian_blur(const Source& src, const Target& dst, const std::array<float, 2>& std_dev) {
    const Blur blur = Blur::new_(std_dev, src.rect(), dst.rect());

    switch (blur.kind) {
        case Blur::Kind::Unchanged:
            offset(src, dst, {0, 0});
            return;
        case Blur::Kind::Transparent:
            flood(dst, {0, 0, 0, 0});
            return;
        case Blur::Kind::Decimated:
            decimated(src, dst, blur.passes, blur.weights);
            return;
    }
}

} // namespace filtra_kernels

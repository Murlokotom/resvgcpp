// Port of filtra_core/src/blur.rs

#include "blur.hpp"

#include <cmath>
#include <utility>

namespace filtra_core {

const Span Span::EMPTY{0, 0};

namespace {

/// Beyond this, a blur spreads any image too thin to leave a visible pixel.
constexpr float MAX_STD_DEV = 1e11f;

/// The weight of the centre followed by those of the distances 1, 2, ...,
/// summing to 2^15 over both sides; empty for an axis that isn't blurred.
struct Axis {
    size_t halvings = 0;
    std::vector<uint16_t> weights;
};

Axis axis_new(float std_dev) {
    if (std::isnan(std_dev) || std_dev <= 0.0f) {
        return Axis{0, {}};
    }

    const double dev = static_cast<double>(std_dev < MAX_STD_DEV ? std_dev : MAX_STD_DEV);
    double variance = dev * dev;
    size_t halvings = 0;

    while (variance > 4.0) {
        variance = (variance - 1.5) / 4.0;
        halvings += 1;
    }

    const size_t radius = static_cast<size_t>(std::ceil(3.0 * std::sqrt(variance)));
    std::vector<double> exact;
    exact.reserve(radius + 1);

    for (size_t i = 0; i <= radius; i += 1) {
        exact.push_back(std::exp(-(static_cast<double>(i * i)) / (2.0 * variance)));
    }

    double tail = 0.0;
    for (size_t i = 1; i < exact.size(); i += 1) {
        tail += exact[i];
    }
    const double total = exact[0] + 2.0 * tail;

    std::vector<uint16_t> weights;
    weights.reserve(exact.size());
    for (const double w : exact) {
        weights.push_back(static_cast<uint16_t>(std::llround(w / total * 32768.0)));
    }

    int64_t sum = static_cast<int64_t>(weights[0]);
    for (size_t i = 1; i < weights.size(); i += 1) {
        sum += 2 * static_cast<int64_t>(weights[i]);
    }

    // The rounding error goes to the centre. A lone centre weight of 2^15 doesn't fit the
    // 15-bit range, and 2^15 - 1 leaves every 8-bit value unchanged.
    const int64_t centre = static_cast<int64_t>(weights[0]) + 32768 - sum;
    weights[0] = static_cast<uint16_t>(centre < 32767 ? centre : 32767);

    return Axis{halvings, std::move(weights)};
}

/// The pixels each pass computes along one axis.
struct Layout {
    /// The halved levels, indexed by level from 1.
    std::vector<Span> down;
    /// The Gaussian on the coarsest level and the levels doubled from it, indexed by level.
    std::vector<Span> up;
};

Layout layout_new(const Axis& axis, size_t levels, Span source, Span target) {
    const auto resampled = [&](size_t level, Span span, Span (*resample)(Span)) {
        return level < axis.halvings ? resample(span) : span;
    };

    std::vector<Span> data{source};
    std::vector<Span> needed{target};

    for (size_t level = 0; level < levels; level += 1) {
        data.push_back(resampled(level, data[level], [](Span s) { return s.halved(); }));
        needed.push_back(resampled(level, needed[level], [](Span s) { return s.doubling_reads(); }));
    }

    const int64_t radius = axis.weights.empty() ? 0 : static_cast<int64_t>(axis.weights.size() - 1);
    const Span gauss = needed[levels].intersect(data[levels].grow(radius));

    std::vector<Span> down(levels + 1, Span::EMPTY);

    if (levels > 0) {
        down[levels] = gauss.grow(radius).intersect(data[levels]);
    }

    for (size_t level = levels; level > 1; level -= 1) {
        const Span read = resampled(level - 1, down[level], [](Span s) { return s.doubled(); });
        down[level - 1] = read.intersect(data[level - 1]);
    }

    std::vector<Span> up(levels + 1, gauss);

    for (size_t level = levels; level > 0; level -= 1) {
        const Span spread = resampled(level - 1, up[level], [](Span s) { return s.doubled(); });
        up[level - 1] = needed[level - 1].intersect(spread);
    }

    return Layout{std::move(down), std::move(up)};
}

} // namespace

Blur Blur::new_(std::array<float, 2> std_dev, IntRect source, IntRect target) {
    std::array<Axis, 2> axes{axis_new(std_dev[0]), axis_new(std_dev[1])};

    if (axes[0].weights.empty() && axes[1].weights.empty()) {
        return Blur{Kind::Unchanged, {}, {}};
    }

    const size_t levels = axes[0].halvings > axes[1].halvings ? axes[0].halvings : axes[1].halvings;
    const std::array<Span, 2> source_spans = spans(source);
    const std::array<Span, 2> target_spans = spans(target);
    const std::array<Layout, 2> layout{
        layout_new(axes[0], levels, source_spans[0], target_spans[0]),
        layout_new(axes[1], levels, source_spans[1], target_spans[1]),
    };

    if (layout[0].up[0].is_empty() || layout[1].up[0].is_empty()) {
        return Blur{Kind::Transparent, {}, {}};
    }

    const auto resampling = [&](size_t level, Op op) {
        return std::array<Op, 2>{
            level < axes[0].halvings ? op : Op::Copy,
            level < axes[1].halvings ? op : Op::Copy,
        };
    };
    const auto gauss = [](const Axis& axis) { return axis.weights.empty() ? Op::Copy : Op::Gauss; };
    const auto down = [&](size_t level) {
        return std::array<Span, 2>{layout[0].down[level], layout[1].down[level]};
    };
    const auto up = [&](size_t level) {
        return std::array<Span, 2>{layout[0].up[level], layout[1].up[level]};
    };

    std::vector<Pass> passes;
    passes.reserve(levels * 2 + 1);

    for (size_t level = 0; level < levels; level += 1) {
        passes.push_back(Pass{resampling(level, Op::Halve), down(level + 1)});
    }

    passes.push_back(Pass{{gauss(axes[0]), gauss(axes[1])}, up(levels)});

    for (size_t level = levels; level > 0; level -= 1) {
        passes.push_back(Pass{resampling(level - 1, Op::Double), up(level - 1)});
    }

    return Blur{Kind::Decimated, std::move(passes), {std::move(axes[0].weights), std::move(axes[1].weights)}};
}

std::array<Span, 2> spans(IntRect rect) {
    const auto span = [](int32_t a, int32_t b) {
        return Span::new_(static_cast<int64_t>(a), static_cast<int64_t>(b));
    };
    return {span(rect.x0, rect.x1), span(rect.y0, rect.y1)};
}

} // namespace filtra_core

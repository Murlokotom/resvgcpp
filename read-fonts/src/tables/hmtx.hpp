// Port of read-fonts-0.47.0/src/tables/hmtx.rs (+\n// generated/generated_hmtx.rs).
//
// The long metrics are `<advance, lsb>` pairs whose count comes from `hhea`;
// `usvg` reads them through `GlyphMetricRecords`. Both the legacy `hmtx` and
// the extended `HMTX` (whose count is a `u32`) are covered.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "fixed.hpp"
#include "font_data.hpp"
#include "types.hpp"

namespace read_fonts::tables::hmtx {

/// Port of `LongMetric`.
struct LongMetric {
    uint16_t advance = 0;
    int16_t side_bearing = 0;

    /// Port of `LongMetric::RAW_BYTE_LEN`.
    static constexpr size_t RAW_BYTE_LEN = 4;
};

namespace detail {

/// Port of `hmtx::advance`: the glyph's record, repeating the last one.
inline std::optional<uint16_t> advance(const std::vector<LongMetric>& metrics, types::GlyphId gid) {
    const size_t ix = size_t(gid.to_u32());
    if (ix < metrics.size()) return metrics[ix].advance;
    if (!metrics.empty()) return metrics.back().advance;
    return std::nullopt;
}

/// Port of `hmtx::side_bearing`: the record's own bearing, else the bare
/// bearings that follow the last long metric.
inline std::optional<int16_t> side_bearing(const std::vector<LongMetric>& metrics,
                                           const std::vector<int16_t>& bearings,
                                           types::GlyphId gid) {
    const size_t ix = size_t(gid.to_u32());
    if (ix < metrics.size()) return metrics[ix].side_bearing;
    const size_t tail = ix - metrics.size();
    if (tail < bearings.size()) return bearings[tail];
    return std::nullopt;
}

/// Port of `FontData::read_array::<LongMetric>(0..count*4)`; any failure reads
/// as an empty array, as `unwrap_or_default` does in Rust.
inline std::vector<LongMetric> read_long_metrics(const FontData& data, size_t count) {
    std::vector<LongMetric> out;
    const size_t end = count * LongMetric::RAW_BYTE_LEN;
    if (end > data.len()) return out;
    out.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const size_t at = i * LongMetric::RAW_BYTE_LEN;
        out.push_back(LongMetric{*data.read_u16(at), *data.read_i16(at + 2)});
    }
    return out;
}

/// Port of `read_array::<i16>(start..start + floor((len-start)/2)*2)`.
inline std::vector<int16_t> read_bearings(const FontData& data, size_t start) {
    std::vector<int16_t> out;
    if (start > data.len()) return out;
    const size_t count = (data.len() - start) / 2;
    out.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        out.push_back(*data.read_i16(start + i * 2));
    }
    return out;
}

} // namespace detail

/// Port of `Hmtx`.
class Hmtx {
public:
    /// Port of `Hmtx::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("hmtx");
    /// Port of `Hmtx::MIN_SIZE`.
    static constexpr size_t MIN_SIZE = 0;

    /// Port of `Hmtx::read` (the count comes from `hhea`).
    static std::optional<Hmtx> read(const FontData& data, uint16_t number_of_h_metrics) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Hmtx table;
        table.data_ = data;
        table.number_of_h_metrics_ = number_of_h_metrics;
        return table;
    }

    /// Port of `Hmtx::h_metrics`.
    const std::vector<LongMetric>& h_metrics() const {
        if (!metrics_read_) {
            metrics_read_ = true;
            metrics_ = detail::read_long_metrics(data_, size_t(number_of_h_metrics_));
        }
        return metrics_;
    }

    /// Port of `Hmtx::left_side_bearings`.
    const std::vector<int16_t>& left_side_bearings() const {
        if (!bearings_read_) {
            bearings_read_ = true;
            bearings_ = detail::read_bearings(data_, size_t(number_of_h_metrics_) * 4);
        }
        return bearings_;
    }

    /// Port of `Hmtx::advance`.
    std::optional<uint16_t> advance(types::GlyphId gid) const {
        return detail::advance(h_metrics(), gid);
    }
    /// Port of `Hmtx::side_bearing`.
    std::optional<int16_t> side_bearing(types::GlyphId gid) const {
        return detail::side_bearing(h_metrics(), left_side_bearings(), gid);
    }

private:
    FontData data_;
    uint16_t number_of_h_metrics_ = 0;
    mutable std::vector<LongMetric> metrics_;
    mutable std::vector<int16_t> bearings_;
    mutable bool metrics_read_ = false;
    mutable bool bearings_read_ = false;
};

/// Port of `HmtxExtended` (`HMTX`, whose count comes from `HHEA`).
class HmtxExtended {
public:
    /// Port of `HmtxExtended::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("HMTX");
    /// Port of `HmtxExtended::MIN_SIZE`.
    static constexpr size_t MIN_SIZE = 0;

    static std::optional<HmtxExtended> read(const FontData& data, uint32_t number_of_h_metrics) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        HmtxExtended table;
        table.data_ = data;
        table.number_of_h_metrics_ = number_of_h_metrics;
        return table;
    }

    const std::vector<LongMetric>& h_metrics() const {
        if (!metrics_read_) {
            metrics_read_ = true;
            metrics_ = detail::read_long_metrics(data_, size_t(number_of_h_metrics_));
        }
        return metrics_;
    }

    const std::vector<int16_t>& left_side_bearings() const {
        if (!bearings_read_) {
            bearings_read_ = true;
            bearings_ = detail::read_bearings(data_, size_t(number_of_h_metrics_) * 4);
        }
        return bearings_;
    }

    std::optional<uint16_t> advance(types::GlyphId gid) const {
        return detail::advance(h_metrics(), gid);
    }
    std::optional<int16_t> side_bearing(types::GlyphId gid) const {
        return detail::side_bearing(h_metrics(), left_side_bearings(), gid);
    }

private:
    FontData data_;
    uint32_t number_of_h_metrics_ = 0;
    mutable std::vector<LongMetric> metrics_;
    mutable std::vector<int16_t> bearings_;
    mutable bool metrics_read_ = false;
    mutable bool bearings_read_ = false;
};

/// Port of `GlyphMetricRecords`: the unvaried records of `hmtx`/`vmtx`,
/// whichever of the pair the font selects.
class GlyphMetricRecords {
public:
    GlyphMetricRecords() = default;
    GlyphMetricRecords(std::vector<LongMetric> metrics, std::vector<int16_t> bearings)
        : metrics_(std::move(metrics)), bearings_(std::move(bearings)) {}

    /// Port of `GlyphMetricRecords::is_empty`.
    bool is_empty() const { return metrics_.empty(); }

    /// Port of `long_metrics`.
    const std::vector<LongMetric>& long_metrics() const { return metrics_; }
    /// Port of `side_bearings`.
    const std::vector<int16_t>& side_bearings() const { return bearings_; }

    /// Port of `GlyphMetricRecords::advance`.
    std::optional<uint16_t> advance(types::GlyphId gid) const { return detail::advance(metrics_, gid); }
    /// Port of `GlyphMetricRecords::side_bearing`.
    std::optional<int16_t> side_bearing(types::GlyphId gid) const {
        return detail::side_bearing(metrics_, bearings_, gid);
    }

    /// Port of `GlyphMetricRecords::stated_advance`.
    ///
    /// A glyph past the end of the font advances by nothing; the last record
    /// covers every glyph after it.
    font_types::F48Dot16 stated_advance(uint32_t num_glyphs, types::GlyphId gid) const {
        if (gid.to_u32() >= num_glyphs) return font_types::F48Dot16{};
        if (metrics_.empty()) return font_types::F48Dot16{};
        const size_t index = std::min(size_t(gid.to_u32()), metrics_.size() - 1);
        return font_types::F48Dot16::from_i32(int32_t(metrics_[index].advance));
    }

    /// Port of `GlyphMetricRecords::stated_side_bearing`.
    std::optional<font_types::F48Dot16> stated_side_bearing(types::GlyphId gid) const {
        const size_t index = size_t(gid.to_u32());
        if (index < metrics_.size()) {
            return font_types::F48Dot16::from_i32(int32_t(metrics_[index].side_bearing));
        }
        const size_t tail = index - metrics_.size();
        if (tail >= bearings_.size()) return std::nullopt;
        return font_types::F48Dot16::from_i32(int32_t(bearings_[tail]));
    }

private:
    std::vector<LongMetric> metrics_;
    std::vector<int16_t> bearings_;
};

} // namespace read_fonts::tables::hmtx

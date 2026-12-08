// Port of harfrust-0.16.1/src/ot/lookup/mod.rs (`Offsets`).

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "ot/lookup/uints.hpp"

namespace harfrust::ot {

/// A run of offsets relative to the start of `data`, each of `width` bytes.
///
/// Port of `Offsets`: the layout tables are read lazily through these, so the
/// bytes stay borrowed from the font unless a matcher copies them.
class Offsets {
public:
    Offsets() = default;

    /// Port of `Offsets::new`.
    static Offsets new_(std::span<const uint8_t> data, size_t start, size_t end, size_t width) {
        Offsets out;
        out.data_ = data;
        if (auto offsets = Uints::new_(data, start, end, width)) {
            out.offsets_ = *offsets;
        }
        return out;
    }

    /// Port of `Offsets::after_first`.
    static Offsets after_first(std::span<const uint8_t> data, size_t start, size_t end,
                               size_t width) {
        const size_t from = start + width > end ? end : start + width;
        return new_(data, from, end, width);
    }

    /// Port of `Offsets::is_null`.
    [[nodiscard]] bool is_null(size_t index) const {
        const auto value = offsets_.get(index);
        return value && *value == 0;
    }

    /// Port of `Offsets::len`.
    [[nodiscard]] size_t len() const { return offsets_.len(); }
    [[nodiscard]] bool is_empty() const { return offsets_.is_empty(); }

    /// Port of `Offsets::data`: the bytes of the child table at `index`,
    /// relative to this run's base.
    ///
    /// Rust calls `FontData::split_off(offset)`, which slices from `offset` to
    /// the end of the font; the child table readers then bound themselves by
    /// their own record counts, so a short slice is not an error here.
    [[nodiscard]] std::optional<std::span<const uint8_t>> data(size_t index) const {
        const auto offset = offsets_.get(index);
        if (!offset || *offset == 0) return std::nullopt;
        if (*offset >= data_.size()) return std::nullopt;
        return data_.subspan(*offset);
    }

private:
    std::span<const uint8_t> data_{};
    Uints offsets_{};
};

} // namespace harfrust::ot

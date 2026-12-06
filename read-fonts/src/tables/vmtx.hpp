// Port of read-fonts-0.47.0/src/tables/vmtx.rs (+\n// generated/generated_vmtx.rs).
//
// `vmtx` holds the same `<advance, tsb>` records as `hmtx`, with the count
// coming from `vhea`; the trailing array is `top_side_bearings`. `VMTX` is the
// extended variant with a `u32` count.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "font_data.hpp"
#include "tables/hmtx.hpp"
#include "types.hpp"

namespace read_fonts::tables::vmtx {

using hmtx::LongMetric;

/// Port of `Vmtx`.
class Vmtx {
public:
    /// Port of `Vmtx::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("vmtx");
    /// Port of `Vmtx::MIN_SIZE`.
    static constexpr size_t MIN_SIZE = 0;

    /// Port of `Vmtx::read` (the count comes from `vhea`).
    static std::optional<Vmtx> read(const FontData& data, uint16_t number_of_long_ver_metrics) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Vmtx table;
        table.data_ = data;
        table.number_of_long_ver_metrics_ = number_of_long_ver_metrics;
        return table;
    }

    /// Port of `Vmtx::v_metrics`.
    const std::vector<LongMetric>& v_metrics() const {
        if (!metrics_read_) {
            metrics_read_ = true;
            metrics_ = hmtx::detail::read_long_metrics(data_, size_t(number_of_long_ver_metrics_));
        }
        return metrics_;
    }

    /// Port of `Vmtx::top_side_bearings`.
    const std::vector<int16_t>& top_side_bearings() const {
        if (!bearings_read_) {
            bearings_read_ = true;
            bearings_ = hmtx::detail::read_bearings(data_, size_t(number_of_long_ver_metrics_) * 4);
        }
        return bearings_;
    }

private:
    FontData data_;
    uint16_t number_of_long_ver_metrics_ = 0;
    mutable std::vector<LongMetric> metrics_;
    mutable std::vector<int16_t> bearings_;
    mutable bool metrics_read_ = false;
    mutable bool bearings_read_ = false;
};

/// Port of `VmtxExtended` (`VMTX`, count from `VHEA`).
class VmtxExtended {
public:
    /// Port of `VmtxExtended::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("VMTX");
    /// Port of `VmtxExtended::MIN_SIZE`.
    static constexpr size_t MIN_SIZE = 0;

    static std::optional<VmtxExtended> read(const FontData& data,
                                            uint32_t number_of_long_ver_metrics) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        VmtxExtended table;
        table.data_ = data;
        table.number_of_long_ver_metrics_ = number_of_long_ver_metrics;
        return table;
    }

    const std::vector<LongMetric>& v_metrics() const {
        if (!metrics_read_) {
            metrics_read_ = true;
            metrics_ = hmtx::detail::read_long_metrics(data_, size_t(number_of_long_ver_metrics_));
        }
        return metrics_;
    }

    const std::vector<int16_t>& top_side_bearings() const {
        if (!bearings_read_) {
            bearings_read_ = true;
            bearings_ = hmtx::detail::read_bearings(data_, size_t(number_of_long_ver_metrics_) * 4);
        }
        return bearings_;
    }

private:
    FontData data_;
    uint32_t number_of_long_ver_metrics_ = 0;
    mutable std::vector<LongMetric> metrics_;
    mutable std::vector<int16_t> bearings_;
    mutable bool metrics_read_ = false;
    mutable bool bearings_read_ = false;
};

} // namespace read_fonts::tables::vmtx

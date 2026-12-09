// Port of read-fonts-0.47.0/src/tables/mort.rs (+ generated_mort.rs).
//
// The older Apple `mort` table. Its chains and features match `morx`, but the
// subtable header uses 16-bit length/coverage where `morx` uses 32, and the
// contextual entries carry byte offsets rather than indices.
//
// As with `morx`, only the structure is here; the state machines are the engine's.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "font_data.hpp"
#include "tables/morx.hpp"
#include "types.hpp"

namespace read_fonts::tables::mort {

/// Port of `Mort`.
class Mort {
public:
    /// Port of `Mort::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("mort");
    /// Port of `Mort::MIN_SIZE`: version, unused, n_chains.
    static constexpr size_t MIN_SIZE = 8;
    /// A `mort` subtable header: length(u16), coverage(u16), flags(u32).
    static constexpr size_t SUBTABLE_HEADER_LEN = 8;
    /// A `mort` chain header: two u32 then two u16.
    static constexpr size_t CHAIN_HEADER_LEN = 12;

    static std::optional<Mort> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Mort mort;
        mort.data_ = data;
        return mort;
    }

    uint16_t version() const { return *data_.read_u16(0); }
    uint32_t n_chains() const { return *data_.read_u32(4); }

    /// Port of `Mort::chains`. Reuses `morx::Chain`/`Subtable` because the shapes
    /// agree once the field widths are read correctly.
    std::vector<morx::Chain> chains() const {
        std::vector<morx::Chain> out;
        size_t at = MIN_SIZE;
        const uint32_t count = n_chains();
        for (uint32_t i = 0; i < count; ++i) {
            if (at + CHAIN_HEADER_LEN > data_.len()) break;
            morx::Chain chain;
            chain.default_flags = data_.read_u32(at).value_or(0);
            chain.chain_length = data_.read_u32(at + 4).value_or(0);
            chain.n_feature_entries = data_.read_u16(at + 8).value_or(0);
            chain.n_subtables = data_.read_u16(at + 10).value_or(0);
            if (chain.chain_length == 0 || at + chain.chain_length > data_.len()) break;

            size_t p = at + CHAIN_HEADER_LEN;
            for (uint32_t f = 0; f < chain.n_feature_entries; ++f) {
                const auto type = data_.read_u16(p);
                const auto settings = data_.read_u16(p + 2);
                const auto enable = data_.read_u32(p + 4);
                const auto disable = data_.read_u32(p + 8);
                if (!type.has_value() || !settings.has_value() || !enable.has_value() ||
                    !disable.has_value()) {
                    break;
                }
                chain.features.push_back(morx::Feature{*type, *settings, *enable, *disable});
                p += 12;
            }
            for (uint32_t s = 0; s < chain.n_subtables; ++s) {
                if (p + SUBTABLE_HEADER_LEN > at + chain.chain_length) break;
                morx::Subtable sub;
                sub.length = data_.read_u16(p).value_or(0);
                sub.coverage = data_.read_u16(p + 2).value_or(0);
                sub.sub_feature_flags = data_.read_u32(p + 4).value_or(0);
                if (sub.length < SUBTABLE_HEADER_LEN ||
                    p + sub.length > at + chain.chain_length) {
                    break;
                }
                sub.body = data_.slice(p + SUBTABLE_HEADER_LEN, p + sub.length)
                               .value_or(FontData{});
                chain.subtables.push_back(std::move(sub));
                p += chain.subtables.back().length;
            }

            at += chain.chain_length;
            out.push_back(std::move(chain));
        }
        return out;
    }

private:
    FontData data_;
};

} // namespace read_fonts::tables::mort
